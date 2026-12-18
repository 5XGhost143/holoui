#pragma once

#include "Text/OpenTypeLayout.h"
#include "Text/TextStyle.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace holo {
class FontAtlas;
class TrueTypeFont;

enum class ScriptKind : uint8_t {
    Common = 0,
    Latin,
    Arabic,
    Hebrew,
    Devanagari,
    Thai,
    CJK
};

enum class BiDiClass : uint8_t {
    L = 0,
    R,
    AL,
    EN,
    AN,
    NSM,
    WS,
    ON
};

enum class ArabicJoiningType : uint8_t {
    NonJoining = 0,
    RightJoining,
    DualJoining,
    JoinCausing,
    Transparent
};

struct ShapedGlyphEntry {
    uint32_t codepoint = 0;
    uint32_t glyphIndex = 0;
    uint32_t fontSlot = 0;
    uint32_t clusterByte = 0;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float advanceDeltaX = 0.0f;
    uint8_t bidiLevel = 0;
    bool isMark = false;
    bool isSpace = false;
    bool glyphPreShaped = false;
};

class TextShaper {
public:
    static ScriptKind classifyScript(uint32_t codepoint);
    static uint32_t scriptTagFor(ScriptKind script);
    static BiDiClass classifyBiDi(uint32_t codepoint);
    static ArabicJoiningType classifyArabicJoining(uint32_t codepoint);
    static uint32_t mirrorPairedCodepoint(uint32_t codepoint);

    static void shapeParagraph(
        FontAtlas& atlas,
        uint32_t primarySlot,
        const TextStyle& style,
        std::span<const uint32_t> codepoints,
        std::span<const uint32_t> clusterBytes,
        std::vector<ShapedGlyphEntry>& outGlyphs,
        uint8_t& outBaseLevel);

    static void computeBiDiLevels(
        std::span<const uint32_t> codepoints,
        std::vector<uint8_t>& outLevels,
        uint8_t& outBaseLevel);

    static void reorderVisualLine(
        ShapedGlyphEntry* lineGlyphs,
        size_t count);
};
}
