#pragma once

#include "Drawing/Color.h"

#include <cstdint>
#include <string_view>

namespace holo {
enum class BrushKind : uint8_t {
    None = 0,
    Solid = 1,
    LinearGradient = 2,
    RadialGradient = 3,
    ConicGradient = 4
};

struct Brush {
    BrushKind kind = BrushKind::None;
    Color startColor;
    Color midColor;
    Color endColor;
    float midStop = 0.5f;
    bool hasMidStop = false;
    bool repeating = false;
    float repeatPeriod = 1.0f;
    float angleDegrees = 180.0f;

    static Brush none();
    static Brush solid(const Color& color);
    static Brush solid(std::string_view hex);
    static Brush linear(float angleDegrees, const Color& startColor, const Color& endColor);
    static Brush linear(
        float angleDegrees,
        const Color& startColor,
        const Color& midColor,
        const Color& endColor,
        float midStop = 0.5f);
    static Brush radial(const Color& centerColor, const Color& edgeColor);
    static Brush conic(float startAngleDegrees, const Color& startColor, const Color& endColor);
    static Brush conic(
        float startAngleDegrees,
        const Color& startColor,
        const Color& midColor,
        const Color& endColor,
        float midStop = 0.5f);

    bool isVisible() const;
    Brush withOpacity(float factor) const;
    Brush repeated(float repeatFraction = 0.25f) const;
};

Brush linearGradient(float angleDegrees, const Color& startColor, const Color& endColor);
Brush linearGradient(std::string_view startHex, std::string_view endHex);
Brush linearGradient(float angleDegrees, std::string_view startHex, std::string_view endHex);
Brush linearGradient(
    float angleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop = 0.5f);
Brush linearGradient(
    float angleDegrees,
    std::string_view startHex,
    std::string_view midHex,
    std::string_view endHex,
    float midStop = 0.5f);
Brush radialGradient(const Color& centerColor, const Color& edgeColor);
Brush radialGradient(std::string_view centerHex, std::string_view edgeHex);
Brush conicGradient(float startAngleDegrees, const Color& startColor, const Color& endColor);
Brush conicGradient(float startAngleDegrees, std::string_view startHex, std::string_view endHex);
Brush conicGradient(
    float startAngleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop = 0.5f);
Brush repeatingLinearGradient(
    float angleDegrees,
    const Color& startColor,
    const Color& endColor,
    float repeatFraction = 0.25f);
Brush repeatingLinearGradient(
    float angleDegrees,
    std::string_view startHex,
    std::string_view endHex,
    float repeatFraction = 0.25f);
Brush repeatingRadialGradient(
    const Color& centerColor,
    const Color& edgeColor,
    float repeatFraction = 0.25f);
}
