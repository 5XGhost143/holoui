#include "Text/FontAtlas.h"

#include "Text/EmbeddedFont.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

namespace holo {
namespace {
constexpr int kGlyphPadding = 2;
constexpr int kMaxAtlasDimension = 8192;
constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
constexpr float kMinFontSize = 4.0f;
constexpr float kMaxFontSize = 512.0f;
constexpr float kMinRasterScale = 0.5f;
constexpr float kMaxRasterScale = 4.0f;
constexpr float kQuarterPxScale = 4.0f;
constexpr float kInvQuarterPx = 0.25f;
constexpr int kMinFontWeight = 100;
constexpr int kMaxFontWeight = 900;
constexpr int kRegularFontWeight = 400;
constexpr float kBoldWeightSpan = 500.0f;
constexpr float kMinEmboldenPx = 0.6f;
constexpr float kEmboldenSizeRatio = 0.045f;

bool isIgnoredFamilyChar(char ch) {
    return ch == ' ' || ch == '-' || ch == '_';
}

char lowerAscii(char ch) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
}

std::string normalizeFamilyKey(std::string_view name) {
    std::string key;
    key.reserve(name.size());
    for (char ch : name) {
        if (!isIgnoredFamilyChar(ch)) {
            key.push_back(lowerAscii(ch));
        }
    }
    return key;
}

void initializeTransparentZero(std::vector<uint8_t>& pixels, size_t pixelCount) {
    pixels.assign(pixelCount, 0u);
}

uint16_t quantizeQuarterPixels(float fontSize) {
    const float clamped = std::clamp(fontSize, kMinFontSize, kMaxFontSize);
    return static_cast<uint16_t>(std::lround(clamped * kQuarterPxScale));
}

uint16_t quantizeWeight(int fontWeight) {
    const int clamped = std::clamp(fontWeight, kMinFontWeight, kMaxFontWeight);
    return static_cast<uint16_t>((clamped / kMinFontWeight) * kMinFontWeight);
}

float emboldenForWeight(int weightBucket, float quantizedSize) {
    if (weightBucket <= kRegularFontWeight) {
        return 0.0f;
    }
    const float factor = static_cast<float>(weightBucket - kRegularFontWeight) / kBoldWeightSpan;
    return factor * std::max(kMinEmboldenPx, quantizedSize * kEmboldenSizeRatio);
}
}

size_t FontAtlas::FamilyNameHash::operator()(std::string_view name) const {
    uint64_t hash = kFnvOffset;
    for (char ch : name) {
        if (!isIgnoredFamilyChar(ch)) {
            hash ^= static_cast<uint8_t>(lowerAscii(ch));
            hash *= kFnvPrime;
        }
    }
    return static_cast<size_t>(hash);
}

bool FontAtlas::FamilyNameEqual::operator()(std::string_view lhs, std::string_view rhs) const {
    size_t i = 0;
    size_t j = 0;
    while (true) {
        while (i < lhs.size() && isIgnoredFamilyChar(lhs[i])) {
            i += 1;
        }
        while (j < rhs.size() && isIgnoredFamilyChar(rhs[j])) {
            j += 1;
        }
        if (i >= lhs.size() || j >= rhs.size()) {
            return i >= lhs.size() && j >= rhs.size();
        }
        if (lowerAscii(lhs[i]) != lowerAscii(rhs[j])) {
            return false;
        }
        i += 1;
        j += 1;
    }
}

size_t FontAtlas::GlyphCacheKeyHasher::operator()(const GlyphCacheKey& key) const {
    uint64_t hash = kFnvOffset;
    const auto mix = [&hash](uint64_t value) {
        hash ^= value;
        hash *= kFnvPrime;
    };
    mix(key.fontSlot);
    mix(key.glyphIndex);
    mix(key.sizeQuarterPx);
    mix(key.rasterScaleQuarter);
    mix(key.weightBucket);
    mix(key.italicFlag);
    return static_cast<size_t>(hash);
}

