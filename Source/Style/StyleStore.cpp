#include "Style/StyleStore.h"

namespace holo {
namespace {
constexpr float kDefaultTokenRadius = 10.0f;
constexpr float kDefaultTokenGap = 12.0f;
constexpr float kDefaultTokenPadding = 16.0f;
}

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
    const auto found = _userColors.find(name);
    if (found != _userColors.end()) {
        found->second = color;
    } else {
        _userColors.emplace(std::string(name), color);
    }
}

void StyleStore::setColorVar(std::string_view name, std::string_view hex) {
    setColorVar(name, Color::fromHex(hex));
}

void StyleStore::setLengthVar(std::string_view name, const Length& value) {
    const auto found = _userLengths.find(name);
    if (found != _userLengths.end()) {
        found->second = value;
    } else {
        _userLengths.emplace(std::string(name), value);
    }
}

Color StyleStore::resolveColorVar(std::string_view name, const Color& fallback) const {
    const auto userIt = _userColors.find(name);
    if (userIt != _userColors.end()) {
        return userIt->second;
    }

    const ThemePalette& palette = _theme == Theme::Light ? _lightDefaults : _darkDefaults;
    const auto defIt = palette.colors.find(name);
    if (defIt != palette.colors.end()) {
        return defIt->second;
    }
    return fallback;
}

float StyleStore::resolveLengthVar(
    std::string_view name,
    const LengthEvalContext& context,
    float fallbackPixels) const {
    const auto userIt = _userLengths.find(name);
    if (userIt != _userLengths.end()) {
        return userIt->second.resolve(context, fallbackPixels);
    }

    const ThemePalette& palette = _theme == Theme::Light ? _lightDefaults : _darkDefaults;
    const auto defIt = palette.lengths.find(name);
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
    _darkDefaults.lengths["radius"] = Length::px(kDefaultTokenRadius);
    _darkDefaults.lengths["gap"] = Length::px(kDefaultTokenGap);
    _darkDefaults.lengths["padding"] = Length::px(kDefaultTokenPadding);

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
    _lightDefaults.lengths["radius"] = Length::px(kDefaultTokenRadius);
    _lightDefaults.lengths["gap"] = Length::px(kDefaultTokenGap);
    _lightDefaults.lengths["padding"] = Length::px(kDefaultTokenPadding);
}
}
