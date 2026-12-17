#include "Style/Length.h"

#include "Memory/HandlePool.h"
#include "Style/StyleStore.h"

#include <algorithm>
#include <cmath>

namespace holo {
namespace {
constexpr float kPercentFactor = 0.01f;
constexpr float kMinDivisorEpsilon = 0.00001f;
constexpr int kMaxVarRecursionDepth = 16;

struct CompoundExpr {
    Length first;
    Length second;
    Length third;
    std::string varName;
};

HandlePool<CompoundExpr>& lengthExprPool() {
    static HandlePool<CompoundExpr> pool;
    return pool;
}
}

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

Length::Length(const Length& other)
    : _unit(other._unit), _scalar(other._scalar), _exprHandle(other._exprHandle) {
    if (_exprHandle != 0) {
        lengthExprPool().retain(_exprHandle);
    }
}

Length::Length(Length&& other) noexcept
    : _unit(other._unit), _scalar(other._scalar), _exprHandle(other._exprHandle) {
    other._unit = LengthUnit::Unset;
    other._scalar = 0.0f;
    other._exprHandle = 0;
}

Length& Length::operator=(const Length& other) {
    if (this != &other) {
        if (other._exprHandle != 0) {
            lengthExprPool().retain(other._exprHandle);
        }
        if (_exprHandle != 0) {
            lengthExprPool().release(_exprHandle);
        }
        _unit = other._unit;
        _scalar = other._scalar;
        _exprHandle = other._exprHandle;
    }
    return *this;
}

Length& Length::operator=(Length&& other) noexcept {
    if (this != &other) {
        if (_exprHandle != 0) {
            lengthExprPool().release(_exprHandle);
        }
        _unit = other._unit;
        _scalar = other._scalar;
        _exprHandle = other._exprHandle;
        other._unit = LengthUnit::Unset;
        other._scalar = 0.0f;
        other._exprHandle = 0;
    }
    return *this;
}

Length::~Length() {
    if (_exprHandle != 0) {
        lengthExprPool().release(_exprHandle);
        _exprHandle = 0;
    }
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

Length Length::cqw(float value) {
    Length result;
    result._unit = LengthUnit::Cqw;
    result._scalar = value;
    return result;
}

Length Length::cqh(float value) {
    Length result;
    result._unit = LengthUnit::Cqh;
    result._scalar = value;
    return result;
}

Length Length::cqi(float value) {
    Length result;
    result._unit = LengthUnit::Cqi;
    result._scalar = value;
    return result;
}

Length Length::cqb(float value) {
    Length result;
    result._unit = LengthUnit::Cqb;
    result._scalar = value;
    return result;
}

Length Length::minContent() {
    Length result;
    result._unit = LengthUnit::MinContentUnit;
    return result;
}

Length Length::maxContent() {
    Length result;
    result._unit = LengthUnit::MaxContentUnit;
    return result;
}

Length Length::fitContent() {
    Length result;
    result._unit = LengthUnit::FitContentUnit;
    return result;
}

Length Length::variable(std::string_view name) {
    Length result;
    result._unit = LengthUnit::Var;
    result._exprHandle = lengthExprPool().create(
        CompoundExpr{Length(), Length(), Length(), std::string(name)});
    return result;
}

Length Length::binary(LengthUnit op, const Length& lhs, const Length& rhs) {
    Length result;
    result._unit = op;
    result._exprHandle = lengthExprPool().create(
        CompoundExpr{lhs, rhs, Length(), std::string()});
    return result;
}

Length Length::clampExpr(const Length& minimum, const Length& preferred, const Length& maximum) {
    Length result;
    result._unit = LengthUnit::ClampOp;
    result._exprHandle = lengthExprPool().create(
        CompoundExpr{minimum, preferred, maximum, std::string()});
    return result;
}

bool Length::isSet() const {
    return _unit != LengthUnit::Unset;
}

bool Length::isAuto() const {
    return _unit == LengthUnit::AutoUnit;
}

bool Length::isIntrinsicKeyword() const {
    return _unit == LengthUnit::MinContentUnit ||
        _unit == LengthUnit::MaxContentUnit ||
        _unit == LengthUnit::FitContentUnit;
}

LengthUnit Length::unit() const {
    return _unit;
}

float Length::resolve(const LengthEvalContext& context, float fallbackPixels) const {
    switch (_unit) {
    case LengthUnit::Unset:
    case LengthUnit::AutoUnit:
    case LengthUnit::MinContentUnit:
    case LengthUnit::MaxContentUnit:
    case LengthUnit::FitContentUnit:
        return fallbackPixels;
    case LengthUnit::Px:
        return _scalar;
    case LengthUnit::Percent:
        if (context.usedParentExtent != nullptr) {
            *context.usedParentExtent = true;
        }
        return context.parentExtent * (_scalar * kPercentFactor);
    case LengthUnit::Em:
        return context.fontSize * _scalar;
    case LengthUnit::Rem:
        return context.rootFontSize * _scalar;
    case LengthUnit::Vw:
        return context.viewportSize.x * (_scalar * kPercentFactor);
    case LengthUnit::Vh:
        return context.viewportSize.y * (_scalar * kPercentFactor);
    case LengthUnit::Cqw:
    case LengthUnit::Cqi: {
        if (context.usedContainerSize != nullptr) {
            *context.usedContainerSize = true;
        }
        const float cw = context.containerSize.x > 0.0f
            ? context.containerSize.x
            : (context.parentExtent > 0.0f ? context.parentExtent : context.viewportSize.x);
        return cw * (_scalar * kPercentFactor);
    }
    case LengthUnit::Cqh:
    case LengthUnit::Cqb: {
        if (context.usedContainerSize != nullptr) {
            *context.usedContainerSize = true;
        }
        const float ch = context.containerSize.y > 0.0f
            ? context.containerSize.y
            : context.viewportSize.y;
        return ch * (_scalar * kPercentFactor);
    }
    case LengthUnit::Var:
        if (context.store != nullptr && context.varDepth < kMaxVarRecursionDepth) {
            if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
                LengthEvalContext nested = context;
                nested.varDepth = context.varDepth + 1;
                return context.store->resolveLengthVar(expr->varName, nested, fallbackPixels);
            }
        }
        return fallbackPixels;
    case LengthUnit::Add:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            return expr->first.resolve(context) + expr->second.resolve(context);
        }
        return fallbackPixels;
    case LengthUnit::Sub:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            return expr->first.resolve(context) - expr->second.resolve(context);
        }
        return fallbackPixels;
    case LengthUnit::Mul:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            return expr->first.resolve(context) * expr->second.resolve(context);
        }
        return fallbackPixels;
    case LengthUnit::Div:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            const float denom = expr->second.resolve(context);
            return std::fabs(denom) > kMinDivisorEpsilon
                ? expr->first.resolve(context) / denom
                : 0.0f;
        }
        return fallbackPixels;
    case LengthUnit::MinOp:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            return std::min(expr->first.resolve(context), expr->second.resolve(context));
        }
        return fallbackPixels;
    case LengthUnit::MaxOp:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            return std::max(expr->first.resolve(context), expr->second.resolve(context));
        }
        return fallbackPixels;
    case LengthUnit::ClampOp:
        if (const CompoundExpr* expr = lengthExprPool().get(_exprHandle)) {
            const float minVal = expr->first.resolve(context);
            const float prefVal = expr->second.resolve(context);
            const float maxVal = expr->third.resolve(context);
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

Length cqw(float value) {
    return Length::cqw(value);
}

Length cqh(float value) {
    return Length::cqh(value);
}

Length cqi(float value) {
    return Length::cqi(value);
}

Length cqb(float value) {
    return Length::cqb(value);
}

Length minContent() {
    return Length::minContent();
}

Length maxContent() {
    return Length::maxContent();
}

Length fitContent() {
    return Length::fitContent();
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