FontAtlas::FontAtlas() {
    initializeTransparentZero(_pixels, static_cast<size_t>(_width) * static_cast<size_t>(_height));
    addFontFromMemory("fallback", EmbeddedFont::defaultTrueTypeBytes(), 400, false);
    _defaultFontSlot = 0;

#if defined(_WIN32)
    constexpr std::array<const char*, 4> kSystemCandidates = {
        "C:/Windows/Fonts/Inter-Regular.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/calibri.ttf"
    };
#else
    constexpr std::array<const char*, 5> kSystemCandidates = {
        "/usr/share/fonts/truetype/inter/Inter-Regular.ttf",
        "/usr/share/fonts/TTF/Inter-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"
    };
#endif

    for (const char* candidate : kSystemCandidates) {
        if (addFontFromFile("default", candidate, 400, false)) {
            _defaultFontSlot = resolveFontSlot("default", 400, false);
            _familyFaces["inter"] = _familyFaces["default"];
            _familyFaces["sansserif"] = _familyFaces["default"];
            break;
        }
    }
}

uint32_t FontAtlas::registerFontFace(
    std::string_view familyName,
    TrueTypeFont font,
    int weight,
    bool italic) {
    const uint32_t slot = static_cast<uint32_t>(_fonts.size());
    const int clampedWeight = std::clamp(weight, kMinFontWeight, kMaxFontWeight);
    _fonts.push_back(std::move(font));
    _slotFaces.push_back(FontFaceEntry{slot, clampedWeight, italic});
    const std::string key = normalizeFamilyKey(familyName);
    if (!key.empty()) {
        std::vector<FontFaceEntry>& faces = _familyFaces[key];
        bool replaced = false;
        for (FontFaceEntry& existing : faces) {
            if (existing.weight == clampedWeight && existing.italic == italic) {
                existing.slot = slot;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            faces.push_back(FontFaceEntry{slot, clampedWeight, italic});
        }
        if (key == "default" && clampedWeight == kRegularFontWeight && !italic) {
            _defaultFontSlot = slot;
        } else if (key == "default" && _defaultFontSlot == 0 && slot != 0) {
            _defaultFontSlot = slot;
        }
    }
    return slot;
}

bool FontAtlas::addFontFromMemory(
    std::string_view familyName,
    std::span<const uint8_t> ttfBytes,
    int weight,
    bool italic) {
    TrueTypeFont font;
    if (!font.loadFromMemory(ttfBytes)) {
        return false;
    }
    registerFontFace(familyName, std::move(font), weight, italic);
    return true;
}

bool FontAtlas::addFontFromFile(
    std::string_view familyName,
    std::string_view filePath,
    int weight,
    bool italic) {
    TrueTypeFont font;
    if (!font.loadFromFile(filePath)) {
        return false;
    }
    registerFontFace(familyName, std::move(font), weight, italic);
    return true;
}

bool FontAtlas::setDefaultFont(std::string_view familyName) {
    const auto found = _familyFaces.find(familyName);
    if (found == _familyFaces.end() || found->second.empty()) {
        return false;
    }
    const std::vector<FontFaceEntry> facesCopy = found->second;
    _familyFaces["default"] = facesCopy;
    _defaultFontSlot = resolveFontSlot("default", kRegularFontWeight, false);
    return true;
}

bool FontAtlas::addFallbackFont(std::string_view familyName) {
    const auto found = _familyFaces.find(familyName);
    if (found == _familyFaces.end() || found->second.empty()) {
        return false;
    }
    for (const FontFaceEntry& face : found->second) {
        if (std::find(_fallbackSlots.begin(), _fallbackSlots.end(), face.slot) == _fallbackSlots.end()) {
            _fallbackSlots.push_back(face.slot);
        }
    }
    return true;
}

bool FontAtlas::hasFont(std::string_view familyName) const {
    return _familyFaces.find(familyName) != _familyFaces.end();
}

FontMetrics FontAtlas::metrics(
    std::string_view familyName,
    float fontSize,
    int fontWeight,
    bool italic) const {
    FontMetrics out;
    if (_fonts.empty()) {
        return out;
    }

    const uint32_t slot = resolveFontSlot(familyName, fontWeight, italic);
    const TrueTypeFont& font = _fonts[slot];
    const float quantizedSize = static_cast<float>(quantizeQuarterPixels(fontSize)) * kInvQuarterPx;
    const float scale = font.scaleForPixelHeight(quantizedSize);

    out.ascent = font.ascent(scale);
    out.descent = font.descent(scale);
    out.lineGap = font.lineGap(scale);
    out.lineHeight = (out.ascent - out.descent) + out.lineGap;
    return out;
}

const AtlasGlyph& FontAtlas::queryGlyph(
    std::string_view familyName,
    uint32_t codepoint,
    float fontSize,
    int fontWeight,
    bool italic) {
    return queryGlyphForSlot(
        resolveFontSlot(familyName, fontWeight, italic),
        codepoint,
        fontSize,
        fontWeight,
        italic);
}

const AtlasGlyph& FontAtlas::queryGlyphForSlot(
    uint32_t primarySlot,
    uint32_t codepoint,
    float fontSize,
    int fontWeight,
    bool italic) {
    const uint32_t slot = primarySlot < _fonts.size() ? primarySlot : _defaultFontSlot;
    const TrueTypeFont& font = _fonts[slot];

    uint32_t glyphIndex = font.findGlyphIndex(codepoint);
    uint32_t activeSlot = slot;
    if (glyphIndex == 0 && codepoint != 0) {
        for (uint32_t fbSlot : _fallbackSlots) {
            if (fbSlot < _fonts.size() && fbSlot != slot) {
                const uint32_t fbGlyph = _fonts[fbSlot].findGlyphIndex(codepoint);
                if (fbGlyph != 0) {
                    activeSlot = fbSlot;
                    glyphIndex = fbGlyph;
                    break;
                }
            }
        }
        if (glyphIndex == 0 && slot != 0) {
            const uint32_t fallbackGlyph = _fonts[0].findGlyphIndex(codepoint);
            if (fallbackGlyph != 0) {
                activeSlot = 0;
                glyphIndex = fallbackGlyph;
            }
        }
    }

    return queryGlyphByIndex(activeSlot, glyphIndex, fontSize, fontWeight, italic);
}

const TrueTypeFont* FontAtlas::fontForSlot(uint32_t fontSlot) const {
    if (fontSlot >= _fonts.size()) {
        return nullptr;
    }
    return &_fonts[fontSlot];
}

const AtlasGlyph& FontAtlas::queryGlyphByIndex(
    uint32_t activeSlot,
    uint32_t glyphIndex,
    float fontSize,
    int fontWeight,
    bool italic) {
    if (activeSlot >= _fonts.size()) {
        activeSlot = _defaultFontSlot;
    }

    const uint16_t scaleBucket = static_cast<uint16_t>(
        std::clamp(std::lround(_rasterScale * 64.0f), 32L, 256L));
    const float activeRasterScale = static_cast<float>(scaleBucket) / 64.0f;
    const uint16_t sizeQuarter = quantizeQuarterPixels(fontSize * activeRasterScale);
    const uint16_t weightBucket = quantizeWeight(fontWeight);
    const FontFaceEntry faceInfo = activeSlot < _slotFaces.size()
        ? _slotFaces[activeSlot]
        : FontFaceEntry{activeSlot, kRegularFontWeight, false};
    const bool needSyntheticItalic = italic && !faceInfo.italic;
    const uint8_t italicFlag = needSyntheticItalic ? 1u : 0u;
    const GlyphCacheKey key{activeSlot, glyphIndex, sizeQuarter, scaleBucket, weightBucket, italicFlag};

    const auto found = _glyphCache.find(key);
    if (found != _glyphCache.end()) {
        return found->second.glyph;
    }

    const TrueTypeFont& activeFont = _fonts[activeSlot];
    const float quantizedSize = static_cast<float>(sizeQuarter) * kInvQuarterPx;
    const float scale = activeFont.scaleForPixelHeight(quantizedSize);
    const int weightDelta = static_cast<int>(weightBucket) - faceInfo.weight;
    const float embolden = weightDelta > 50
        ? emboldenForWeight(kRegularFontWeight + weightDelta, quantizedSize)
        : 0.0f;
    const float italicSkew = needSyntheticItalic ? 0.21f : 0.0f;
    const RasterizedGlyph raster = activeFont.rasterizeGlyph(glyphIndex, scale, embolden, italicSkew);

    const float invRasterScale = 1.0f / activeRasterScale;
    StoredGlyph stored;
    stored.glyph.glyphIndex = glyphIndex;
    stored.glyph.fontSlot = activeSlot;
    stored.glyph.size = Vec2(
        static_cast<float>(raster.width) * invRasterScale,
        static_cast<float>(raster.height) * invRasterScale);
    stored.glyph.bearing = Vec2(raster.offsetX * invRasterScale, raster.offsetY * invRasterScale);
    stored.glyph.advanceX = raster.advanceX * invRasterScale;
    stored.glyph.hasGeometry = raster.width > 0 && raster.height > 0 && !raster.coverage.empty();

    if (stored.glyph.hasGeometry) {
        int dstX = 0;
        int dstY = 0;
        if (ensureCapacityForRect(
                raster.width + kGlyphPadding,
                raster.height + kGlyphPadding,
                dstX,
                dstY)) {
            stored.atlasX = dstX;
            stored.atlasY = dstY;
            stored.pixelWidth = raster.width;
            stored.pixelHeight = raster.height;

            const size_t atlasRowStride = static_cast<size_t>(_width);
            const size_t rasterStride = static_cast<size_t>(raster.width);
            for (int row = 0; row < raster.height; row++) {
                const size_t srcRow = static_cast<size_t>(row) * rasterStride;
                const size_t dstRow = static_cast<size_t>(dstY + row) * atlasRowStride;
                for (int col = 0; col < raster.width; col++) {
                    const uint8_t alpha = raster.coverage[srcRow + static_cast<size_t>(col)];
                    uint8_t finalAlpha = alpha;
                    if (quantizedSize < 26.0f && alpha > 0u && alpha < 255u) {
                        const float norm = static_cast<float>(alpha) / 255.0f;
                        finalAlpha = static_cast<uint8_t>(
                            std::clamp(std::pow(norm, 0.84f) * 255.0f + 0.5f, 0.0f, 255.0f));
                    }
                    _pixels[dstRow + static_cast<size_t>(dstX + col)] = finalAlpha;
                }
            }

            const float invW = 1.0f / static_cast<float>(_width);
            const float invH = 1.0f / static_cast<float>(_height);
            stored.glyph.uvMin = Vec2(
                static_cast<float>(dstX) * invW,
                static_cast<float>(dstY) * invH);
            stored.glyph.uvMax = Vec2(
                static_cast<float>(dstX + raster.width) * invW,
                static_cast<float>(dstY + raster.height) * invH);

            _revision += 1;
        } else {
            stored.glyph.hasGeometry = false;
        }
    }

    auto [insertedIt, _] = _glyphCache.emplace(key, stored);
    return insertedIt->second.glyph;
}

uint32_t FontAtlas::findFontSlot(std::string_view familyName, int fontWeight, bool italic) const {
    return resolveFontSlot(familyName, fontWeight, italic);
}

float FontAtlas::kerning(
    std::string_view familyName,
    uint32_t leftGlyphIndex,
    uint32_t rightGlyphIndex,
    float fontSize) const {
    return kerningForSlot(resolveFontSlot(familyName, 400, false), leftGlyphIndex, rightGlyphIndex, fontSize);
}

float FontAtlas::kerningForSlot(
    uint32_t fontSlot,
    uint32_t leftGlyphIndex,
    uint32_t rightGlyphIndex,
    float fontSize) const {
    if (_fonts.empty() || fontSlot >= _fonts.size()) {
        return 0.0f;
    }
    const TrueTypeFont& font = _fonts[fontSlot];
    const float quantizedSize = static_cast<float>(quantizeQuarterPixels(fontSize)) * kInvQuarterPx;
    const float scale = font.scaleForPixelHeight(quantizedSize);
    return font.kerningAdvance(leftGlyphIndex, rightGlyphIndex, scale);
}

int FontAtlas::atlasWidth() const {
    return _width;
}

bool FontAtlas::queryColorLayers(
    uint32_t fontSlot,
    uint32_t baseGlyphIndex,
    float fontSize,
    int fontWeight,
    bool italic,
    std::vector<ColorLayerGlyph>& outLayers) {
    outLayers.clear();
    if (fontSlot >= _fonts.size() || baseGlyphIndex == 0) {
        return false;
    }
    std::vector<ColorGlyphLayer> rawLayers;
    if (!_fonts[fontSlot].queryColorLayers(baseGlyphIndex, rawLayers)) {
        return false;
    }
    const uint64_t startRevision = _revision;
    outLayers.reserve(rawLayers.size());
    for (const ColorGlyphLayer& raw : rawLayers) {
        const AtlasGlyph& layerGlyph = queryGlyphByIndex(
            fontSlot,
            raw.glyphIndex,
            fontSize,
            fontWeight,
            italic);
        outLayers.push_back(ColorLayerGlyph{layerGlyph, raw.rgba8});
    }
    if (_revision != startRevision) {
        for (size_t k = 0; k < rawLayers.size(); k++) {
            outLayers[k].glyph = queryGlyphByIndex(
                fontSlot,
                rawLayers[k].glyphIndex,
                fontSize,
                fontWeight,
                italic);
        }
    }
    return !outLayers.empty();
}

int FontAtlas::atlasHeight() const {
    return _height;
}

std::span<const uint8_t> FontAtlas::pixelsR8() const {
    return _pixels;
}

uint64_t FontAtlas::revision() const {
    return _revision;
}

void FontAtlas::setRasterScale(float scale) {
    _rasterScale = std::clamp(scale, kMinRasterScale, kMaxRasterScale);
}

float FontAtlas::rasterScale() const {
    return _rasterScale;
}

uint32_t FontAtlas::resolveFontSlot(std::string_view familyName, int fontWeight, bool italic) const {
    const auto pickBest = [&](const std::vector<FontFaceEntry>& faces) -> uint32_t {
        uint32_t bestSlot = _defaultFontSlot;
        int bestScore = 1000000;
        for (const FontFaceEntry& face : faces) {
            const int italicPenalty = (face.italic != italic) ? 10000 : 0;
            const int score = italicPenalty + std::abs(face.weight - fontWeight);
            if (score < bestScore) {
                bestScore = score;
                bestSlot = face.slot;
            }
        }
        return bestSlot;
    };

    if (!familyName.empty()) {
        const auto found = _familyFaces.find(familyName);
        if (found != _familyFaces.end() && !found->second.empty()) {
            return pickBest(found->second);
        }
    }
    const auto defFound = _familyFaces.find("default");
    if (defFound != _familyFaces.end() && !defFound->second.empty()) {
        return pickBest(defFound->second);
    }
    return _defaultFontSlot;
}

bool FontAtlas::ensureCapacityForRect(int requiredWidth, int requiredHeight, int& outX, int& outY) {
    if (requiredWidth <= 0 || requiredHeight <= 0 ||
        requiredWidth > kMaxAtlasDimension - 1 || requiredHeight > kMaxAtlasDimension - 1) {
        return false;
    }

    while (true) {
        if (_shelfX + requiredWidth <= _width && _shelfY + requiredHeight <= _height) {
            outX = _shelfX;
            outY = _shelfY;
            _shelfX += requiredWidth;
            _shelfHeight = std::max(_shelfHeight, requiredHeight);
            return true;
        }

        if (_shelfX > 1 && requiredWidth <= _width - 1 &&
            _shelfY + _shelfHeight + requiredHeight <= _height) {
            _shelfX = 1;
            _shelfY += _shelfHeight;
            _shelfHeight = 0;
            continue;
        }

        const int nextWidth = _width <= _height ? _width * 2 : _width;
        const int nextHeight = _width <= _height ? _height : _height * 2;
        if (!growAtlas(nextWidth, nextHeight)) {
            return false;
        }
    }
}

bool FontAtlas::growAtlas(int newWidth, int newHeight) {
    if (newWidth > kMaxAtlasDimension || newHeight > kMaxAtlasDimension) {
        return false;
    }

    std::vector<uint8_t> resized;
    initializeTransparentZero(resized, static_cast<size_t>(newWidth) * static_cast<size_t>(newHeight));
    const size_t oldRowBytes = static_cast<size_t>(_width);
    const size_t newRowBytes = static_cast<size_t>(newWidth);
    for (int y = 0; y < _height; y++) {
        const size_t srcOffset = static_cast<size_t>(y) * oldRowBytes;
        const size_t dstOffset = static_cast<size_t>(y) * newRowBytes;
        std::copy_n(_pixels.data() + srcOffset, oldRowBytes, resized.data() + dstOffset);
    }

    _pixels.swap(resized);
    _width = newWidth;
    _height = newHeight;
    refreshCachedUvs();
    _revision += 1;
    return true;
}

void FontAtlas::refreshCachedUvs() {
    const float invW = 1.0f / static_cast<float>(_width);
    const float invH = 1.0f / static_cast<float>(_height);
    for (auto& [_, stored] : _glyphCache) {
        if (stored.glyph.hasGeometry) {
            stored.glyph.uvMin = Vec2(
                static_cast<float>(stored.atlasX) * invW,
                static_cast<float>(stored.atlasY) * invH);
            stored.glyph.uvMax = Vec2(
                static_cast<float>(stored.atlasX + stored.pixelWidth) * invW,
                static_cast<float>(stored.atlasY + stored.pixelHeight) * invH);
        }
    }
}
}
