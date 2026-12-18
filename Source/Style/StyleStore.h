#pragma once

#include "Drawing/Color.h"
#include "Memory/FlatMap.h"
#include "Style/Length.h"
#include "Style/Theme.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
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
    Theme theme() const;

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
    const ThemePalette& activeDefaults() const;

    Theme _theme = Theme::Dark;
    FlatMap<uint64_t, ColorEntry> _userColors;
    FlatMap<uint64_t, LengthEntry> _userLengths;
};
}
