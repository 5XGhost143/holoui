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
    std::string name;

    operator Length() const {
        return Length::variable(name);
    }
};

VariableRef var(std::string_view name);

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

    bool isSet() const;
    Color resolve(Theme activeTheme, const StyleStore* store, const Color& fallback = Color()) const;

private:
    enum class Kind : uint8_t {
        Unset = 0,
        Literal,
        LightDarkPair,
        Variable
    };

    Kind _kind = Kind::Unset;
    Color _primary;
    Color _secondary;
    std::string _varName;
};

class BrushSpec {
public:
    BrushSpec() = default;
    BrushSpec(const Brush& brush);
    BrushSpec(const Color& color);
    BrushSpec(const char* hex);
    BrushSpec(std::string_view hex);
    BrushSpec(const LightDarkColor& pair);
    BrushSpec(const VariableRef& variableRef);

    bool isSet() const;
    Brush resolve(Theme activeTheme, const StyleStore* store) const;

private:
    enum class Kind : uint8_t {
        Unset = 0,
        LiteralBrush,
        ColorDriven
    };

    Kind _kind = Kind::Unset;
    Brush _brush = Brush::none();
    ColorSpec _colorSpec;
};

}
