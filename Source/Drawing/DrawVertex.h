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
    uint32_t midColor = 0u;
    float gradientMidStop = -1.0f;
    float gradientStop3 = -1.0f;
    float gradientStop4 = -1.0f;
    float gradientStopPad = 0.0f;
    float borderTop = 0.0f;
    float borderRight = 0.0f;
    float borderBottom = 0.0f;
    float borderLeft = 0.0f;
    uint32_t stop3Color = 0u;
    uint32_t stop4Color = 0u;
};
}
