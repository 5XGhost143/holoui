#include "Drawing/Brush.h"

namespace holo {

Brush Brush::none() {
    Brush brush;
    brush.kind = BrushKind::None;
    brush.startColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    brush.endColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    return brush;
}

Brush Brush::solid(const Color& color) {
    Brush brush;
    brush.kind = BrushKind::Solid;
    brush.startColor = color;
    brush.endColor = color;
    return brush;
}

Brush Brush::solid(std::string_view hex) {
    return solid(Color::fromHex(hex));
}

Brush Brush::linear(float angleDegrees, const Color& startColor, const Color& endColor) {
    Brush brush;
    brush.kind = BrushKind::LinearGradient;
    brush.startColor = startColor;
    brush.endColor = endColor;
    brush.angleDegrees = angleDegrees;
    return brush;
}

Brush Brush::radial(const Color& centerColor, const Color& edgeColor) {
    Brush brush;
    brush.kind = BrushKind::RadialGradient;
    brush.startColor = centerColor;
    brush.endColor = edgeColor;
    return brush;
}

bool Brush::isVisible() const {
    if (kind == BrushKind::None) {
        return false;
    }
    if (kind == BrushKind::Solid) {
        return startColor.a > 0.0f;
    }
    return startColor.a > 0.0f || endColor.a > 0.0f;
}

Brush Brush::withOpacity(float factor) const {
    Brush result = *this;
    result.startColor = result.startColor.withOpacity(factor);
    result.endColor = result.endColor.withOpacity(factor);
    return result;
}

Brush linearGradient(float angleDegrees, const Color& startColor, const Color& endColor) {
    return Brush::linear(angleDegrees, startColor, endColor);
}

Brush linearGradient(float angleDegrees, std::string_view startHex, std::string_view endHex) {
    return Brush::linear(angleDegrees, Color::fromHex(startHex), Color::fromHex(endHex));
}

Brush radialGradient(const Color& centerColor, const Color& edgeColor) {
    return Brush::radial(centerColor, edgeColor);
}

Brush radialGradient(std::string_view centerHex, std::string_view edgeHex) {
    return Brush::radial(Color::fromHex(centerHex), Color::fromHex(edgeHex));
}

}
