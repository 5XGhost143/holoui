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
constexpr float kMaxFontSize = 256.0f;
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

void initializeTransparentWhite(std::vector<uint8_t>& pixels, size_t pixelCount) {
    pixels.resize(pixelCount * 4);
    for (size_t i = 0; i < pixelCount; i++) {
        const size_t base = i * 4;
        pixels[base + 0] = 255u;
        pixels[base + 1] = 255u;
        pixels[base + 2] = 255u;
        pixels[base + 3] = 0u;
    }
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
    mix(key.weightBucket);
    return static_cast<size_t>(hash);
}

FontAtlas::FontAtlas() {
    initializeTransparentWhite(_pixels, static_cast<size_t>(_width) * static_cast<size_t>(_height));
    addFontFromMemory("fallback", EmbeddedFont::defaultTrueTypeBytes());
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
        if (addFontFromFile("default", candidate)) {
            _defaultFontSlot = _familyToSlot["default"];
            _familyToSlot["inter"] = _defaultFontSlot;
            _familyToSlot["sansserif"] = _defaultFontSlot;
            break;
        }
    }
}

bool FontAtlas::addFontFromMemory(std::string_view familyName, std::span<const uint8_t> ttfBytes) {
    TrueTypeFont font;
    if (!font.loadFromMemory(ttfBytes)) {
        return false;
    }

    const uint32_t slot = static_cast<uint32_t>(_fonts.size());
    _fonts.push_back(std::move(font));
    const std::string key = normalizeFamilyKey(familyName);
    if (!key.empty()) {
        _familyToSlot[key] = slot;
    }
    if (key == "default") {
        _defaultFontSlot = slot;
    }
    return true;
}

bool FontAtlas::addFontFromFile(std::string_view familyName, std::string_view filePath) {
    TrueTypeFont font;
    if (!font.loadFromFile(filePath)) {
        return false;
    }

    const uint32_t slot = static_cast<uint32_t>(_fonts.size());
    _fonts.push_back(std::move(font));
    const std::string key = normalizeFamilyKey(familyName);
    if (!key.empty()) {
        _familyToSlot[key] = slot;
    }
    if (key == "default") {
        _defaultFontSlot = slot;
    }
    return true;
}

bool FontAtlas::hasFont(std::string_view familyName) const {
    return _familyToSlot.find(familyName) != _familyToSlot.end();
}

FontMetrics FontAtlas::metrics(std::string_view familyName, float fontSize) const {
    FontMetrics out;
    if (_fonts.empty()) {
        return out;
    }

    const uint32_t slot = resolveFontSlot(familyName);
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
    int fontWeight) {
    return queryGlyphForSlot(resolveFontSlot(familyName), codepoint, fontSize, fontWeight);
}

const AtlasGlyph& FontAtlas::queryGlyphForSlot(
    uint32_t primarySlot,
    uint32_t codepoint,
    float fontSize,
    int fontWeight) {
    const uint32_t slot = primarySlot < _fonts.size() ? primarySlot : _defaultFontSlot;
    const TrueTypeFont& font = _fonts[slot];

    uint32_t glyphIndex = font.findGlyphIndex(codepoint);
    uint32_t activeSlot = slot;
    if (glyphIndex == 0 && codepoint != 0 && slot != 0) {
        const uint32_t fallbackGlyph = _fonts[0].findGlyphIndex(codepoint);
        if (fallbackGlyph != 0) {
            activeSlot = 0;
            glyphIndex = fallbackGlyph;
        }
    }

    const uint16_t sizeQuarter = quantizeQuarterPixels(fontSize);
    const uint16_t weightBucket = quantizeWeight(fontWeight);
    const GlyphCacheKey key{activeSlot, glyphIndex, sizeQuarter, weightBucket};

    const auto found = _glyphCache.find(key);
    if (found != _glyphCache.end()) {
        return found->second.glyph;
    }

    const TrueTypeFont& activeFont = _fonts[activeSlot];
    const float quantizedSize = static_cast<float>(sizeQuarter) * kInvQuarterPx;
    const float scale = activeFont.scaleForPixelHeight(quantizedSize);
    const float embolden = emboldenForWeight(weightBucket, quantizedSize);
    const RasterizedGlyph raster = activeFont.rasterizeGlyph(glyphIndex, scale, embolden);

    StoredGlyph stored;
    stored.glyph.glyphIndex = glyphIndex;
    stored.glyph.fontSlot = activeSlot;
    stored.glyph.size = Vec2(static_cast<float>(raster.width), static_cast<float>(raster.height));
    stored.glyph.bearing = Vec2(raster.offsetX, raster.offsetY);
    stored.glyph.advanceX = raster.advanceX;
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
                    const size_t pixelOffset = (dstRow + static_cast<size_t>(dstX + col)) * 4;
                    _pixels[pixelOffset + 0] = 255u;
                    _pixels[pixelOffset + 1] = 255u;
                    _pixels[pixelOffset + 2] = 255u;
                    _pixels[pixelOffset + 3] = alpha;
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

uint32_t FontAtlas::findFontSlot(std::string_view familyName) const {
    return resolveFontSlot(familyName);
}

float FontAtlas::kerning(
    std::string_view familyName,
    uint32_t leftGlyphIndex,
    uint32_t rightGlyphIndex,
    float fontSize) const {
    return kerningForSlot(resolveFontSlot(familyName), leftGlyphIndex, rightGlyphIndex, fontSize);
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

int FontAtlas::atlasHeight() const {
    return _height;
}

std::span<const uint8_t> FontAtlas::pixelsRgba8() const {
    return _pixels;
}

uint64_t FontAtlas::revision() const {
    return _revision;
}

uint32_t FontAtlas::resolveFontSlot(std::string_view familyName) const {
    if (!familyName.empty()) {
        const auto found = _familyToSlot.find(familyName);
        if (found != _familyToSlot.end()) {
            return found->second;
        }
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
    initializeTransparentWhite(resized, static_cast<size_t>(newWidth) * static_cast<size_t>(newHeight));
    const size_t oldRowBytes = static_cast<size_t>(_width) * 4;
    const size_t newRowBytes = static_cast<size_t>(newWidth) * 4;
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
