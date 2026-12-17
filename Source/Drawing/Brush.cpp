#include "Drawing/Brush.h"

#include <algorithm>

namespace holo {
Brush Brush::none() {
    Brush brush;
    brush.kind = BrushKind::None;
    brush.startColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    brush.midColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    brush.endColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    return brush;
}

Brush Brush::solid(const Color& color) {
    Brush brush;
    brush.kind = BrushKind::Solid;
    brush.startColor = color;
    brush.midColor = color;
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
    brush.midColor = endColor;
    brush.endColor = endColor;
    brush.angleDegrees = angleDegrees;
    return brush;
}

Brush Brush::linear(
    float angleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop) {
    Brush brush;
    brush.kind = BrushKind::LinearGradient;
    brush.startColor = startColor;
    brush.midColor = midColor;
    brush.endColor = endColor;
    brush.midStop = std::clamp(midStop, 0.01f, 0.99f);
    brush.hasMidStop = true;
    brush.angleDegrees = angleDegrees;
    return brush;
}

Brush Brush::radial(const Color& centerColor, const Color& edgeColor) {
    Brush brush;
    brush.kind = BrushKind::RadialGradient;
    brush.startColor = centerColor;
    brush.midColor = edgeColor;
    brush.endColor = edgeColor;
    return brush;
}

Brush Brush::conic(float startAngleDegrees, const Color& startColor, const Color& endColor) {
    Brush brush;
    brush.kind = BrushKind::ConicGradient;
    brush.startColor = startColor;
    brush.midColor = endColor;
    brush.endColor = endColor;
    brush.angleDegrees = startAngleDegrees;
    return brush;
}

Brush Brush::conic(
    float startAngleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop) {
    Brush brush;
    brush.kind = BrushKind::ConicGradient;
    brush.startColor = startColor;
    brush.midColor = midColor;
    brush.endColor = endColor;
    brush.midStop = std::clamp(midStop, 0.01f, 0.99f);
    brush.hasMidStop = true;
    brush.angleDegrees = startAngleDegrees;
    return brush;
}

bool Brush::isVisible() const {
    if (kind == BrushKind::None) {
        return false;
    }
    if (kind == BrushKind::Solid) {
        return startColor.a > 0.0f;
    }
    return startColor.a > 0.0f || endColor.a > 0.0f || (hasMidStop && midColor.a > 0.0f);
}

Brush Brush::withOpacity(float factor) const {
    Brush result = *this;
    result.startColor = result.startColor.withOpacity(factor);
    result.midColor = result.midColor.withOpacity(factor);
    result.endColor = result.endColor.withOpacity(factor);
    return result;
}

Brush Brush::repeated(float repeatFraction) const {
    Brush result = *this;
    result.repeating = true;
    result.repeatPeriod = std::clamp(repeatFraction, 0.02f, 1.0f);
    return result;
}

Brush linearGradient(float angleDegrees, const Color& startColor, const Color& endColor) {
    return Brush::linear(angleDegrees, startColor, endColor);
}

Brush linearGradient(std::string_view startHex, std::string_view endHex) {
    return Brush::linear(180.0f, Color::fromHex(startHex), Color::fromHex(endHex));
}

Brush linearGradient(float angleDegrees, std::string_view startHex, std::string_view endHex) {
    return Brush::linear(angleDegrees, Color::fromHex(startHex), Color::fromHex(endHex));
}

Brush linearGradient(
    float angleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop) {
    return Brush::linear(angleDegrees, startColor, midColor, endColor, midStop);
}

Brush linearGradient(
    float angleDegrees,
    std::string_view startHex,
    std::string_view midHex,
    std::string_view endHex,
    float midStop) {
    return Brush::linear(
        angleDegrees,
        Color::fromHex(startHex),
        Color::fromHex(midHex),
        Color::fromHex(endHex),
        midStop);
}

Brush radialGradient(const Color& centerColor, const Color& edgeColor) {
    return Brush::radial(centerColor, edgeColor);
}

Brush radialGradient(std::string_view centerHex, std::string_view edgeHex) {
    return Brush::radial(Color::fromHex(centerHex), Color::fromHex(edgeHex));
}

Brush conicGradient(float startAngleDegrees, const Color& startColor, const Color& endColor) {
    return Brush::conic(startAngleDegrees, startColor, endColor);
}

Brush conicGradient(float startAngleDegrees, std::string_view startHex, std::string_view endHex) {
    return Brush::conic(startAngleDegrees, Color::fromHex(startHex), Color::fromHex(endHex));
}

Brush conicGradient(
    float startAngleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop) {
    return Brush::conic(startAngleDegrees, startColor, midColor, endColor, midStop);
}

Brush repeatingLinearGradient(
    float angleDegrees,
    const Color& startColor,
    const Color& endColor,
    float repeatFraction) {
    return Brush::linear(angleDegrees, startColor, endColor).repeated(repeatFraction);
}

Brush repeatingLinearGradient(
    float angleDegrees,
    std::string_view startHex,
    std::string_view endHex,
    float repeatFraction) {
    return Brush::linear(angleDegrees, Color::fromHex(startHex), Color::fromHex(endHex))
        .repeated(repeatFraction);
}

Brush repeatingRadialGradient(
    const Color& centerColor,
    const Color& edgeColor,
    float repeatFraction) {
    return Brush::radial(centerColor, edgeColor).repeated(repeatFraction);
}
}
