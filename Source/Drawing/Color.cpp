#include "Drawing/Color.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace holo {
namespace {
constexpr float kByteScale = 255.0f;
constexpr float kFullCircleDegrees = 360.0f;
constexpr float kPercentScale = 100.0f;
constexpr float kDegreesToRadians = 3.14159265358979323846f / 180.0f;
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

float srgbToLinear(float c) {
    const float clamped = clampUnit(c);
    if (clamped <= 0.04045f) {
        return clamped / 12.92f;
    }
    return std::pow((clamped + 0.055f) / 1.055f, 2.4f);
}

float linearToSrgb(float c) {
    const float clamped = clampUnit(c);
    if (clamped <= 0.0031308f) {
        return clamped * 12.92f;
    }
    return 1.055f * std::pow(clamped, 1.0f / 2.4f) - 0.055f;
}

struct Oklab {
    float l = 0.0f;
    float a = 0.0f;
    float b = 0.0f;
};

Oklab srgbToOklab(const Color& color) {
    const float rLin = srgbToLinear(color.r);
    const float gLin = srgbToLinear(color.g);
    const float bLin = srgbToLinear(color.b);

    const float l = std::cbrt(0.4122214708f * rLin + 0.5363325363f * gLin + 0.0514459929f * bLin);
    const float m = std::cbrt(0.2119034982f * rLin + 0.6806995451f * gLin + 0.1073969566f * bLin);
    const float s = std::cbrt(0.0883024619f * rLin + 0.2817188376f * gLin + 0.6299787005f * bLin);

    return {
        0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
        1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
        0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s
    };
}

Color oklabToSrgb(const Oklab& lab, float alpha) {
    const float lPrime = lab.l + 0.3963377774f * lab.a + 0.2158037573f * lab.b;
    const float mPrime = lab.l - 0.1055613458f * lab.a - 0.0638541728f * lab.b;
    const float sPrime = lab.l - 0.0894841775f * lab.a - 1.2914855480f * lab.b;

    const float l = lPrime * lPrime * lPrime;
    const float m = mPrime * mPrime * mPrime;
    const float s = sPrime * sPrime * sPrime;

    const float rLin = +4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s;
    const float gLin = -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s;
    const float bLin = -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s;

    return Color(linearToSrgb(rLin), linearToSrgb(gLin), linearToSrgb(bLin), clampUnit(alpha));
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

Color oklch(float lightness, float chroma, float hueDegrees, float alpha) {
    const float safeL = clampUnit(lightness > 1.0f ? lightness / kPercentScale : lightness);
    const float safeC = std::isfinite(chroma) ? std::max(0.0f, chroma) : 0.0f;
    const float safeH = std::isfinite(hueDegrees) ? hueDegrees * kDegreesToRadians : 0.0f;
    const Oklab lab{
        safeL,
        safeC * std::cos(safeH),
        safeC * std::sin(safeH)
    };
    return oklabToSrgb(lab, alpha);
}

Color colorMix(const Color& first, const Color& second, float factor) {
    const float t = clampUnit(factor);
    const Oklab labA = srgbToOklab(first);
    const Oklab labB = srgbToOklab(second);
    const Oklab mixed{
        labA.l + (labB.l - labA.l) * t,
        labA.a + (labB.a - labA.a) * t,
        labA.b + (labB.b - labA.b) * t
    };
    const float mixedAlpha = clampUnit(first.a) + (clampUnit(second.a) - clampUnit(first.a)) * t;
    return oklabToSrgb(mixed, mixedAlpha);
}

Color Color::rgb(int red, int green, int blue) {
    return holo::rgb(red, green, blue);
}

Color Color::rgba(int red, int green, int blue, float alpha) {
    return holo::rgba(red, green, blue, alpha);
}

Color Color::hsl(float hueDegrees, float saturationPercent, float lightnessPercent, float alpha) {
    return holo::hsl(hueDegrees, saturationPercent, lightnessPercent, alpha);
}

Color Color::oklch(float lightness, float chroma, float hueDegrees, float alpha) {
    return holo::oklch(lightness, chroma, hueDegrees, alpha);
}
}
