#pragma once

#include <cstdint>
#include <string_view>

namespace holo {
struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    constexpr Color() = default;

    constexpr Color(float red, float green, float blue, float alpha = 1.0f)
        : r(red), g(green), b(blue), a(alpha) {
    }

    constexpr Color withOpacity(float factor) const {
        const float clamped = factor < 0.0f ? 0.0f : (factor > 1.0f ? 1.0f : factor);
        return Color(r, g, b, a * clamped);
    }

    constexpr Color withAlpha(float alphaValue) const {
        const float clamped = alphaValue < 0.0f ? 0.0f : (alphaValue > 1.0f ? 1.0f : alphaValue);
        return Color(r, g, b, clamped);
    }

    uint32_t toRgba8() const;

    constexpr bool operator==(const Color& other) const {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }

    constexpr bool operator!=(const Color& other) const {
        return !(*this == other);
    }

    static Color fromHex(std::string_view hex);
    static Color rgb(int red, int green, int blue);
    static Color rgba(int red, int green, int blue, float alpha);
    static Color hsl(float hueDegrees, float saturationPercent, float lightnessPercent, float alpha = 1.0f);
    static Color oklch(float lightness, float chroma, float hueDegrees, float alpha = 1.0f);
};

Color rgb(int red, int green, int blue);
Color rgba(int red, int green, int blue, float alpha);
Color hsl(float hueDegrees, float saturationPercent, float lightnessPercent, float alpha = 1.0f);
Color oklch(float lightness, float chroma, float hueDegrees, float alpha = 1.0f);
Color colorMix(const Color& first, const Color& second, float factor = 0.5f);
}
