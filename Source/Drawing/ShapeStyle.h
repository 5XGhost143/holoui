#pragma once

#include "Drawing/Brush.h"
#include "Drawing/Color.h"
#include "Drawing/Shadow.h"
#include "Geometry/CornerRadii.h"
#include "Style/LayoutTypes.h"

namespace holo {
struct ShapeStyle {
    Brush background = Brush::none();
    CornerRadii radii;
    float borderWidth = 0.0f;
    float borderTop = 0.0f;
    float borderRight = 0.0f;
    float borderBottom = 0.0f;
    float borderLeft = 0.0f;
    bool hasPerSideBorder = false;
    Color borderColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    BorderStyle borderStyle = BorderStyle::Solid;
    float outlineWidth = 0.0f;
    Color outlineColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    float outlineOffset = 0.0f;
    Shadow outerShadow;
    Shadow secondaryShadow;
    Shadow insetShadow;
    float opacity = 1.0f;
    bool squircle = false;
    ClipShape clipShape = ClipShape::None;
};
}
