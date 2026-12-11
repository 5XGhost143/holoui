#pragma once

#include "Geometry/Vec2.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace holo {
class StyleStore;

inline constexpr float kDefaultEvalFontSize = 16.0f;
inline constexpr float kDefaultViewportWidth = 1280.0f;
inline constexpr float kDefaultViewportHeight = 720.0f;

struct AutoTag {
};

inline constexpr AutoTag Auto{};

enum class LengthUnit : uint8_t {
    Unset = 0,
    AutoUnit,
    Px,
    Percent,
    Em,
    Rem,
    Vw,
    Vh,
    Var,
    Add,
    Sub,
    Mul,
    Div,
    MinOp,
    MaxOp,
    ClampOp
};

struct LengthEvalContext {
    float parentExtent = 0.0f;
    float fontSize = kDefaultEvalFontSize;
    float rootFontSize = kDefaultEvalFontSize;
    Vec2 viewportSize = Vec2(kDefaultViewportWidth, kDefaultViewportHeight);
    const StyleStore* store = nullptr;
    int varDepth = 0;
};

class Length {
public:
    Length() = default;
    Length(float pixels);
    Length(double pixels);
    Length(int pixels);
    Length(AutoTag);

    static Length unset();
    static Length px(float value);
    static Length percent(float value);
    static Length em(float value);
    static Length rem(float value);
    static Length vw(float value);
    static Length vh(float value);
    static Length variable(std::string_view name);
    static Length binary(LengthUnit op, const Length& lhs, const Length& rhs);
    static Length clampExpr(const Length& minimum, const Length& preferred, const Length& maximum);

    bool isSet() const;
    bool isAuto() const;
    LengthUnit unit() const;

    float resolve(const LengthEvalContext& context, float fallbackPixels = 0.0f) const;

private:
    struct CompoundExpr;

    LengthUnit _unit = LengthUnit::Unset;
    float _scalar = 0.0f;
    std::shared_ptr<const CompoundExpr> _compound;
};

Length px(float value);
Length percent(float value);
Length em(float value);
Length rem(float value);
Length vw(float value);
Length vh(float value);

Length calc(const Length& expr);
Length min(const Length& first, const Length& second);
Length max(const Length& first, const Length& second);
Length clamp(const Length& minimum, const Length& preferred, const Length& maximum);

Length operator+(const Length& lhs, const Length& rhs);
Length operator-(const Length& lhs, const Length& rhs);
Length operator*(const Length& lhs, float factor);
Length operator*(float factor, const Length& rhs);
Length operator/(const Length& lhs, float divisor);
}
