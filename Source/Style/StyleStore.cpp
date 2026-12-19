#include "Style/StyleStore.h"

#include "Style/StyleToken.h"

#include <algorithm>

namespace holo {
namespace {
constexpr float kDefaultTokenRadius = 10.0f;
constexpr float kDefaultTokenGap = 12.0f;
constexpr float kDefaultTokenPadding = 16.0f;

uint64_t hashVarName(std::string_view name) {
    uint64_t hash = 14695981039346656037ULL;
    for (char ch : name) {
        hash ^= static_cast<uint8_t>(ch);
        hash *= 1099511628211ULL;
    }
    return hash == 0 ? 1 : hash;
}

template <typename Map>
void collectSortedKeys(const Map& source, std::vector<std::string>& outKeys) {
    source.forEach([&](uint64_t, const auto& entry) {
        if (std::find(outKeys.begin(), outKeys.end(), entry.name) == outKeys.end()) {
            outKeys.emplace_back(entry.name);
        }
    });
    std::sort(outKeys.begin(), outKeys.end());
}

void setPaletteColor(StyleStore::ThemePalette& palette, std::string_view name, const Color& color) {
    const std::string_view interned = internStyleString(name);
    palette.colors[hashVarName(interned)] = StyleStore::ColorEntry{interned, color};
}

void setPaletteLength(StyleStore::ThemePalette& palette, std::string_view name, const Length& value) {
    const std::string_view interned = internStyleString(name);
    palette.lengths[hashVarName(interned)] = StyleStore::LengthEntry{interned, value};
}

struct BuiltinThemes {
    StyleStore::ThemePalette dark;
    StyleStore::ThemePalette light;
    StyleStore::ThemePalette highContrast;
    StyleStore::ThemePalette midnight;
    StyleStore::ThemePalette nord;

