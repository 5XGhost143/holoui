#pragma once

#include "Geometry/Vec2.h"

#include <cstdint>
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
    Cqw,
    Cqh,
    Cqi,
    Cqb,
    MinContentUnit,
    MaxContentUnit,
    FitContentUnit,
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
    Vec2 containerSize = Vec2(0.0f, 0.0f);
    const StyleStore* store = nullptr;
    int varDepth = 0;
    mutable bool* usedContainerSize = nullptr;
    mutable bool* usedParentExtent = nullptr;
};

class Length {
public:
    Length() = default;
    Length(float pixels);
    Length(double pixels);
    Length(int pixels);
    Length(AutoTag);
    Length(const Length& other);
    Length(Length&& other) noexcept;
    Length& operator=(const Length& other);
    Length& operator=(Length&& other) noexcept;
    ~Length();

    static Length unset();
    static Length px(float value);
    static Length percent(float value);
    static Length em(float value);
    static Length rem(float value);
    static Length vw(float value);
    static Length vh(float value);
    static Length cqw(float value);
    static Length cqh(float value);
    static Length cqi(float value);
    static Length cqb(float value);
    static Length minContent();
    static Length maxContent();
    static Length fitContent();
    static Length variable(std::string_view name);
    static Length binary(LengthUnit op, const Length& lhs, const Length& rhs);
    static Length clampExpr(const Length& minimum, const Length& preferred, const Length& maximum);

    bool isSet() const;
    bool isAuto() const;
    bool isIntrinsicKeyword() const;
    LengthUnit unit() const;

    float resolve(const LengthEvalContext& context, float fallbackPixels = 0.0f) const;

private:
    LengthUnit _unit = LengthUnit::Unset;
    float _scalar = 0.0f;
    uint32_t _exprHandle = 0;
};

Length px(float value);
Length percent(float value);
Length em(float value);
Length rem(float value);
Length vw(float value);
Length vh(float value);
Length cqw(float value);
Length cqh(float value);
Length cqi(float value);
Length cqb(float value);
Length minContent();
Length maxContent();
Length fitContent();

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
