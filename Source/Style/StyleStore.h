#pragma once

#include "Drawing/Color.h"
#include "Memory/FlatMap.h"
#include "Style/Length.h"
#include "Style/Theme.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace holo {
struct ThemePreset {
    Theme base = Theme::Dark;
    std::vector<std::pair<std::string, Color>> colors;
    std::vector<std::pair<std::string, Length>> lengths;

    explicit ThemePreset(Theme baseTheme = Theme::Dark)
        : base(baseTheme) {
    }

    ThemePreset& color(std::string_view name, const Color& value);
    ThemePreset& color(std::string_view name, std::string_view hex);
    ThemePreset& length(std::string_view name, const Length& value);
    ThemePreset& length(std::string_view name, float pixels);
    ThemePreset& length(std::string_view name, int pixels);
};

class StyleStore {
public:
    struct ColorEntry {
        std::string_view name;
        Color value;
    };

    struct LengthEntry {
        std::string_view name;
        Length value;
    };

    struct ThemePalette {
        FlatMap<uint64_t, ColorEntry> colors;
        FlatMap<uint64_t, LengthEntry> lengths;
    };

    StyleStore();

    void setTheme(Theme theme);
    bool setTheme(std::string_view name);
    Theme theme() const;

    void registerTheme(std::string_view name, const ThemePreset& preset);
    bool unregisterTheme(std::string_view name);
    bool hasTheme(std::string_view name) const;
    std::string_view activeCustomTheme() const;
    std::vector<std::string> customThemeNames() const;

    void setColorVar(std::string_view name, const Color& color);
    void setColorVar(std::string_view name, std::string_view hex);
    void setLengthVar(std::string_view name, const Length& value);
    void resetUserVars();

    std::vector<std::string> colorVarNames() const;
    std::vector<std::string> lengthVarNames() const;

    Color resolveColorVar(std::string_view name, const Color& fallback = Color()) const;
    float resolveLengthVar(
        std::string_view name,
        const LengthEvalContext& context,
        float fallbackPixels = 0.0f) const;

    std::string exportThemeJson() const;
    bool importThemeJson(std::string_view json);

private:
    struct CustomThemeEntry {
        std::string name;
        Theme base = Theme::Dark;
        ThemePalette palette;
    };

    const ThemePalette& activeDefaults() const;
    const ThemePalette* activeCustomPalette() const;
    CustomThemeEntry* findCustomTheme(std::string_view name);
    const CustomThemeEntry* findCustomTheme(std::string_view name) const;

    Theme _theme = Theme::Dark;
    std::string _activeCustomTheme;
    std::vector<CustomThemeEntry> _customThemes;
    FlatMap<uint64_t, ColorEntry> _userColors;
    FlatMap<uint64_t, LengthEntry> _userLengths;
};
}
