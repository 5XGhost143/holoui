#include "Style/StyleStore.h"

namespace holo {

StyleStore::StyleStore() {
    populateThemeDefaults();
}

void StyleStore::setTheme(Theme theme) {
    _theme = theme;
}

Theme StyleStore::theme() const {
    return _theme;
}

void StyleStore::setColorVar(std::string_view name, const Color& color) {
    _userColors[std::string(name)] = color;
}

void StyleStore::setColorVar(std::string_view name, std::string_view hex) {
    _userColors[std::string(name)] = Color::fromHex(hex);
}

void StyleStore::setLengthVar(std::string_view name, const Length& value) {
    _userLengths[std::string(name)] = value;
}

Color StyleStore::resolveColorVar(std::string_view name, const Color& fallback) const {
    const std::string key(name);
    const auto userIt = _userColors.find(key);
    if (userIt != _userColors.end()) {
        return userIt->second;
    }

    const ThemePalette& palette = _theme == Theme::Light ? _lightDefaults : _darkDefaults;
    const auto defIt = palette.colors.find(key);
    if (defIt != palette.colors.end()) {
        return defIt->second;
    }
    return fallback;
}

float StyleStore::resolveLengthVar(
    std::string_view name,
    const LengthEvalContext& context,
    float fallbackPixels) const {
    const std::string key(name);
    const auto userIt = _userLengths.find(key);
    if (userIt != _userLengths.end()) {
        return userIt->second.resolve(context, fallbackPixels);
    }

    const ThemePalette& palette = _theme == Theme::Light ? _lightDefaults : _darkDefaults;
    const auto defIt = palette.lengths.find(key);
    if (defIt != palette.lengths.end()) {
        return defIt->second.resolve(context, fallbackPixels);
    }
    return fallbackPixels;
}

void StyleStore::populateThemeDefaults() {
    _darkDefaults.colors["bg"] = Color::fromHex("#11111b");
    _darkDefaults.colors["surface"] = Color::fromHex("#1e1e2e");
    _darkDefaults.colors["surface-elevated"] = Color::fromHex("#28283d");
    _darkDefaults.colors["text"] = Color::fromHex("#f8fafc");
    _darkDefaults.colors["text-muted"] = rgba(203, 213, 225, 0.72f);
    _darkDefaults.colors["border"] = rgba(255, 255, 255, 0.12f);
    _darkDefaults.colors["accent"] = Color::fromHex("#4a8cff");
    _darkDefaults.colors["accent-hover"] = Color::fromHex("#60a5fa");
    _darkDefaults.colors["danger"] = Color::fromHex("#ef4444");
    _darkDefaults.colors["success"] = Color::fromHex("#22c55e");
    _darkDefaults.lengths["radius"] = Length::px(10.0f);
    _darkDefaults.lengths["gap"] = Length::px(12.0f);
    _darkDefaults.lengths["padding"] = Length::px(16.0f);

    _lightDefaults.colors["bg"] = Color::fromHex("#f1f5f9");
    _lightDefaults.colors["surface"] = Color::fromHex("#ffffff");
    _lightDefaults.colors["surface-elevated"] = Color::fromHex("#f8fafc");
    _lightDefaults.colors["text"] = Color::fromHex("#0f172a");
    _lightDefaults.colors["text-muted"] = rgba(51, 65, 85, 0.75f);
    _lightDefaults.colors["border"] = rgba(15, 23, 42, 0.12f);
    _lightDefaults.colors["accent"] = Color::fromHex("#2563eb");
    _lightDefaults.colors["accent-hover"] = Color::fromHex("#3b82f6");
    _lightDefaults.colors["danger"] = Color::fromHex("#dc2626");
    _lightDefaults.colors["success"] = Color::fromHex("#16a34a");
    _lightDefaults.lengths["radius"] = Length::px(10.0f);
    _lightDefaults.lengths["gap"] = Length::px(12.0f);
    _lightDefaults.lengths["padding"] = Length::px(16.0f);
}

}
