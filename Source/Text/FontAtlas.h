#pragma once

#include "Drawing/DrawCommand.h"
#include "Geometry/Vec2.h"
#include "Text/TrueTypeFont.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace holo {
inline constexpr TextureId kFontAtlasTexture = 0xFFFFFFFFFFFFFFFEULL;

struct FontMetrics {
    float ascent = 0.0f;
    float descent = 0.0f;
    float lineGap = 0.0f;
    float lineHeight = 0.0f;
};

struct AtlasGlyph {
    uint32_t glyphIndex = 0;
    Vec2 uvMin;
    Vec2 uvMax;
    Vec2 size;
    Vec2 bearing;
    float advanceX = 0.0f;
    bool hasGeometry = false;
    uint32_t fontSlot = 0;
};

struct ColorLayerGlyph {
    AtlasGlyph glyph;
    uint32_t rgba8 = 0xFFFFFFFFu;
};

class FontAtlas {
public:
    FontAtlas();

    bool addFontFromMemory(
        std::string_view familyName,
        std::span<const uint8_t> ttfBytes,
        int weight = 400,
        bool italic = false);
    bool addFontFromFile(
        std::string_view familyName,
        std::string_view filePath,
        int weight = 400,
        bool italic = false);
    bool setDefaultFont(std::string_view familyName);
    bool addFallbackFont(std::string_view familyName);
    bool hasFont(std::string_view familyName) const;

    FontMetrics metrics(
        std::string_view familyName,
        float fontSize,
        int fontWeight = 400,
        bool italic = false) const;
    const AtlasGlyph& queryGlyph(
        std::string_view familyName,
        uint32_t codepoint,
        float fontSize,
        int fontWeight,
        bool italic = false);
    const AtlasGlyph& queryGlyphForSlot(
        uint32_t primarySlot,
        uint32_t codepoint,
        float fontSize,
        int fontWeight,
        bool italic = false);
    const AtlasGlyph& queryGlyphByIndex(
        uint32_t fontSlot,
        uint32_t glyphIndex,
        float fontSize,
        int fontWeight,
        bool italic = false);
    bool queryColorLayers(
        uint32_t fontSlot,
        uint32_t baseGlyphIndex,
        float fontSize,
        int fontWeight,
        bool italic,
        std::vector<ColorLayerGlyph>& outLayers);
    uint32_t findFontSlot(
        std::string_view familyName,
        int fontWeight = 400,
        bool italic = false) const;

    const TrueTypeFont* fontForSlot(uint32_t fontSlot) const;
    float kerning(
        std::string_view familyName,
        uint32_t leftGlyphIndex,
        uint32_t rightGlyphIndex,
        float fontSize) const;
    float kerningForSlot(
        uint32_t fontSlot,
        uint32_t leftGlyphIndex,
        uint32_t rightGlyphIndex,
        float fontSize) const;

    int atlasWidth() const;
    int atlasHeight() const;
    std::span<const uint8_t> pixelsR8() const;
    uint64_t revision() const;
    void setRasterScale(float scale);
    float rasterScale() const;

private:
    struct FamilyNameHash {
        using is_transparent = void;
        size_t operator()(std::string_view name) const;
    };

    struct FamilyNameEqual {
        using is_transparent = void;
        bool operator()(std::string_view lhs, std::string_view rhs) const;
    };

    struct FontFaceEntry {
        uint32_t slot = 0;
        int weight = 400;
        bool italic = false;
    };

    struct GlyphCacheKey {
        uint32_t fontSlot = 0;
        uint32_t glyphIndex = 0;
        uint16_t sizeQuarterPx = 0;
        uint16_t rasterScaleQuarter = 4;
        uint16_t weightBucket = 0;
        uint8_t italicFlag = 0;

        bool operator==(const GlyphCacheKey& other) const {
            return fontSlot == other.fontSlot &&
                glyphIndex == other.glyphIndex &&
                sizeQuarterPx == other.sizeQuarterPx &&
                rasterScaleQuarter == other.rasterScaleQuarter &&
                weightBucket == other.weightBucket &&
                italicFlag == other.italicFlag;
        }
    };

    struct GlyphCacheKeyHasher {
        size_t operator()(const GlyphCacheKey& key) const;
    };

    uint32_t registerFontFace(
        std::string_view familyName,
        TrueTypeFont font,
        int weight,
        bool italic);
    uint32_t resolveFontSlot(std::string_view familyName, int fontWeight, bool italic) const;
    bool ensureCapacityForRect(int requiredWidth, int requiredHeight, int& outX, int& outY);
    bool growAtlas(int newWidth, int newHeight);
    void refreshCachedUvs();

    struct StoredGlyph {
        AtlasGlyph glyph;
        int atlasX = 0;
        int atlasY = 0;
        int pixelWidth = 0;
        int pixelHeight = 0;
    };

    std::vector<TrueTypeFont> _fonts;
    std::vector<FontFaceEntry> _slotFaces;
    std::vector<uint32_t> _fallbackSlots;
    std::unordered_map<std::string, std::vector<FontFaceEntry>, FamilyNameHash, FamilyNameEqual> _familyFaces;
    std::unordered_map<GlyphCacheKey, StoredGlyph, GlyphCacheKeyHasher> _glyphCache;

    std::vector<uint8_t> _pixels;
    int _width = 512;
    int _height = 512;
    int _shelfX = 1;
    int _shelfY = 1;
    int _shelfHeight = 0;
    uint64_t _revision = 1;
    uint32_t _defaultFontSlot = 0;
    float _rasterScale = 1.0f;
};
}
