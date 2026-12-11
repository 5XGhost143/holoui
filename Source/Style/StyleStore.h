#pragma once

#include "Drawing/Color.h"
#include "Style/Length.h"
#include "Style/Theme.h"

#include <functional>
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
    struct TransparentStringHash {
        using is_transparent = void;

        size_t operator()(std::string_view key) const {
            return std::hash<std::string_view>{}(key);
        }
    };

    using ColorMap = std::unordered_map<std::string, Color, TransparentStringHash, std::equal_to<>>;
    using LengthMap = std::unordered_map<std::string, Length, TransparentStringHash, std::equal_to<>>;

    struct ThemePalette {
        ColorMap colors;
        LengthMap lengths;
    };

    void populateThemeDefaults();

    Theme _theme = Theme::Dark;
    ThemePalette _darkDefaults;
    ThemePalette _lightDefaults;
    ColorMap _userColors;
    LengthMap _userLengths;
};
}
