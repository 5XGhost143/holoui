#include "Style/Length.h"

#include "Style/StyleStore.h"

#include <algorithm>
#include <cmath>

namespace holo {
namespace {
constexpr float kPercentFactor = 0.01f;
constexpr float kMinDivisorEpsilon = 0.00001f;
constexpr int kMaxVarRecursionDepth = 16;
}

struct Length::CompoundExpr {
    Length first;
    Length second;
    Length third;
    std::string varName;
};

Length::Length(float pixels)
    : _unit(LengthUnit::Px), _scalar(pixels) {
}

Length::Length(double pixels)
    : _unit(LengthUnit::Px), _scalar(static_cast<float>(pixels)) {
}

Length::Length(int pixels)
    : _unit(LengthUnit::Px), _scalar(static_cast<float>(pixels)) {
}

Length::Length(AutoTag)
    : _unit(LengthUnit::AutoUnit), _scalar(0.0f) {
}

Length Length::unset() {
    return Length();
}

Length Length::px(float value) {
    Length result;
    result._unit = LengthUnit::Px;
    result._scalar = value;
    return result;
}

Length Length::percent(float value) {
    Length result;
    result._unit = LengthUnit::Percent;
    result._scalar = value;
    return result;
}

Length Length::em(float value) {
    Length result;
    result._unit = LengthUnit::Em;
    result._scalar = value;
    return result;
}

Length Length::rem(float value) {
    Length result;
    result._unit = LengthUnit::Rem;
    result._scalar = value;
    return result;
}

Length Length::vw(float value) {
    Length result;
    result._unit = LengthUnit::Vw;
    result._scalar = value;
    return result;
}

Length Length::vh(float value) {
    Length result;
    result._unit = LengthUnit::Vh;
    result._scalar = value;
    return result;
}

Length Length::variable(std::string_view name) {
    Length result;
    result._unit = LengthUnit::Var;
    result._compound = std::make_shared<CompoundExpr>(
        CompoundExpr{Length(), Length(), Length(), std::string(name)});
    return result;
}

Length Length::binary(LengthUnit op, const Length& lhs, const Length& rhs) {
    Length result;
    result._unit = op;
    result._compound = std::make_shared<CompoundExpr>(
        CompoundExpr{lhs, rhs, Length(), std::string()});
    return result;
}

Length Length::clampExpr(const Length& minimum, const Length& preferred, const Length& maximum) {
    Length result;
    result._unit = LengthUnit::ClampOp;
    result._compound = std::make_shared<CompoundExpr>(
        CompoundExpr{minimum, preferred, maximum, std::string()});
    return result;
}

bool Length::isSet() const {
    return _unit != LengthUnit::Unset;
}

bool Length::isAuto() const {
    return _unit == LengthUnit::AutoUnit;
}

LengthUnit Length::unit() const {
    return _unit;
}

float Length::resolve(const LengthEvalContext& context, float fallbackPixels) const {
    switch (_unit) {
    case LengthUnit::Unset:
    case LengthUnit::AutoUnit:
        return fallbackPixels;
    case LengthUnit::Px:
        return _scalar;
    case LengthUnit::Percent:
        return context.parentExtent * (_scalar * kPercentFactor);
    case LengthUnit::Em:
        return context.fontSize * _scalar;
    case LengthUnit::Rem:
        return context.rootFontSize * _scalar;
    case LengthUnit::Vw:
        return context.viewportSize.x * (_scalar * kPercentFactor);
    case LengthUnit::Vh:
        return context.viewportSize.y * (_scalar * kPercentFactor);
    case LengthUnit::Var:
        if (context.store != nullptr && _compound != nullptr &&
            context.varDepth < kMaxVarRecursionDepth) {
            LengthEvalContext nested = context;
            nested.varDepth = context.varDepth + 1;
            return context.store->resolveLengthVar(_compound->varName, nested, fallbackPixels);
        }
        return fallbackPixels;
    case LengthUnit::Add:
        if (_compound != nullptr) {
            return _compound->first.resolve(context) + _compound->second.resolve(context);
        }
        return fallbackPixels;
    case LengthUnit::Sub:
        if (_compound != nullptr) {
            return _compound->first.resolve(context) - _compound->second.resolve(context);
        }
        return fallbackPixels;
    case LengthUnit::Mul:
        if (_compound != nullptr) {
            return _compound->first.resolve(context) * _compound->second.resolve(context);
        }
        return fallbackPixels;
    case LengthUnit::Div:
        if (_compound != nullptr) {
            const float denom = _compound->second.resolve(context);
            return std::fabs(denom) > kMinDivisorEpsilon
                ? _compound->first.resolve(context) / denom
                : 0.0f;
        }
        return fallbackPixels;
    case LengthUnit::MinOp:
        if (_compound != nullptr) {
            return std::min(_compound->first.resolve(context), _compound->second.resolve(context));
        }
        return fallbackPixels;
    case LengthUnit::MaxOp:
        if (_compound != nullptr) {
            return std::max(_compound->first.resolve(context), _compound->second.resolve(context));
        }
        return fallbackPixels;
    case LengthUnit::ClampOp:
        if (_compound != nullptr) {
            const float minVal = _compound->first.resolve(context);
            const float prefVal = _compound->second.resolve(context);
            const float maxVal = _compound->third.resolve(context);
            return std::max(minVal, std::min(prefVal, maxVal));
        }
        return fallbackPixels;
    }
    return fallbackPixels;
}

Length px(float value) {
    return Length::px(value);
}

Length percent(float value) {
    return Length::percent(value);
}

Length em(float value) {
    return Length::em(value);
}

Length rem(float value) {
    return Length::rem(value);
}

Length vw(float value) {
    return Length::vw(value);
}

Length vh(float value) {
    return Length::vh(value);
}

Length calc(const Length& expr) {
    return expr;
}

Length min(const Length& first, const Length& second) {
    return Length::binary(LengthUnit::MinOp, first, second);
}

Length max(const Length& first, const Length& second) {
    return Length::binary(LengthUnit::MaxOp, first, second);
}

Length clamp(const Length& minimum, const Length& preferred, const Length& maximum) {
    return Length::clampExpr(minimum, preferred, maximum);
}

Length operator+(const Length& lhs, const Length& rhs) {
    return Length::binary(LengthUnit::Add, lhs, rhs);
}

Length operator-(const Length& lhs, const Length& rhs) {
    return Length::binary(LengthUnit::Sub, lhs, rhs);
}

Length operator*(const Length& lhs, float factor) {
    return Length::binary(LengthUnit::Mul, lhs, Length::px(factor));
}

Length operator*(float factor, const Length& rhs) {
    return Length::binary(LengthUnit::Mul, Length::px(factor), rhs);
}

Length operator/(const Length& lhs, float divisor) {
    return Length::binary(LengthUnit::Div, lhs, Length::px(divisor));
}
}
