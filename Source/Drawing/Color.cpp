#include "Drawing/Color.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace holo {
namespace {
constexpr float kByteScale = 255.0f;
constexpr float kFullCircleDegrees = 360.0f;
constexpr float kPercentScale = 100.0f;
constexpr int kMaxHexNibble = 15;
constexpr int kHexNibbleExpand = 17;
constexpr int kMaxHexByte = 255;

float clampUnit(float value) {
    if (!(value > 0.0f)) {
        return 0.0f;
    }
    return value < 1.0f ? value : 1.0f;
}

bool equalsIgnoreCase(std::string_view lhs, std::string_view rhs) {
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (size_t i = 0; i < lhs.size(); i++) {
        const auto a = static_cast<unsigned char>(lhs[i]);
        const auto b = static_cast<unsigned char>(rhs[i]);
        if (std::tolower(a) != std::tolower(b)) {
            return false;
        }
    }
    return true;
}

int parseHexDigit(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return 10 + (character - 'a');
    }
    if (character >= 'A' && character <= 'F') {
        return 10 + (character - 'A');
    }
    return -1;
}

int parseHexByte(char high, char low) {
    const int highValue = parseHexDigit(high);
    const int lowValue = parseHexDigit(low);
    if (highValue < 0 || lowValue < 0) {
        return -1;
    }
    return (highValue << 4) | lowValue;
}

float hueToChannel(float p, float q, float t) {
    float wrapped = t;
    if (wrapped < 0.0f) {
        wrapped += 1.0f;
    }
    if (wrapped > 1.0f) {
        wrapped -= 1.0f;
    }
    if (wrapped < 1.0f / 6.0f) {
        return p + (q - p) * 6.0f * wrapped;
    }
    if (wrapped < 0.5f) {
        return q;
    }
    if (wrapped < 2.0f / 3.0f) {
        return p + (q - p) * (2.0f / 3.0f - wrapped) * 6.0f;
    }
    return p;
}
}

uint32_t Color::toRgba8() const {
    const uint32_t redByte = static_cast<uint32_t>(std::lround(clampUnit(r) * kByteScale));
    const uint32_t greenByte = static_cast<uint32_t>(std::lround(clampUnit(g) * kByteScale));
    const uint32_t blueByte = static_cast<uint32_t>(std::lround(clampUnit(b) * kByteScale));
    const uint32_t alphaByte = static_cast<uint32_t>(std::lround(clampUnit(a) * kByteScale));
    return redByte | (greenByte << 8) | (blueByte << 16) | (alphaByte << 24);
}

Color Color::fromHex(std::string_view hex) {
    if (equalsIgnoreCase(hex, "transparent")) {
        return Color(0.0f, 0.0f, 0.0f, 0.0f);
    }

    std::string_view digits = hex;
    if (!digits.empty() && digits.front() == '#') {
        digits.remove_prefix(1);
    }

    if (digits.size() == 3 || digits.size() == 4) {
        const int redValue = parseHexDigit(digits[0]);
        const int greenValue = parseHexDigit(digits[1]);
        const int blueValue = parseHexDigit(digits[2]);
        const int alphaValue = digits.size() == 4 ? parseHexDigit(digits[3]) : kMaxHexNibble;
        if (redValue < 0 || greenValue < 0 || blueValue < 0 || alphaValue < 0) {
            return Color(0.0f, 0.0f, 0.0f, 1.0f);
        }
        return Color(
            static_cast<float>(redValue * kHexNibbleExpand) / kByteScale,
            static_cast<float>(greenValue * kHexNibbleExpand) / kByteScale,
            static_cast<float>(blueValue * kHexNibbleExpand) / kByteScale,
            static_cast<float>(alphaValue * kHexNibbleExpand) / kByteScale);
    }

    if (digits.size() == 6 || digits.size() == 8) {
        const int redValue = parseHexByte(digits[0], digits[1]);
        const int greenValue = parseHexByte(digits[2], digits[3]);
        const int blueValue = parseHexByte(digits[4], digits[5]);
        const int alphaValue = digits.size() == 8 ? parseHexByte(digits[6], digits[7]) : kMaxHexByte;
        if (redValue < 0 || greenValue < 0 || blueValue < 0 || alphaValue < 0) {
            return Color(0.0f, 0.0f, 0.0f, 1.0f);
        }
        return Color(
            static_cast<float>(redValue) / kByteScale,
            static_cast<float>(greenValue) / kByteScale,
            static_cast<float>(blueValue) / kByteScale,
            static_cast<float>(alphaValue) / kByteScale);
    }

    return Color(0.0f, 0.0f, 0.0f, 1.0f);
}

Color rgb(int red, int green, int blue) {
    return rgba(red, green, blue, 1.0f);
}

Color rgba(int red, int green, int blue, float alpha) {
    return Color(
        clampUnit(static_cast<float>(red) / kByteScale),
        clampUnit(static_cast<float>(green) / kByteScale),
        clampUnit(static_cast<float>(blue) / kByteScale),
        clampUnit(alpha));
}

Color hsl(float hueDegrees, float saturationPercent, float lightnessPercent, float alpha) {
    if (!std::isfinite(hueDegrees)) {
        hueDegrees = 0.0f;
    }
    float wrappedHue = std::fmod(hueDegrees, kFullCircleDegrees);
    if (wrappedHue < 0.0f) {
        wrappedHue += kFullCircleDegrees;
    }

    const float h = wrappedHue / kFullCircleDegrees;
    const float s = clampUnit(saturationPercent / kPercentScale);
    const float l = clampUnit(lightnessPercent / kPercentScale);

    if (s == 0.0f) {
        return Color(l, l, l, clampUnit(alpha));
    }

    const float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
    const float p = 2.0f * l - q;
    const float red = hueToChannel(p, q, h + 1.0f / 3.0f);
    const float green = hueToChannel(p, q, h);
    const float blue = hueToChannel(p, q, h - 1.0f / 3.0f);
    return Color(red, green, blue, clampUnit(alpha));
}
}
