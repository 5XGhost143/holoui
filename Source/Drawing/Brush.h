#pragma once

#include "Drawing/Color.h"

#include <cstdint>
#include <string_view>

namespace holo {

enum class BrushKind : uint8_t {
    None = 0,
    Solid = 1,
    LinearGradient = 2,
    RadialGradient = 3
};

struct Brush {
    BrushKind kind = BrushKind::None;
    Color startColor;
    Color endColor;
    float angleDegrees = 180.0f;

    static Brush none();
    static Brush solid(const Color& color);
    static Brush solid(std::string_view hex);
    static Brush linear(float angleDegrees, const Color& startColor, const Color& endColor);
    static Brush radial(const Color& centerColor, const Color& edgeColor);

    bool isVisible() const;
    Brush withOpacity(float factor) const;
};

Brush linearGradient(float angleDegrees, const Color& startColor, const Color& endColor);
Brush linearGradient(float angleDegrees, std::string_view startHex, std::string_view endHex);
Brush radialGradient(const Color& centerColor, const Color& edgeColor);
Brush radialGradient(std::string_view centerHex, std::string_view edgeHex);

}
