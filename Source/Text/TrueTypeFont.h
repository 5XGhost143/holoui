#pragma once

#include "Geometry/Vec2.h"
#include "Text/OpenTypeLayout.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace holo {
struct RasterizedGlyph {
    int width = 0;
    int height = 0;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float advanceX = 0.0f;
    std::vector<uint8_t> coverage;
};

struct ColorGlyphLayer {
    uint32_t glyphIndex = 0;
    uint32_t rgba8 = 0xFFFFFFFFu;
};

class TrueTypeFont {
public:
    bool loadFromMemory(std::span<const uint8_t> data);
    bool loadFromFile(std::string_view filePath);
    bool isValid() const;

    float scaleForPixelHeight(float pixelHeight) const;
    float ascent(float scale) const;
    float descent(float scale) const;
    float lineGap(float scale) const;

    uint32_t findGlyphIndex(uint32_t codepoint) const;
    float glyphAdvance(uint32_t glyphIndex, float scale) const;
    float kerningAdvance(uint32_t leftGlyph, uint32_t rightGlyph, float scale) const;

    RasterizedGlyph rasterizeGlyph(
        uint32_t glyphIndex,
        float scale,
        float emboldenPixels = 0.0f,
        float italicSkew = 0.0f) const;
    bool queryColorLayers(
        uint32_t glyphIndex,
        std::vector<ColorGlyphLayer>& outLayers) const;
    const OpenTypeLayout& openTypeLayout() const;

private:
    struct ByteRange {
        uint32_t offset = 0;
        uint32_t length = 0;
    };

    struct ContourPoint {
        Vec2 position;
        bool onCurve = true;
    };

    struct LineSegment {
        Vec2 start;
        Vec2 end;
    };

    bool parseCffTable(uint32_t cffOffset, uint32_t cffLength);
    void appendCffGlyphSegments(
        uint32_t glyphIndex,
        float m00,
        float m01,
        float m10,
        float m11,
        float dx,
        float dy,
        std::vector<LineSegment>& outSegments) const;
    uint32_t glyphByteOffset(uint32_t glyphIndex) const;
    uint32_t glyphByteLength(uint32_t glyphIndex) const;
    void appendGlyphSegments(
        uint32_t glyphIndex,
        float m00,
        float m01,
        float m10,
        float m11,
        float dx,
        float dy,
        int recursionDepth,
        std::vector<LineSegment>& outSegments) const;

    std::vector<uint8_t> _data;
    OpenTypeLayout _openTypeLayout;
    std::vector<ByteRange> _cffCharStrings;
    std::vector<ByteRange> _cffGlobalSubrs;
    std::vector<ByteRange> _cffLocalSubrs;
    uint32_t _headOffset = 0;
    uint32_t _hheaOffset = 0;
    uint32_t _hmtxOffset = 0;
    uint32_t _maxpOffset = 0;
    uint32_t _locaOffset = 0;
    uint32_t _glyfOffset = 0;
    uint32_t _glyfLength = 0;
    uint32_t _cmapSubtableOffset = 0;
    uint32_t _kernSubtableOffset = 0;
    uint32_t _colrOffset = 0;
    uint32_t _colrLength = 0;
    uint32_t _cpalOffset = 0;
    uint32_t _cpalLength = 0;
    uint16_t _cmapFormat = 0;
    uint16_t _unitsPerEm = 0;
    int16_t _ascent = 0;
    int16_t _descent = 0;
    int16_t _lineGap = 0;
    int16_t _indexToLocFormat = 0;
    uint16_t _numGlyphs = 0;
    uint16_t _numHMetrics = 0;
    bool _isCff = false;
    bool _isValid = false;
};
}
