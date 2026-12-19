#pragma once

#include "Drawing/Brush.h"
#include "Drawing/Color.h"
#include "Style/Length.h"
#include "Style/Theme.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace holo {
class StyleStore;

struct VariableRef {
    std::string_view name;

    operator Length() const {
        return Length::variable(name);
    }
};

VariableRef var(std::string_view name);
std::string_view internStyleString(std::string_view text);
uint32_t internStyleStringId(std::string_view text);
std::string_view lookupStyleString(uint32_t id);

struct LightDarkColor {
    Color lightValue;
    Color darkValue;
};

LightDarkColor lightDark(const Color& lightColor, const Color& darkColor);
LightDarkColor lightDark(std::string_view lightHex, std::string_view darkHex);

class ColorSpec {
public:
    ColorSpec() = default;
    ColorSpec(const Color& color);
    ColorSpec(const char* hex);
    ColorSpec(std::string_view hex);
    ColorSpec(const LightDarkColor& pair);
    ColorSpec(const VariableRef& variableRef);
    ColorSpec(const ColorSpec& other);
    ColorSpec(ColorSpec&& other) noexcept;
    ColorSpec& operator=(const ColorSpec& other);
    ColorSpec& operator=(ColorSpec&& other) noexcept;
    ~ColorSpec();

    static ColorSpec withAlpha(const ColorSpec& base, float alpha);
    static ColorSpec mix(const ColorSpec& first, const ColorSpec& second, float factor);

    bool isSet() const;
    Color resolve(Theme activeTheme, const StyleStore* store, const Color& fallback = Color()) const;

private:
    enum class Kind : uint8_t {
        Unset = 0,
        Literal,
        LightDarkPair,
        Variable,
        WithAlpha,
        Mixed
    };

    static bool isPooledKind(Kind kind);

    Color _primary;
    uint32_t _dataHandle = 0;
    Kind _kind = Kind::Unset;
};

ColorSpec withAlpha(const ColorSpec& base, float alpha);
ColorSpec colorMix(const ColorSpec& first, const ColorSpec& second, float factor = 0.5f);

class BrushSpec {
public:
    BrushSpec() = default;
    BrushSpec(const Brush& brush);
    BrushSpec(const Color& color);
    BrushSpec(const char* hex);
    BrushSpec(std::string_view hex);
    BrushSpec(const LightDarkColor& pair);
    BrushSpec(const VariableRef& variableRef);
    BrushSpec(const ColorSpec& colorSpec);
    BrushSpec(const BrushSpec& other);
    BrushSpec(BrushSpec&& other) noexcept;
    BrushSpec& operator=(const BrushSpec& other);
    BrushSpec& operator=(BrushSpec&& other) noexcept;
    ~BrushSpec();

    bool isSet() const;
    Brush resolve(Theme activeTheme, const StyleStore* store) const;

private:
    enum class Kind : uint8_t {
        Unset = 0,
        LiteralBrush,
        ColorDriven
    };

    ColorSpec _colorSpec;
    uint32_t _brushHandle = 0;
    Kind _kind = Kind::Unset;
};

inline ColorSpec pick(bool condition, const ColorSpec& whenTrue, const ColorSpec& whenFalse) {
    return condition ? whenTrue : whenFalse;
}

inline BrushSpec pickBrush(bool condition, const BrushSpec& whenTrue, const BrushSpec& whenFalse) {
    return condition ? whenTrue : whenFalse;
}
}
