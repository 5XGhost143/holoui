#pragma once

#include "Drawing/Color.h"
#include "Geometry/Vec2.h"

namespace holo {

struct InsetTag {
};

inline constexpr InsetTag Inset{};

struct Shadow {
    Vec2 offset;
    float blur = 0.0f;
    float spread = 0.0f;
    Color color = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool inset = false;

    constexpr Shadow() = default;

    constexpr Shadow(
        float offsetX,
        float offsetY,
        float blurRadius,
        const Color& shadowColor,
        float spreadRadius = 0.0f,
        bool isInset = false)
        : offset(offsetX, offsetY),
          blur(blurRadius),
          spread(spreadRadius),
          color(shadowColor),
          inset(isInset) {
    }

    constexpr bool isVisible() const {
        return color.a > 0.0f && (blur > 0.0f || spread != 0.0f || offset.x != 0.0f || offset.y != 0.0f);
    }
};

}
