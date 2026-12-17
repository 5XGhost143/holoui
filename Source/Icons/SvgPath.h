#pragma once

#include "Drawing/Color.h"
#include "Drawing/DrawList.h"
#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"

#include <string_view>
#include <vector>

namespace holo {
struct SvgSubpath {
    std::vector<Vec2> points;
    bool closed = false;
};

class SvgPath {
public:
    static std::vector<SvgSubpath> parse(std::string_view pathData);
    static void draw(
        DrawList& drawList,
        std::string_view pathData,
        const Rect& targetBounds,
        const Color& color,
        float strokeWidth = 2.0f,
        bool filled = false,
        float viewBoxSize = 24.0f);
};
}
