#pragma once

#include "Geometry/CornerRadii.h"
#include "Geometry/Vec2.h"

#include <cstdint>

namespace holo {
enum class PrimitiveMode : int {
    TexturedQuad = 0,
    RoundedSolid = 1,
    RoundedLinearGradient = 2,
    RoundedRadialGradient = 3,
    OuterShadow = 4,
    InsetShadow = 5,
    RoundedConicGradient = 6
};

struct DrawVertex {
    Vec2 position;
    Vec2 uv;
    uint32_t primaryColor = 0xFF000000u;
    uint32_t secondaryColor = 0xFF000000u;
    uint32_t borderColor = 0xFF000000u;
    Vec2 localPosition;
    Vec2 rectHalfSize;
    CornerRadii cornerRadii;
    float borderWidth = 0.0f;
    float shadowSoftness = 0.0f;
    float mode = 0.0f;
    float gradientAngleRadians = 0.0f;
    float borderStyle = 0.0f;
    float squircleFactor = 0.0f;
    float repeatPeriod = 0.0f;
    float clipShape = 0.0f;
};
}
