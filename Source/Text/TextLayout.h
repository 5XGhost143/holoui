#pragma once

#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Memory/EpochCache.h"
#include "Text/FontAtlas.h"
#include "Text/TextStyle.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
struct PositionedGlyph {
    uint32_t codepoint = 0;
    uint32_t clusterByte = 0;
    Rect quad;
    Vec2 uvMin;
    Vec2 uvMax;
    float originX = 0.0f;
    float advanceX = 0.0f;
    int lineIndex = 0;
    uint8_t bidiLevel = 0;
    bool isMark = false;
    bool hasGeometry = false;
    bool hasOverrideColor = false;
    uint32_t overrideRgba8 = 0xFFFFFFFFu;
};

struct TextLineSpan {
    float x = 0.0f;
    float baselineY = 0.0f;
    float width = 0.0f;
    float ascent = 0.0f;
};

struct TextLayoutResult {
    std::vector<PositionedGlyph> glyphs;
    std::vector<TextLineSpan> lines;
    Vec2 measuredSize;
    int lineCount = 0;
    bool wasTruncated = false;
};

struct RichTextSpan {
    std::string text;
    TextStyle style;
    uint64_t spanId = 0;
};

struct RichTextRun {
    TextStyle style;
    TextLayoutResult layout;
    uint64_t spanId = 0;
    Rect bounds;
};

struct RichTextLayoutResult {
    std::vector<RichTextRun> runs;
    Vec2 measuredSize;
};

class TextLayout {
public:
    static TextLayoutResult build(
        FontAtlas& atlas,
        std::string_view utf8Text,
        const TextStyle& style,
        float maxWidth = 0.0f);
    static RichTextLayoutResult buildRich(
        FontAtlas& atlas,
        std::span<const RichTextSpan> spans,
        float maxWidth = 0.0f);
    static float caretOffsetForByte(
        FontAtlas& atlas,
        std::string_view utf8Line,
        const TextStyle& style,
        size_t byteIndex);
    static size_t hitTestByteIndex(
        FontAtlas& atlas,
        std::string_view utf8Line,
        const TextStyle& style,
        float localX);
    static std::vector<std::pair<float, float>> selectionRangesForBytes(
        FontAtlas& atlas,
        std::string_view utf8Line,
        const TextStyle& style,
        size_t startByte,
        size_t endByte);
    static size_t hitTestByteIndexInLayout(
        const TextLayoutResult& layout,
        std::string_view utf8Text,
        const TextStyle& style,
        float localX,
        float localY);
    static std::vector<Rect> selectionRectsInLayout(
        const TextLayoutResult& layout,
        const TextStyle& style,
        size_t startByte,
        size_t endByte);
};

class TextLayoutCache {
public:
    const TextLayoutResult& resolve(
        FontAtlas& atlas,
        std::string_view utf8Text,
        const TextStyle& style,
        float maxWidth,
        uint64_t currentFrame,
        int& outOldAtlasW,
        int& outOldAtlasH);

    void sweep(uint64_t currentFrame, uint64_t ttlFrames);
    void clear();

private:
    struct CachedEntry {
        std::string text;
        TextStyle style;
        float maxWidth = 0.0f;
        float rasterScale = 1.0f;
        int atlasWidth = 0;
        int atlasHeight = 0;
        TextLayoutResult result;
    };

    EpochCache<uint64_t, CachedEntry> _cache;
};
}