    BuiltinThemes() {
        auto fillLengths = [](StyleStore::ThemePalette& palette, float radiusPx) {
            setPaletteLength(palette, "radius", Length::px(radiusPx));
            setPaletteLength(palette, "gap", Length::px(kDefaultTokenGap));
            setPaletteLength(palette, "padding", Length::px(kDefaultTokenPadding));
        };

        setPaletteColor(dark, "bg", Color::fromHex("#11111b"));
        setPaletteColor(dark, "surface", Color::fromHex("#1e1e2e"));
        setPaletteColor(dark, "surface-elevated", Color::fromHex("#28283d"));
        setPaletteColor(dark, "text", Color::fromHex("#f8fafc"));
        setPaletteColor(dark, "text-muted", rgba(203, 213, 225, 0.72f));
        setPaletteColor(dark, "border", rgba(255, 255, 255, 0.12f));
        setPaletteColor(dark, "accent", Color::fromHex("#4a8cff"));
        setPaletteColor(dark, "accent-hover", Color::fromHex("#60a5fa"));
        setPaletteColor(dark, "danger", Color::fromHex("#ef4444"));
        setPaletteColor(dark, "success", Color::fromHex("#22c55e"));
        setPaletteColor(dark, "warning", Color::fromHex("#f59e0b"));
        setPaletteColor(dark, "info", Color::fromHex("#38bdf8"));
        fillLengths(dark, kDefaultTokenRadius);

        setPaletteColor(light, "bg", Color::fromHex("#f1f5f9"));
        setPaletteColor(light, "surface", Color::fromHex("#ffffff"));
        setPaletteColor(light, "surface-elevated", Color::fromHex("#f8fafc"));
        setPaletteColor(light, "text", Color::fromHex("#0f172a"));
        setPaletteColor(light, "text-muted", rgba(51, 65, 85, 0.75f));
        setPaletteColor(light, "border", rgba(15, 23, 42, 0.12f));
        setPaletteColor(light, "accent", Color::fromHex("#2563eb"));
        setPaletteColor(light, "accent-hover", Color::fromHex("#3b82f6"));
        setPaletteColor(light, "danger", Color::fromHex("#dc2626"));
        setPaletteColor(light, "success", Color::fromHex("#16a34a"));
        setPaletteColor(light, "warning", Color::fromHex("#d97706"));
        setPaletteColor(light, "info", Color::fromHex("#0284c7"));
        fillLengths(light, kDefaultTokenRadius);

        setPaletteColor(highContrast, "bg", Color::fromHex("#000000"));
        setPaletteColor(highContrast, "surface", Color::fromHex("#0a0a0a"));
        setPaletteColor(highContrast, "surface-elevated", Color::fromHex("#141414"));
        setPaletteColor(highContrast, "text", Color::fromHex("#ffffff"));
        setPaletteColor(highContrast, "text-muted", Color::fromHex("#e2e8f0"));
        setPaletteColor(highContrast, "border", Color::fromHex("#ffffff"));
        setPaletteColor(highContrast, "accent", Color::fromHex("#38bdf8"));
        setPaletteColor(highContrast, "accent-hover", Color::fromHex("#7dd3fc"));
        setPaletteColor(highContrast, "danger", Color::fromHex("#ff4d4d"));
        setPaletteColor(highContrast, "success", Color::fromHex("#4ade80"));
        setPaletteColor(highContrast, "warning", Color::fromHex("#facc15"));
        setPaletteColor(highContrast, "info", Color::fromHex("#38bdf8"));
        fillLengths(highContrast, 6.0f);

        setPaletteColor(midnight, "bg", Color::fromHex("#090b12"));
        setPaletteColor(midnight, "surface", Color::fromHex("#101420"));
        setPaletteColor(midnight, "surface-elevated", Color::fromHex("#181e30"));
        setPaletteColor(midnight, "text", Color::fromHex("#e2e8f0"));
        setPaletteColor(midnight, "text-muted", rgba(148, 163, 184, 0.78f));
        setPaletteColor(midnight, "border", rgba(148, 163, 184, 0.16f));
        setPaletteColor(midnight, "accent", Color::fromHex("#6366f1"));
        setPaletteColor(midnight, "accent-hover", Color::fromHex("#818cf8"));
        setPaletteColor(midnight, "danger", Color::fromHex("#f43f5e"));
        setPaletteColor(midnight, "success", Color::fromHex("#10b981"));
        setPaletteColor(midnight, "warning", Color::fromHex("#f59e0b"));
        setPaletteColor(midnight, "info", Color::fromHex("#38bdf8"));
        fillLengths(midnight, 12.0f);

        setPaletteColor(nord, "bg", Color::fromHex("#2e3440"));
        setPaletteColor(nord, "surface", Color::fromHex("#3b4252"));
        setPaletteColor(nord, "surface-elevated", Color::fromHex("#434c5e"));
        setPaletteColor(nord, "text", Color::fromHex("#eceff4"));
        setPaletteColor(nord, "text-muted", Color::fromHex("#d8dee9"));
        setPaletteColor(nord, "border", rgba(216, 222, 233, 0.18f));
        setPaletteColor(nord, "accent", Color::fromHex("#88c0d0"));
        setPaletteColor(nord, "accent-hover", Color::fromHex("#8fbcbb"));
        setPaletteColor(nord, "danger", Color::fromHex("#bf616a"));
        setPaletteColor(nord, "success", Color::fromHex("#a3be8c"));
        setPaletteColor(nord, "warning", Color::fromHex("#ebcb8b"));
        setPaletteColor(nord, "info", Color::fromHex("#81a1c1"));
        fillLengths(nord, 8.0f);
    }
};

const BuiltinThemes& builtinThemes() {
    static const BuiltinThemes themes;
    return themes;
}
}

ThemePreset& ThemePreset::color(std::string_view name, const Color& value) {
    colors.emplace_back(std::string(name), value);
    return *this;
}

ThemePreset& ThemePreset::color(std::string_view name, std::string_view hex) {
    return color(name, Color::fromHex(hex));
}

ThemePreset& ThemePreset::length(std::string_view name, const Length& value) {
    lengths.emplace_back(std::string(name), value);
    return *this;
}

ThemePreset& ThemePreset::length(std::string_view name, float pixels) {
    return length(name, Length::px(pixels));
}

ThemePreset& ThemePreset::length(std::string_view name, int pixels) {
    return length(name, Length::px(static_cast<float>(pixels)));
}

StyleStore::StyleStore() = default;

void StyleStore::setTheme(Theme theme) {
    _theme = theme;
    _activeCustomTheme.clear();
}

bool StyleStore::setTheme(std::string_view name) {
    const CustomThemeEntry* entry = findCustomTheme(name);
    if (entry == nullptr) {
        return false;
    }
    _theme = entry->base;
    _activeCustomTheme = entry->name;
    return true;
}

Theme StyleStore::theme() const {
    return _theme;
}

void StyleStore::registerTheme(std::string_view name, const ThemePreset& preset) {
    if (name.empty()) {
        return;
    }
    ThemePalette palette;
    for (const auto& entry : preset.colors) {
        setPaletteColor(palette, entry.first, entry.second);
    }
    for (const auto& entry : preset.lengths) {
        setPaletteLength(palette, entry.first, entry.second);
    }
    if (CustomThemeEntry* existing = findCustomTheme(name)) {
        existing->base = preset.base;
        existing->palette = std::move(palette);
    } else {
        CustomThemeEntry created;
        created.name = std::string(name);
        created.base = preset.base;
        created.palette = std::move(palette);
        _customThemes.push_back(std::move(created));
    }
    if (_activeCustomTheme == name) {
        _theme = preset.base;
    }
}

bool StyleStore::unregisterTheme(std::string_view name) {
    const auto it = std::find_if(
        _customThemes.begin(),
        _customThemes.end(),
        [name](const CustomThemeEntry& entry) {
            return entry.name == name;
        });
    if (it == _customThemes.end()) {
        return false;
    }
    if (_activeCustomTheme == name) {
        _activeCustomTheme.clear();
    }
    _customThemes.erase(it);
    return true;
}

bool StyleStore::hasTheme(std::string_view name) const {
    return findCustomTheme(name) != nullptr;
}

std::string_view StyleStore::activeCustomTheme() const {
    return _activeCustomTheme;
}

std::vector<std::string> StyleStore::customThemeNames() const {
    std::vector<std::string> names;
    names.reserve(_customThemes.size());
    for (const CustomThemeEntry& entry : _customThemes) {
        names.push_back(entry.name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

void StyleStore::setColorVar(std::string_view name, const Color& color) {
    const std::string_view interned = internStyleString(name);
    _userColors[hashVarName(interned)] = ColorEntry{interned, color};
}

void StyleStore::setColorVar(std::string_view name, std::string_view hex) {
    setColorVar(name, Color::fromHex(hex));
}

void StyleStore::setLengthVar(std::string_view name, const Length& value) {
    const std::string_view interned = internStyleString(name);
    _userLengths[hashVarName(interned)] = LengthEntry{interned, value};
}

void StyleStore::resetUserVars() {
    _userColors.reset();
    _userLengths.reset();
}

std::vector<std::string> StyleStore::colorVarNames() const {
    std::vector<std::string> names;
    collectSortedKeys(activeDefaults().colors, names);
    if (const ThemePalette* custom = activeCustomPalette()) {
        collectSortedKeys(custom->colors, names);
    }
    collectSortedKeys(_userColors, names);
    return names;
}

std::vector<std::string> StyleStore::lengthVarNames() const {
    std::vector<std::string> names;
    collectSortedKeys(activeDefaults().lengths, names);
    if (const ThemePalette* custom = activeCustomPalette()) {
        collectSortedKeys(custom->lengths, names);
    }
    collectSortedKeys(_userLengths, names);
    return names;
}

const StyleStore::ThemePalette& StyleStore::activeDefaults() const {
    const BuiltinThemes& themes = builtinThemes();
    switch (_theme) {
    case Theme::Light:
        return themes.light;
    case Theme::HighContrast:
        return themes.highContrast;
    case Theme::Midnight:
        return themes.midnight;
    case Theme::Nord:
        return themes.nord;
    case Theme::Dark:
    default:
        return themes.dark;
    }
}

const StyleStore::ThemePalette* StyleStore::activeCustomPalette() const {
    if (_activeCustomTheme.empty()) {
        return nullptr;
    }
    const CustomThemeEntry* entry = findCustomTheme(_activeCustomTheme);
    return entry != nullptr ? &entry->palette : nullptr;
}

StyleStore::CustomThemeEntry* StyleStore::findCustomTheme(std::string_view name) {
    for (CustomThemeEntry& entry : _customThemes) {
        if (entry.name == name) {
            return &entry;
        }
    }
    return nullptr;
}

const StyleStore::CustomThemeEntry* StyleStore::findCustomTheme(std::string_view name) const {
    for (const CustomThemeEntry& entry : _customThemes) {
        if (entry.name == name) {
            return &entry;
        }
    }
    return nullptr;
}

Color StyleStore::resolveColorVar(std::string_view name, const Color& fallback) const {
    const uint64_t key = hashVarName(name);
    if (!_userColors.empty()) {
        if (const ColorEntry* found = _userColors.find(key)) {
            if (found->name == name) {
                return found->value;
            }
        }
    }

    if (const ThemePalette* custom = activeCustomPalette()) {
        if (const ColorEntry* found = custom->colors.find(key)) {
            if (found->name == name) {
                return found->value;
            }
        }
    }

    const ThemePalette& palette = activeDefaults();
    if (const ColorEntry* found = palette.colors.find(key)) {
        if (found->name == name) {
            return found->value;
        }
    }
    return fallback;
}

float StyleStore::resolveLengthVar(
    std::string_view name,
    const LengthEvalContext& context,
    float fallbackPixels) const {
    const uint64_t key = hashVarName(name);
    if (!_userLengths.empty()) {
        if (const LengthEntry* found = _userLengths.find(key)) {
            if (found->name == name) {
                return found->value.resolve(context, fallbackPixels);
            }
        }
    }

    if (const ThemePalette* custom = activeCustomPalette()) {
        if (const LengthEntry* found = custom->lengths.find(key)) {
            if (found->name == name) {
                return found->value.resolve(context, fallbackPixels);
            }
        }
    }

    const ThemePalette& palette = activeDefaults();
    if (const LengthEntry* found = palette.lengths.find(key)) {
        if (found->name == name) {
            return found->value.resolve(context, fallbackPixels);
        }
    }
    return fallbackPixels;
}

std::string StyleStore::exportThemeJson() const {
    std::string out = "{\n  \"colors\": {\n";
    const std::vector<std::string> colNames = colorVarNames();
    for (size_t i = 0; i < colNames.size(); i++) {
        const Color c = resolveColorVar(colNames[i]);
        char hexBuf[16]{};
        const int r = static_cast<int>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f + 0.5f);
        const int g = static_cast<int>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f + 0.5f);
        const int b = static_cast<int>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f + 0.5f);
        const int a = static_cast<int>(std::clamp(c.a, 0.0f, 1.0f) * 255.0f + 0.5f);
        std::snprintf(hexBuf, sizeof(hexBuf), "#%02x%02x%02x%02x", r, g, b, a);
        out += "    \"" + colNames[i] + "\": \"" + hexBuf + "\"";
        if (i + 1 < colNames.size()) {
            out.push_back(',');
        }
        out.push_back('\n');
    }
    out += "  },\n  \"lengths\": {\n";
    const std::vector<std::string> lenNames = lengthVarNames();
    LengthEvalContext lenCtx;
    for (size_t i = 0; i < lenNames.size(); i++) {
        const float px = resolveLengthVar(lenNames[i], lenCtx, 0.0f);
        char numBuf[32]{};
        std::snprintf(numBuf, sizeof(numBuf), "%.2f", static_cast<double>(px));
        out += "    \"" + lenNames[i] + "\": " + numBuf;
        if (i + 1 < lenNames.size()) {
            out.push_back(',');
        }
        out.push_back('\n');
    }
    out += "  }\n}\n";
    return out;
}

bool StyleStore::importThemeJson(std::string_view json) {
    if (json.empty()) {
        return false;
    }
    size_t updated = 0;
    size_t pos = 0;
    while (pos < json.size()) {
        const size_t q1 = json.find('"', pos);
        if (q1 == std::string_view::npos) {
            break;
        }
        const size_t q2 = json.find('"', q1 + 1);
        if (q2 == std::string_view::npos) {
            break;
        }
        const std::string_view key = json.substr(q1 + 1, q2 - q1 - 1);
        pos = q2 + 1;
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\n' ||
            json[pos] == '\r')) {
            pos += 1;
        }
        if (pos >= json.size() || json[pos] != ':') {
            continue;
        }
        pos += 1;
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\n' ||
            json[pos] == '\r')) {
            pos += 1;
        }
        if (pos >= json.size()) {
            break;
        }
        if (json[pos] == '"') {
            const size_t vEnd = json.find('"', pos + 1);
            if (vEnd == std::string_view::npos) {
                break;
            }
            const std::string_view hex = json.substr(pos + 1, vEnd - pos - 1);
            if (!hex.empty() && hex[0] == '#') {
                setColorVar(key, hex);
                updated += 1;
            }
            pos = vEnd + 1;
        } else if (json[pos] != '{' && json[pos] != '[') {
            const std::string numSlice(json.substr(pos, std::min<size_t>(32, json.size() - pos)));
            char* endPtr = nullptr;
            const float px = std::strtof(numSlice.c_str(), &endPtr);
            if (endPtr != numSlice.c_str()) {
                setLengthVar(key, Length::px(px));
                updated += 1;
                pos += static_cast<size_t>(endPtr - numSlice.c_str());
            }
        }
    }
    return updated > 0;
}
}
