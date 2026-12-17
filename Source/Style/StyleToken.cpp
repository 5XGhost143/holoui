#include "Style/StyleToken.h"

#include "Memory/HandlePool.h"
#include "Style/StyleStore.h"

#include <algorithm>
#include <deque>
#include <unordered_map>

namespace holo {
namespace {
struct CompositeColor {
    ColorSpec first;
    ColorSpec second;
    float scalar = 1.0f;
};

struct InternHash {
    using is_transparent = void;

    size_t operator()(std::string_view text) const {
        uint64_t hash = 14695981039346656037ULL;
        for (char ch : text) {
            hash ^= static_cast<uint8_t>(ch);
            hash *= 1099511628211ULL;
        }
        return static_cast<size_t>(hash);
    }
};

HandlePool<CompositeColor>& compositeColorPool() {
    static HandlePool<CompositeColor> pool;
    return pool;
}

HandlePool<Brush>& brushPool() {
    static HandlePool<Brush> pool;
    return pool;
}

struct StyleStringPool {
    std::deque<std::string> storage;
    std::unordered_map<std::string_view, uint32_t, InternHash, std::equal_to<>> index;
};

StyleStringPool& stringPool() {
    static StyleStringPool pool;
    return pool;
}
}

uint32_t internStyleStringId(std::string_view text) {
    if (text.empty()) {
        return 0;
    }
    StyleStringPool& pool = stringPool();
    const auto found = pool.index.find(text);
    if (found != pool.index.end()) {
        return found->second;
    }
    pool.storage.emplace_back(text);
    const uint32_t id = static_cast<uint32_t>(pool.storage.size());
    const std::string_view view(pool.storage.back());
    pool.index.emplace(view, id);
    return id;
}

std::string_view lookupStyleString(uint32_t id) {
    if (id == 0) {
        return std::string_view();
    }
    const StyleStringPool& pool = stringPool();
    if (id > pool.storage.size()) {
        return std::string_view();
    }
    return std::string_view(pool.storage[static_cast<size_t>(id - 1)]);
}

std::string_view internStyleString(std::string_view text) {
    return lookupStyleString(internStyleStringId(text));
}

VariableRef var(std::string_view name) {
    return VariableRef{internStyleString(name)};
}

LightDarkColor lightDark(const Color& lightColor, const Color& darkColor) {
    return LightDarkColor{lightColor, darkColor};
}

LightDarkColor lightDark(std::string_view lightHex, std::string_view darkHex) {
    return LightDarkColor{Color::fromHex(lightHex), Color::fromHex(darkHex)};
}

bool ColorSpec::isPooledKind(Kind kind) {
    return kind == Kind::LightDarkPair || kind == Kind::WithAlpha || kind == Kind::Mixed;
}

ColorSpec::ColorSpec(const Color& color)
    : _primary(color), _kind(Kind::Literal) {
}

ColorSpec::ColorSpec(const char* hex)
    : _primary(Color::fromHex(hex != nullptr ? hex : "")), _kind(Kind::Literal) {
}

ColorSpec::ColorSpec(std::string_view hex)
    : _primary(Color::fromHex(hex)), _kind(Kind::Literal) {
}

ColorSpec::ColorSpec(const LightDarkColor& pair)
    : _kind(Kind::LightDarkPair) {
    _dataHandle = compositeColorPool().create(
        CompositeColor{ColorSpec(pair.lightValue), ColorSpec(pair.darkValue), 1.0f});
}

ColorSpec::ColorSpec(const VariableRef& variableRef)
    : _dataHandle(internStyleStringId(variableRef.name)), _kind(Kind::Variable) {
}

ColorSpec::ColorSpec(const ColorSpec& other)
    : _primary(other._primary), _dataHandle(other._dataHandle), _kind(other._kind) {
    if (isPooledKind(_kind) && _dataHandle != 0) {
        compositeColorPool().retain(_dataHandle);
    }
}

ColorSpec::ColorSpec(ColorSpec&& other) noexcept
    : _primary(other._primary), _dataHandle(other._dataHandle), _kind(other._kind) {
    other._kind = Kind::Unset;
    other._dataHandle = 0;
}

ColorSpec& ColorSpec::operator=(const ColorSpec& other) {
    if (this != &other) {
        if (isPooledKind(other._kind) && other._dataHandle != 0) {
            compositeColorPool().retain(other._dataHandle);
        }
        if (isPooledKind(_kind) && _dataHandle != 0) {
            compositeColorPool().release(_dataHandle);
        }
        _primary = other._primary;
        _dataHandle = other._dataHandle;
        _kind = other._kind;
    }
    return *this;
}

ColorSpec& ColorSpec::operator=(ColorSpec&& other) noexcept {
    if (this != &other) {
        if (isPooledKind(_kind) && _dataHandle != 0) {
            compositeColorPool().release(_dataHandle);
        }
        _primary = other._primary;
        _dataHandle = other._dataHandle;
        _kind = other._kind;
        other._kind = Kind::Unset;
        other._dataHandle = 0;
    }
    return *this;
}

ColorSpec::~ColorSpec() {
    if (isPooledKind(_kind) && _dataHandle != 0) {
        compositeColorPool().release(_dataHandle);
        _dataHandle = 0;
    }
}

ColorSpec ColorSpec::withAlpha(const ColorSpec& base, float alpha) {
    ColorSpec spec;
    spec._kind = Kind::WithAlpha;
    spec._dataHandle = compositeColorPool().create(
        CompositeColor{base, ColorSpec(), std::clamp(alpha, 0.0f, 1.0f)});
    return spec;
}

ColorSpec ColorSpec::mix(const ColorSpec& first, const ColorSpec& second, float factor) {
    ColorSpec spec;
    spec._kind = Kind::Mixed;
    spec._dataHandle = compositeColorPool().create(
        CompositeColor{first, second, std::clamp(factor, 0.0f, 1.0f)});
    return spec;
}

bool ColorSpec::isSet() const {
    return _kind != Kind::Unset;
}

Color ColorSpec::resolve(Theme activeTheme, const StyleStore* store, const Color& fallback) const {
    if (_kind == Kind::Literal) {
        return _primary;
    }
    if (_kind == Kind::Variable && store != nullptr) {
        return store->resolveColorVar(lookupStyleString(_dataHandle), fallback);
    }
    if (_kind == Kind::LightDarkPair) {
        if (const CompositeColor* comp = compositeColorPool().get(_dataHandle)) {
            return activeTheme == Theme::Light
                ? comp->first.resolve(activeTheme, store, fallback)
                : comp->second.resolve(activeTheme, store, fallback);
        }
    }
    if (_kind == Kind::WithAlpha) {
        if (const CompositeColor* comp = compositeColorPool().get(_dataHandle)) {
            return comp->first.resolve(activeTheme, store, fallback).withAlpha(comp->scalar);
        }
    }
    if (_kind == Kind::Mixed) {
        if (const CompositeColor* comp = compositeColorPool().get(_dataHandle)) {
            const Color a = comp->first.resolve(activeTheme, store, fallback);
            const Color b = comp->second.resolve(activeTheme, store, fallback);
            return holo::colorMix(a, b, comp->scalar);
        }
    }
    return fallback;
}

ColorSpec withAlpha(const ColorSpec& base, float alpha) {
    return ColorSpec::withAlpha(base, alpha);
}

ColorSpec colorMix(const ColorSpec& first, const ColorSpec& second, float factor) {
    return ColorSpec::mix(first, second, factor);
}

BrushSpec::BrushSpec(const Brush& brush)
    : _brushHandle(brushPool().create(brush)), _kind(Kind::LiteralBrush) {
}

BrushSpec::BrushSpec(const Color& color)
    : _colorSpec(color), _kind(Kind::ColorDriven) {
}

BrushSpec::BrushSpec(const char* hex)
    : _colorSpec(hex), _kind(Kind::ColorDriven) {
}

BrushSpec::BrushSpec(std::string_view hex)
    : _colorSpec(hex), _kind(Kind::ColorDriven) {
}

BrushSpec::BrushSpec(const LightDarkColor& pair)
    : _colorSpec(pair), _kind(Kind::ColorDriven) {
}

BrushSpec::BrushSpec(const VariableRef& variableRef)
    : _colorSpec(variableRef), _kind(Kind::ColorDriven) {
}

BrushSpec::BrushSpec(const ColorSpec& colorSpec)
    : _colorSpec(colorSpec), _kind(Kind::ColorDriven) {
}

BrushSpec::BrushSpec(const BrushSpec& other)
    : _colorSpec(other._colorSpec), _brushHandle(other._brushHandle), _kind(other._kind) {
    if (_kind == Kind::LiteralBrush && _brushHandle != 0) {
        brushPool().retain(_brushHandle);
    }
}

BrushSpec::BrushSpec(BrushSpec&& other) noexcept
    : _colorSpec(std::move(other._colorSpec)), _brushHandle(other._brushHandle), _kind(other._kind) {
    other._kind = Kind::Unset;
    other._brushHandle = 0;
}

BrushSpec& BrushSpec::operator=(const BrushSpec& other) {
    if (this != &other) {
        if (other._kind == Kind::LiteralBrush && other._brushHandle != 0) {
            brushPool().retain(other._brushHandle);
        }
        if (_kind == Kind::LiteralBrush && _brushHandle != 0) {
            brushPool().release(_brushHandle);
        }
        _colorSpec = other._colorSpec;
        _brushHandle = other._brushHandle;
        _kind = other._kind;
    }
    return *this;
}

BrushSpec& BrushSpec::operator=(BrushSpec&& other) noexcept {
    if (this != &other) {
        if (_kind == Kind::LiteralBrush && _brushHandle != 0) {
            brushPool().release(_brushHandle);
        }
        _colorSpec = std::move(other._colorSpec);
        _brushHandle = other._brushHandle;
        _kind = other._kind;
        other._kind = Kind::Unset;
        other._brushHandle = 0;
    }
    return *this;
}

BrushSpec::~BrushSpec() {
    if (_kind == Kind::LiteralBrush && _brushHandle != 0) {
        brushPool().release(_brushHandle);
        _brushHandle = 0;
    }
}

bool BrushSpec::isSet() const {
    return _kind != Kind::Unset;
}

Brush BrushSpec::resolve(Theme activeTheme, const StyleStore* store) const {
    if (_kind == Kind::LiteralBrush) {
        if (const Brush* brush = brushPool().get(_brushHandle)) {
            return *brush;
        }
        return Brush::none();
    }
    if (_kind == Kind::ColorDriven) {
        return Brush::solid(_colorSpec.resolve(activeTheme, store, Color(0.0f, 0.0f, 0.0f, 0.0f)));
    }
    return Brush::none();
}
}
