#include "Text/FontAtlas.h"

#include "Text/EmbeddedFont.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

namespace holo {

namespace {

constexpr int kGlyphPadding = 2;

std::string normalizeFamilyKey(std::string_view name) {
    std::string key;
    key.reserve(name.size());
    for (char ch : name) {
        if (ch != ' ' && ch != '-' && ch != '_') {
            key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        }
    }
    return key;
}

uint16_t quantizeQuarterPixels(float fontSize) {
    const float clamped = std::clamp(fontSize, 4.0f, 256.0f);
    return static_cast<uint16_t>(std::lround(clamped * 4.0f));
}

uint16_t quantizeWeight(int fontWeight) {
    const int clamped = std::clamp(fontWeight, 100, 900);
    return static_cast<uint16_t>((clamped / 100) * 100);
}

float emboldenForWeight(int weightBucket, float quantizedSize) {
    if (weightBucket <= 400) {
        return 0.0f;
    }
    const float factor = static_cast<float>(weightBucket - 400) / 500.0f;
    return factor * std::max(0.6f, quantizedSize * 0.045f);
}

}

size_t FontAtlas::GlyphCacheKeyHasher::operator()(const GlyphCacheKey& key) const {
    uint64_t hash = 14695981039346656037ULL;
    const auto mix = [&hash](uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ULL;
    };
    mix(key.fontSlot);
    mix(key.glyphIndex);
    mix(key.sizeQuarterPx);
    mix(key.weightBucket);
    return static_cast<size_t>(hash);
}

FontAtlas::FontAtlas() {
    _pixels.assign(static_cast<size_t>(_width * _height * 4), 0u);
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
            _defaultFontSlot = _familyToSlot[normalizeFamilyKey("default")];
            _familyToSlot[normalizeFamilyKey("inter")] = _defaultFontSlot;
            _familyToSlot[normalizeFamilyKey("sans-serif")] = _defaultFontSlot;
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
    return _familyToSlot.find(normalizeFamilyKey(familyName)) != _familyToSlot.end();
}

FontMetrics FontAtlas::metrics(std::string_view familyName, float fontSize) const {
    FontMetrics out;
    if (_fonts.empty()) {
        return out;
    }

    const uint32_t slot = resolveFontSlot(familyName);
    const TrueTypeFont& font = _fonts[slot];
    const float quantizedSize = static_cast<float>(quantizeQuarterPixels(fontSize)) * 0.25f;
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
    const uint32_t slot = resolveFontSlot(familyName);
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
    const float quantizedSize = static_cast<float>(sizeQuarter) * 0.25f;
    const float scale = activeFont.scaleForPixelHeight(quantizedSize);
    const float embolden = emboldenForWeight(weightBucket, quantizedSize);
    const RasterizedGlyph raster = activeFont.rasterizeGlyph(glyphIndex, scale, embolden);

    StoredGlyph stored;
    stored.glyph.glyphIndex = glyphIndex;
    stored.glyph.size = Vec2(static_cast<float>(raster.width), static_cast<float>(raster.height));
    stored.glyph.bearing = Vec2(raster.offsetX, raster.offsetY);
    stored.glyph.advanceX = raster.advanceX;
    stored.glyph.hasGeometry = raster.width > 0 && raster.height > 0 && !raster.coverage.empty();

    if (stored.glyph.hasGeometry) {
        int dstX = 0;
        int dstY = 0;
        ensureCapacityForRect(raster.width + kGlyphPadding, raster.height + kGlyphPadding, dstX, dstY);

        stored.atlasX = dstX;
        stored.atlasY = dstY;
        stored.pixelWidth = raster.width;
        stored.pixelHeight = raster.height;

        for (int row = 0; row < raster.height; row++) {
            for (int col = 0; col < raster.width; col++) {
                const uint8_t alpha = raster.coverage[static_cast<size_t>(row * raster.width + col)];
                const size_t pixelOffset =
                    static_cast<size_t>(((dstY + row) * _width + (dstX + col)) * 4);
                _pixels[pixelOffset + 0] = 255u;
                _pixels[pixelOffset + 1] = 255u;
                _pixels[pixelOffset + 2] = 255u;
                _pixels[pixelOffset + 3] = alpha;
            }
        }

        const float invW = 1.0f / static_cast<float>(_width);
        const float invH = 1.0f / static_cast<float>(_height);
        stored.glyph.uvMin = Vec2(static_cast<float>(dstX) * invW, static_cast<float>(dstY) * invH);
        stored.glyph.uvMax = Vec2(
            static_cast<float>(dstX + raster.width) * invW,
            static_cast<float>(dstY + raster.height) * invH);

        _revision += 1;
    }

    auto [insertedIt, _] = _glyphCache.emplace(key, stored);
    return insertedIt->second.glyph;
}

float FontAtlas::kerning(
    std::string_view familyName,
    uint32_t leftGlyphIndex,
    uint32_t rightGlyphIndex,
    float fontSize) const {
    if (_fonts.empty()) {
        return 0.0f;
    }
    const uint32_t slot = resolveFontSlot(familyName);
    const TrueTypeFont& font = _fonts[slot];
    const float quantizedSize = static_cast<float>(quantizeQuarterPixels(fontSize)) * 0.25f;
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
        const auto found = _familyToSlot.find(normalizeFamilyKey(familyName));
        if (found != _familyToSlot.end()) {
            return found->second;
        }
    }
    return _defaultFontSlot;
}

void FontAtlas::ensureCapacityForRect(int requiredWidth, int requiredHeight, int& outX, int& outY) {
    while (true) {
        if (_shelfX + requiredWidth <= _width && _shelfY + requiredHeight <= _height) {
            outX = _shelfX;
            outY = _shelfY;
            _shelfX += requiredWidth;
            _shelfHeight = std::max(_shelfHeight, requiredHeight);
            return;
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
        growAtlas(nextWidth, nextHeight);
    }
}

void FontAtlas::growAtlas(int newWidth, int newHeight) {
    std::vector<uint8_t> resized(static_cast<size_t>(newWidth * newHeight * 4), 0u);
    for (int y = 0; y < _height; y++) {
        const size_t srcOffset = static_cast<size_t>(y * _width * 4);
        const size_t dstOffset = static_cast<size_t>(y * newWidth * 4);
        std::copy_n(_pixels.data() + srcOffset, static_cast<size_t>(_width * 4), resized.data() + dstOffset);
    }

    _pixels.swap(resized);
    _width = newWidth;
    _height = newHeight;
    refreshCachedUvs();
    _revision += 1;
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
