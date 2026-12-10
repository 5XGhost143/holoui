#pragma once

#include "Drawing/Color.h"
#include "Geometry/CornerRadii.h"
#include "Geometry/Vec2.h"

namespace holo {

enum class PrimitiveMode : int {
    TexturedQuad = 0,
    RoundedSolid = 1,
    RoundedLinearGradient = 2,
    RoundedRadialGradient = 3,
    OuterShadow = 4,
    InsetShadow = 5
};

struct DrawVertex {
    Vec2 position;
    Vec2 uv;
    Color primaryColor;
    Color secondaryColor;
    Color borderColor;
    Vec2 localPosition;
    Vec2 rectHalfSize;
    CornerRadii cornerRadii;
    float borderWidth = 0.0f;
    float shadowSoftness = 0.0f;
    float mode = 0.0f;
    float gradientAngleRadians = 0.0f;
};

}
