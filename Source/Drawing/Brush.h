#pragma once

#include "Drawing/Color.h"

#include <cstdint>
#include <initializer_list>
#include <span>
#include <string_view>

namespace holo {
struct GradientStop {
    Color color;
    float position = 0.0f;
};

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
    Color stop3Color;
    Color stop4Color;
    Color endColor;
    float midStop = 0.5f;
    float stop3 = -1.0f;
    float stop4 = -1.0f;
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
    static Brush linear(float angleDegrees, std::span<const GradientStop> stops);
    static Brush radial(const Color& centerColor, const Color& edgeColor);
    static Brush radial(std::span<const GradientStop> stops);
    static Brush conic(float startAngleDegrees, const Color& startColor, const Color& endColor);
    static Brush conic(
        float startAngleDegrees,
        const Color& startColor,
        const Color& midColor,
        const Color& endColor,
        float midStop = 0.5f);
    static Brush conic(float startAngleDegrees, std::span<const GradientStop> stops);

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
Brush linearGradient(float angleDegrees, std::initializer_list<GradientStop> stops);
Brush radialGradient(const Color& centerColor, const Color& edgeColor);
Brush radialGradient(std::string_view centerHex, std::string_view edgeHex);
Brush radialGradient(std::initializer_list<GradientStop> stops);
Brush conicGradient(float startAngleDegrees, const Color& startColor, const Color& endColor);
Brush conicGradient(float startAngleDegrees, std::string_view startHex, std::string_view endHex);
Brush conicGradient(
    float startAngleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop = 0.5f);
Brush conicGradient(float startAngleDegrees, std::initializer_list<GradientStop> stops);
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
