#include "Style/StyleToken.h"

#include "Style/StyleStore.h"

namespace holo {

VariableRef var(std::string_view name) {
    return VariableRef{std::string(name)};
}

LightDarkColor lightDark(const Color& lightColor, const Color& darkColor) {
    return LightDarkColor{lightColor, darkColor};
}

LightDarkColor lightDark(std::string_view lightHex, std::string_view darkHex) {
    return LightDarkColor{Color::fromHex(lightHex), Color::fromHex(darkHex)};
}

ColorSpec::ColorSpec(const Color& color)
    : _kind(Kind::Literal), _primary(color) {
}

ColorSpec::ColorSpec(const char* hex)
    : _kind(Kind::Literal), _primary(Color::fromHex(hex != nullptr ? hex : "")) {
}

ColorSpec::ColorSpec(std::string_view hex)
    : _kind(Kind::Literal), _primary(Color::fromHex(hex)) {
}

ColorSpec::ColorSpec(const LightDarkColor& pair)
    : _kind(Kind::LightDarkPair), _primary(pair.lightValue), _secondary(pair.darkValue) {
}

ColorSpec::ColorSpec(const VariableRef& variableRef)
    : _kind(Kind::Variable), _varName(variableRef.name) {
}

bool ColorSpec::isSet() const {
    return _kind != Kind::Unset;
}

Color ColorSpec::resolve(Theme activeTheme, const StyleStore* store, const Color& fallback) const {
    if (_kind == Kind::Literal) {
        return _primary;
    }
    if (_kind == Kind::LightDarkPair) {
        return activeTheme == Theme::Light ? _primary : _secondary;
    }
    if (_kind == Kind::Variable && store != nullptr) {
        return store->resolveColorVar(_varName, fallback);
    }
    return fallback;
}

BrushSpec::BrushSpec(const Brush& brush)
    : _kind(Kind::LiteralBrush), _brush(brush) {
}

BrushSpec::BrushSpec(const Color& color)
    : _kind(Kind::ColorDriven), _colorSpec(color) {
}

BrushSpec::BrushSpec(const char* hex)
    : _kind(Kind::ColorDriven), _colorSpec(hex) {
}

BrushSpec::BrushSpec(std::string_view hex)
    : _kind(Kind::ColorDriven), _colorSpec(hex) {
}

BrushSpec::BrushSpec(const LightDarkColor& pair)
    : _kind(Kind::ColorDriven), _colorSpec(pair) {
}

BrushSpec::BrushSpec(const VariableRef& variableRef)
    : _kind(Kind::ColorDriven), _colorSpec(variableRef) {
}

bool BrushSpec::isSet() const {
    return _kind != Kind::Unset;
}

Brush BrushSpec::resolve(Theme activeTheme, const StyleStore* store) const {
    if (_kind == Kind::LiteralBrush) {
        return _brush;
    }
    if (_kind == Kind::ColorDriven) {
        return Brush::solid(_colorSpec.resolve(activeTheme, store, Color(0.0f, 0.0f, 0.0f, 0.0f)));
    }
    return Brush::none();
}

}
