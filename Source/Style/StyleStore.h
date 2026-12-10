#pragma once

#include "Drawing/Color.h"
#include "Style/Length.h"
#include "Style/Theme.h"

#include <string>
#include <string_view>
#include <unordered_map>

namespace holo {

class StyleStore {
public:
    StyleStore();

    void setTheme(Theme theme);
    Theme theme() const;

    void setColorVar(std::string_view name, const Color& color);
    void setColorVar(std::string_view name, std::string_view hex);
    void setLengthVar(std::string_view name, const Length& value);

    Color resolveColorVar(std::string_view name, const Color& fallback = Color()) const;
    float resolveLengthVar(
        std::string_view name,
        const LengthEvalContext& context,
        float fallbackPixels = 0.0f) const;

private:
    struct ThemePalette {
        std::unordered_map<std::string, Color> colors;
        std::unordered_map<std::string, Length> lengths;
    };

    void populateThemeDefaults();

    Theme _theme = Theme::Dark;
    ThemePalette _darkDefaults;
    ThemePalette _lightDefaults;
    std::unordered_map<std::string, Color> _userColors;
    std::unordered_map<std::string, Length> _userLengths;
};

}
