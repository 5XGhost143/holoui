#include "Style/ComputedStyle.h"

#include <algorithm>

namespace holo {
namespace {
bool matchesCondition(const StyleCondition& condition, const StyleResolveContext& context) {
    const float refWidth = context.containerWidth > 0.0f
        ? context.containerWidth
        : (context.parentSize.x > 0.0f ? context.parentSize.x : context.viewportSize.x);
    const float refHeight = context.containerHeight > 0.0f
        ? context.containerHeight
        : (context.parentSize.y > 0.0f ? context.parentSize.y : context.viewportSize.y);

    bool rawMatch = false;
    switch (condition.kind) {
    case ConditionKind::HasFocusedChild:
        rawMatch = context.hasFocusedChild;
        break;
    case ConditionKind::HasHoveredChild:
        rawMatch = context.hasHoveredChild;
        break;
    case ConditionKind::HasActiveChild:
        rawMatch = context.hasActiveChild;
        break;
    case ConditionKind::WidthBelow:
        rawMatch = refWidth < condition.threshold;
        break;
    case ConditionKind::WidthAbove:
        rawMatch = refWidth > condition.threshold;
        break;
    case ConditionKind::HeightBelow:
        rawMatch = refHeight < condition.threshold;
        break;
    case ConditionKind::HeightAbove:
        rawMatch = refHeight > condition.threshold;
        break;
    }

    return condition.negated ? !rawMatch : rawMatch;
}

Shadow resolveShadowSpec(
    const Style::ShadowSpec& spec,
    Theme theme,
    const StyleStore* store) {
    return Shadow(
        spec.offsetX,
        spec.offsetY,
        spec.blur,
        spec.color.resolve(theme, store, Color(0.0f, 0.0f, 0.0f, 0.0f)),
        spec.spread,
        spec.inset);
}
}

bool ComputedStyle::hasActiveOverrides(const Style& declared, const StyleResolveContext& context) {
    for (const Style::ConditionalRule& rule : declared._conditionalRules) {
        if (rule.overrideStyle != nullptr && matchesCondition(rule.condition, context)) {
            return true;
        }
    }
    if (context.checked && declared._checkedStyle != nullptr) {
        return true;
    }
    if (context.disabled) {
        return declared._disabledStyle != nullptr;
    }
    return (context.hovered && declared._hoverStyle != nullptr) ||
        (context.focused && declared._focusStyle != nullptr) ||
        (context.focusVisible && declared._focusVisibleStyle != nullptr) ||
        (context.active && declared._activeStyle != nullptr);
}

Style ComputedStyle::flattenActiveStates(const Style& declared, const StyleResolveContext& context) {
    Style activeStyle = declared;

    for (const Style::ConditionalRule& rule : declared._conditionalRules) {
        if (rule.overrideStyle != nullptr && matchesCondition(rule.condition, context)) {
            activeStyle = activeStyle.mergedWith(*rule.overrideStyle);
        }
    }

    if (context.checked && activeStyle._checkedStyle != nullptr) {
        const std::shared_ptr<Style> checkedOverride = activeStyle._checkedStyle;
        activeStyle = activeStyle.mergedWith(*checkedOverride);
    }
    if (!context.disabled) {
        if (context.hovered && activeStyle._hoverStyle != nullptr) {
            const std::shared_ptr<Style> hoverOverride = activeStyle._hoverStyle;
            activeStyle = activeStyle.mergedWith(*hoverOverride);
        }
        if (context.focused && activeStyle._focusStyle != nullptr) {
            const std::shared_ptr<Style> focusOverride = activeStyle._focusStyle;
            activeStyle = activeStyle.mergedWith(*focusOverride);
        }
        if (context.focusVisible && activeStyle._focusVisibleStyle != nullptr) {
            const std::shared_ptr<Style> focusVisOverride = activeStyle._focusVisibleStyle;
            activeStyle = activeStyle.mergedWith(*focusVisOverride);
        }
        if (context.active && activeStyle._activeStyle != nullptr) {
            const std::shared_ptr<Style> activeOverride = activeStyle._activeStyle;
            activeStyle = activeStyle.mergedWith(*activeOverride);
        }
    } else if (activeStyle._disabledStyle != nullptr) {
        const std::shared_ptr<Style> disabledOverride = activeStyle._disabledStyle;
        activeStyle = activeStyle.mergedWith(*disabledOverride);
    }

    return activeStyle;
}

ShapeStyle ComputedStyle::toShapeStyle() const {
    ShapeStyle shape;
    shape.background = background;
    shape.radii = radii;
    shape.borderWidth = borderWidth;
    shape.borderColor = borderColor;
    shape.outerShadow = outerShadow;
    shape.insetShadow = insetShadow;
    shape.opacity = opacity;
    return shape;
}

TextStyle ComputedStyle::toTextStyle() const {
    TextStyle text;
    text.fontFamily = fontFamily;
    text.fontSize = fontSize;
    text.fontWeight = fontWeight;
    text.lineHeightMultiplier = lineHeight;
    text.letterSpacing = letterSpacing;
    text.align = textAlign;
    text.color = textColor.withOpacity(opacity);
    text.textShadow = textShadow;
    text.textShadow.color = text.textShadow.color.withOpacity(opacity);
    text.wrap = textWrap;
    text.ellipsis = ellipsis;
    text.lineClamp = lineClamp;
    text.balance = textBalance;
    return text;
}

ComputedStyle ComputedStyle::resolve(
    const Style& declared,
    const ComputedStyle* parentComputed,
    const StyleResolveContext& context) {
    std::optional<Style> flattened;
    if (hasActiveOverrides(declared, context)) {
        flattened = flattenActiveStates(declared, context);
    }
    const Style& effective = flattened.has_value() ? *flattened : declared;
    const Theme activeTheme = context.store != nullptr ? context.store->theme() : Theme::Dark;

    ComputedStyle out;

    const Color defaultTextColor = context.store != nullptr
        ? context.store->resolveColorVar("text", Color(1.0f, 1.0f, 1.0f, 1.0f))
        : Color(1.0f, 1.0f, 1.0f, 1.0f);

    if (parentComputed != nullptr) {
        out.fontFamily = parentComputed->fontFamily;
        out.fontSize = parentComputed->fontSize;
        out.fontWeight = parentComputed->fontWeight;
        out.lineHeight = parentComputed->lineHeight;
        out.letterSpacing = parentComputed->letterSpacing;
        out.textColor = parentComputed->textColor;
        out.textAlign = parentComputed->textAlign;
        out.textShadow = parentComputed->textShadow;
        out.cursor = parentComputed->cursor;
    } else {
        out.textColor = defaultTextColor;
    }

    LengthEvalContext fontEval;
    fontEval.parentExtent = parentComputed != nullptr ? parentComputed->fontSize : context.rootFontSize;
    fontEval.fontSize = fontEval.parentExtent;
    fontEval.rootFontSize = context.rootFontSize;
    fontEval.viewportSize = context.viewportSize;
    fontEval.store = context.store;

    if (effective._fontSize.isSet() && !effective._fontSize.isAuto()) {
        out.fontSize = std::max(1.0f, effective._fontSize.resolve(fontEval, out.fontSize));
    }
    if (effective._fontFamily.has_value()) {
        out.fontFamily = *effective._fontFamily;
    }
    if (effective._fontWeight.has_value()) {
        out.fontWeight = *effective._fontWeight;
    }
    if (effective._lineHeight.has_value()) {
        out.lineHeight = *effective._lineHeight;
    }

    LengthEvalContext horizEval;
    horizEval.parentExtent = context.parentSize.x;
    horizEval.fontSize = out.fontSize;
    horizEval.rootFontSize = context.rootFontSize;
    horizEval.viewportSize = context.viewportSize;
    horizEval.store = context.store;

    LengthEvalContext vertEval = horizEval;
    vertEval.parentExtent = context.parentSize.y;

    if (effective._letterSpacing.isSet()) {
        out.letterSpacing = effective._letterSpacing.resolve(horizEval, 0.0f);
    }
    if (effective._textColor.isSet()) {
        out.textColor = effective._textColor.resolve(activeTheme, context.store, out.textColor);
    }
    if (effective._textAlign.has_value()) {
        out.textAlign = *effective._textAlign;
    }
    if (effective._ellipsis.has_value()) {
        out.ellipsis = *effective._ellipsis;
    }
    if (effective._lineClamp.has_value()) {
        out.lineClamp = std::max(0, *effective._lineClamp);
    }
    if (effective._textBalance.has_value()) {
        out.textBalance = *effective._textBalance;
    }
    if (effective._textWrap.has_value()) {
        out.textWrap = *effective._textWrap;
    }

    if (effective._width.isSet() && !effective._width.isAuto()) {
        out.width = std::max(0.0f, effective._width.resolve(horizEval));
    }
    if (effective._height.isSet() && !effective._height.isAuto()) {
        out.height = std::max(0.0f, effective._height.resolve(vertEval));
    }
    if (effective._minWidth.isSet() && !effective._minWidth.isAuto()) {
        out.minWidth = std::max(0.0f, effective._minWidth.resolve(horizEval));
    }
    if (effective._maxWidth.isSet() && !effective._maxWidth.isAuto()) {
        out.maxWidth = std::max(0.0f, effective._maxWidth.resolve(horizEval));
    }
    if (effective._minHeight.isSet() && !effective._minHeight.isAuto()) {
        out.minHeight = std::max(0.0f, effective._minHeight.resolve(vertEval));
    }
    if (effective._maxHeight.isSet() && !effective._maxHeight.isAuto()) {
        out.maxHeight = std::max(0.0f, effective._maxHeight.resolve(vertEval));
    }
    out.aspectRatio = effective._aspectRatio;

    out.padding.top = std::max(0.0f, effective._paddingTop.resolve(horizEval, 0.0f));
    out.padding.right = std::max(0.0f, effective._paddingRight.resolve(horizEval, 0.0f));
    out.padding.bottom = std::max(0.0f, effective._paddingBottom.resolve(horizEval, 0.0f));
    out.padding.left = std::max(0.0f, effective._paddingLeft.resolve(horizEval, 0.0f));

    out.marginTopAuto = effective._marginTop.isAuto();
    out.marginRightAuto = effective._marginRight.isAuto();
    out.marginBottomAuto = effective._marginBottom.isAuto();
    out.marginLeftAuto = effective._marginLeft.isAuto();

    out.margin.top = out.marginTopAuto ? 0.0f : effective._marginTop.resolve(horizEval, 0.0f);
    out.margin.right = out.marginRightAuto ? 0.0f : effective._marginRight.resolve(horizEval, 0.0f);
    out.margin.bottom = out.marginBottomAuto ? 0.0f : effective._marginBottom.resolve(horizEval, 0.0f);
    out.margin.left = out.marginLeftAuto ? 0.0f : effective._marginLeft.resolve(horizEval, 0.0f);

    if (effective._borderWidth.isSet()) {
        out.borderWidth = std::max(0.0f, effective._borderWidth.resolve(horizEval, 0.0f));
    }
    if (effective._borderColor.isSet()) {
        out.borderColor = effective._borderColor.resolve(activeTheme, context.store);
    }
    if (effective._outlineWidth.isSet()) {
        out.outlineWidth = std::max(0.0f, effective._outlineWidth.resolve(horizEval, 0.0f));
    }
    if (effective._outlineColor.isSet()) {
        out.outlineColor = effective._outlineColor.resolve(activeTheme, context.store);
    }

    if (effective._background.isSet()) {
        out.background = effective._background.resolve(activeTheme, context.store);
    }
    if (effective._opacity.has_value()) {
        out.opacity = std::clamp(*effective._opacity, 0.0f, 1.0f);
    }

    if (effective._display.has_value()) {
        out.display = *effective._display;
    }
    if (effective._flexDirection.has_value()) {
        out.flexDirection = *effective._flexDirection;
    }
    if (effective._rowGap.isSet()) {
        out.rowGap = std::max(0.0f, effective._rowGap.resolve(vertEval, 0.0f));
    }
    if (effective._columnGap.isSet()) {
        out.columnGap = std::max(0.0f, effective._columnGap.resolve(horizEval, 0.0f));
    }
    if (effective._justifyContent.has_value()) {
        out.justifyContent = *effective._justifyContent;
    }
    if (effective._alignItems.has_value()) {
        out.alignItems = *effective._alignItems;
    }
    out.alignSelf = effective._alignSelf;
    if (effective._flexGrow.has_value()) {
        out.flexGrow = std::max(0.0f, *effective._flexGrow);
    }
    if (effective._flexShrink.has_value()) {
        out.flexShrink = std::max(0.0f, *effective._flexShrink);
    }
    if (effective._flexWrap.has_value()) {
        out.flexWrap = *effective._flexWrap;
    }

    out.gridColumns = effective._gridColumns;
    if (effective._columnStart.has_value()) {
        out.columnStart = *effective._columnStart;
    }
    if (effective._columnEnd.has_value()) {
        out.columnEnd = *effective._columnEnd;
    }
    if (effective._rowStart.has_value()) {
        out.rowStart = *effective._rowStart;
    }
    if (effective._rowEnd.has_value()) {
        out.rowEnd = *effective._rowEnd;
    }

    out.radii = CornerRadii(
        std::max(0.0f, effective._radiusTopLeft.resolve(horizEval, 0.0f)),
        std::max(0.0f, effective._radiusTopRight.resolve(horizEval, 0.0f)),
        std::max(0.0f, effective._radiusBottomRight.resolve(horizEval, 0.0f)),
        std::max(0.0f, effective._radiusBottomLeft.resolve(horizEval, 0.0f)));

    if (effective._outerShadow.has_value()) {
        out.outerShadow = resolveShadowSpec(*effective._outerShadow, activeTheme, context.store);
    }
    if (effective._insetShadow.has_value()) {
        out.insetShadow = resolveShadowSpec(*effective._insetShadow, activeTheme, context.store);
    }
    if (effective._textShadow.has_value()) {
        out.textShadow = resolveShadowSpec(*effective._textShadow, activeTheme, context.store);
    }

    if (effective._backdropBlur.has_value()) {
        out.backdropBlur = std::max(0.0f, *effective._backdropBlur);
    }
    if (effective._blur.has_value()) {
        out.blur = std::max(0.0f, *effective._blur);
    }
    if (effective._brightness.has_value()) {
        out.brightness = std::max(0.0f, *effective._brightness);
    }
    if (effective._grayscale.has_value()) {
        out.grayscale = std::clamp(*effective._grayscale, 0.0f, 1.0f);
    }

    out.translate = Vec2(
        effective._translateX.resolve(horizEval, 0.0f),
        effective._translateY.resolve(vertEval, 0.0f));
    if (effective._scale.has_value()) {
        out.scale = *effective._scale;
    }
    if (effective._rotateDegrees.has_value()) {
        out.rotateDegrees = *effective._rotateDegrees;
    }
    if (effective._transformOrigin.has_value()) {
        out.transformOrigin = *effective._transformOrigin;
    }

    if (effective._cursor.has_value()) {
        out.cursor = *effective._cursor;
    }
    if (effective._overflow.has_value()) {
        out.overflow = *effective._overflow;
    }
    if (effective._smoothScroll.has_value()) {
        out.smoothScroll = *effective._smoothScroll;
    }
    if (effective._zIndex.has_value()) {
        out.zIndex = *effective._zIndex;
    }
    if (effective._positionMode.has_value()) {
        out.positionMode = *effective._positionMode;
    }
    if (effective._top.isSet() && !effective._top.isAuto()) {
        out.top = effective._top.resolve(vertEval);
    }
    if (effective._right.isSet() && !effective._right.isAuto()) {
        out.right = effective._right.resolve(horizEval);
    }
    if (effective._bottom.isSet() && !effective._bottom.isAuto()) {
        out.bottom = effective._bottom.resolve(vertEval);
    }
    if (effective._left.isSet() && !effective._left.isAuto()) {
        out.left = effective._left.resolve(horizEval);
    }
    if (effective._visible.has_value()) {
        out.visible = *effective._visible;
    }

    return out;
}
}
