#pragma once

#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Text/FontAtlas.h"
#include "Text/TextStyle.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace holo {

struct PositionedGlyph {
    uint32_t codepoint = 0;
    Rect quad;
    Vec2 uvMin;
    Vec2 uvMax;
    int lineIndex = 0;
    bool hasGeometry = false;
};

struct TextLayoutResult {
    std::vector<PositionedGlyph> glyphs;
    Vec2 measuredSize;
    int lineCount = 0;
    bool wasTruncated = false;
};

class TextLayout {
public:
    static TextLayoutResult build(
        FontAtlas& atlas,
        std::string_view utf8Text,
        const TextStyle& style,
        float maxWidth = 0.0f);
};

}
