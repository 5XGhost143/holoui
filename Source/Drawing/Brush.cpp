#include "Drawing/Brush.h"

#include <algorithm>
#include <vector>

namespace holo {
namespace {
Brush buildGradientFromStops(BrushKind kind, float angleDegrees, std::span<const GradientStop> rawStops) {
    if (rawStops.empty()) {
        return Brush::none();
    }
    if (rawStops.size() == 1) {
        return Brush::solid(rawStops.front().color);
    }

    std::vector<GradientStop> sorted(rawStops.begin(), rawStops.end());
    for (GradientStop& stop : sorted) {
        stop.position = std::clamp(stop.position, 0.0f, 1.0f);
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const GradientStop& a, const GradientStop& b) {
        return a.position < b.position;
    });

    Brush brush;
    brush.kind = kind;
    brush.angleDegrees = angleDegrees;
    brush.startColor = sorted.front().color;
    brush.endColor = sorted.back().color;

    if (sorted.size() == 2) {
        brush.midColor = brush.endColor;
        return brush;
    }

    auto assignInterior = [&](size_t slot, const GradientStop& s) {
        const float clampedPos = std::clamp(s.position, 0.01f, 0.99f);
        if (slot == 0) {
            brush.midColor = s.color;
            brush.midStop = clampedPos;
            brush.hasMidStop = true;
        } else if (slot == 1) {
            brush.stop3Color = s.color;
            brush.stop3 = std::clamp(clampedPos, brush.midStop + 0.002f, 0.99f);
        } else if (slot == 2) {
            brush.stop4Color = s.color;
            brush.stop4 = std::clamp(clampedPos, brush.stop3 + 0.002f, 0.995f);
        }
    };

    if (sorted.size() <= 5) {
        for (size_t i = 1; i + 1 < sorted.size(); i++) {
            assignInterior(i - 1, sorted[i]);
        }
    } else {
        const size_t last = sorted.size() - 1;
        assignInterior(0, sorted[std::max<size_t>(1, last / 4)]);
        assignInterior(1, sorted[std::max<size_t>(2, last / 2)]);
        assignInterior(2, sorted[std::min(last - 1, (last * 3) / 4)]);
    }
    return brush;
}
}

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

Brush Brush::linear(float angleDegrees, std::span<const GradientStop> stops) {
    return buildGradientFromStops(BrushKind::LinearGradient, angleDegrees, stops);
}

Brush Brush::radial(std::span<const GradientStop> stops) {
    return buildGradientFromStops(BrushKind::RadialGradient, 0.0f, stops);
}

Brush Brush::conic(float startAngleDegrees, std::span<const GradientStop> stops) {
    return buildGradientFromStops(BrushKind::ConicGradient, startAngleDegrees, stops);
}

bool Brush::isVisible() const {
    if (kind == BrushKind::None) {
        return false;
    }
    if (kind == BrushKind::Solid) {
        return startColor.a > 0.0f;
    }
    return startColor.a > 0.0f ||
        endColor.a > 0.0f ||
        (hasMidStop && midColor.a > 0.0f) ||
        (stop3 >= 0.0f && stop3Color.a > 0.0f) ||
        (stop4 >= 0.0f && stop4Color.a > 0.0f);
}

Brush Brush::withOpacity(float factor) const {
    Brush result = *this;
    result.startColor = result.startColor.withOpacity(factor);
    result.midColor = result.midColor.withOpacity(factor);
    result.stop3Color = result.stop3Color.withOpacity(factor);
    result.stop4Color = result.stop4Color.withOpacity(factor);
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

Brush linearGradient(float angleDegrees, std::initializer_list<GradientStop> stops) {
    return Brush::linear(angleDegrees, std::span<const GradientStop>(stops.begin(), stops.size()));
}

Brush radialGradient(const Color& centerColor, const Color& edgeColor) {
    return Brush::radial(centerColor, edgeColor);
}

Brush radialGradient(std::string_view centerHex, std::string_view edgeHex) {
    return Brush::radial(Color::fromHex(centerHex), Color::fromHex(edgeHex));
}

Brush radialGradient(std::initializer_list<GradientStop> stops) {
    return Brush::radial(std::span<const GradientStop>(stops.begin(), stops.size()));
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

Brush conicGradient(float startAngleDegrees, std::initializer_list<GradientStop> stops) {
    return Brush::conic(startAngleDegrees, std::span<const GradientStop>(stops.begin(), stops.size()));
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
