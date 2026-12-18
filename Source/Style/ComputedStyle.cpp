#include "Style/ComputedStyle.h"

#include "Memory/FrameArena.h"

#include <algorithm>
#include <new>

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
        if (context.outUsedContainerSize != nullptr) {
            *context.outUsedContainerSize = true;
        }
        if (context.containerWidth <= 0.0f && context.outUsedParentWidth != nullptr) {
            *context.outUsedParentWidth = true;
        }
        rawMatch = refWidth < condition.threshold;
        break;
    case ConditionKind::WidthAbove:
        if (context.outUsedContainerSize != nullptr) {
            *context.outUsedContainerSize = true;
        }
        if (context.containerWidth <= 0.0f && context.outUsedParentWidth != nullptr) {
            *context.outUsedParentWidth = true;
        }
        rawMatch = refWidth > condition.threshold;
        break;
    case ConditionKind::HeightBelow:
        if (context.outUsedContainerSize != nullptr) {
            *context.outUsedContainerSize = true;
        }
        if (context.containerHeight <= 0.0f && context.outUsedParentHeight != nullptr) {
            *context.outUsedParentHeight = true;
        }
        rawMatch = refHeight < condition.threshold;
        break;
    case ConditionKind::HeightAbove:
        if (context.outUsedContainerSize != nullptr) {
            *context.outUsedContainerSize = true;
        }
        if (context.containerHeight <= 0.0f && context.outUsedParentHeight != nullptr) {
            *context.outUsedParentHeight = true;
        }
        rawMatch = refHeight > condition.threshold;
        break;
    case ConditionKind::ReducedMotion:
        rawMatch = context.reducedMotion;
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

bool shadowsEqual(const Shadow& a, const Shadow& b) {
    return a.offset == b.offset &&
        a.blur == b.blur &&
        a.spread == b.spread &&
        a.color.r == b.color.r &&
        a.color.g == b.color.g &&
        a.color.b == b.color.b &&
        a.color.a == b.color.a &&
        a.inset == b.inset;
}

FrameArena& fallbackRareArena() {
    thread_local FrameArena arena(16384);
    return arena;
}

ComputedStyle::RareData* allocateRareData(FrameArena* arena) {
    FrameArena* targetArena = arena != nullptr ? arena : &fallbackRareArena();
    void* mem = targetArena->allocateBytes(
        sizeof(ComputedStyle::RareData),
        alignof(ComputedStyle::RareData));
    return new (mem) ComputedStyle::RareData();
}

ComputedStyle::RareData* cloneRareData(
    const ComputedStyle::RareData& src,
    FrameArena* arena) {
    FrameArena* targetArena = arena != nullptr ? arena : &fallbackRareArena();
    void* mem = targetArena->allocateBytes(
        sizeof(ComputedStyle::RareData),
        alignof(ComputedStyle::RareData));
    ComputedStyle::RareData* cloned = new (mem) ComputedStyle::RareData(src);
    if (cloned->flexBasis.isSet()) {
        targetArena->registerDestructor(cloned);
    }
    return cloned;
}

void copyInheritedRare(ComputedStyle::RareData& dst, const ComputedStyle::RareData& src) {
    dst.accentColor = src.accentColor;
    dst.caretColor = src.caretColor;
    dst.selectionColor = src.selectionColor;
    dst.decorationStyle = src.decorationStyle;
    dst.decorationColor = src.decorationColor;
    dst.hasDecorationColor = src.hasDecorationColor;
    dst.textIndent = src.textIndent;
    dst.wordSpacing = src.wordSpacing;
    dst.textBoxTrim = src.textBoxTrim;
    dst.textShadow = src.textShadow;
    dst.fontStyle = src.fontStyle;
    dst.tabularNums = src.tabularNums;
    dst.ligatures = src.ligatures;
    dst.kerning = src.kerning;
    dst.textTransform = src.textTransform;
    dst.whiteSpace = src.whiteSpace;
    dst.userSelect = src.userSelect;
    dst.userSelectExplicit = src.userSelectExplicit;
    dst.visibilityMode = src.visibilityMode;
    dst.hasInheritedOverrides = src.hasInheritedOverrides;
}

bool hasComputedRareProperties(const Style::RareData& r) {
    return r.boxSizing.has_value() || r.zoomFactor.has_value() ||
        r.aspectRatio.has_value() || r.objectFit.has_value() ||
        r.backgroundImageTexture.has_value() || r.backgroundImagePath.has_value() ||
        r.backgroundImageTint.isSet() ||
        r.nineSliceTexture.has_value() || r.nineSliceTint.isSet() ||
        r.outlineWidth.isSet() || r.outlineColor.isSet() || r.outlineOffset.isSet() ||
        r.insetRingWidth.isSet() || r.insetRingColor.isSet() ||
        r.borderTopWidth.isSet() || r.borderRightWidth.isSet() ||
        r.borderBottomWidth.isSet() || r.borderLeftWidth.isSet() ||
        r.accentColor.isSet() || r.caretColor.isSet() || r.selectionColor.isSet() ||
        r.divideWidth.isSet() || r.divideColor.isSet() ||
        r.justifySelf.has_value() ||
        r.gridColumns.has_value() || r.gridRows.has_value() || r.gridAutoFlowDense.has_value() ||
        r.order.has_value() || r.flexBasis.isSet() ||
        r.columnStart.has_value() || r.columnEnd.has_value() ||
        r.rowStart.has_value() || r.rowEnd.has_value() ||
        r.columnSpan.has_value() || r.rowSpan.has_value() ||
        r.squircle.has_value() || r.clipShape.has_value() ||
        r.maskFadeTop.has_value() || r.maskFadeBottom.has_value() ||
        r.outerShadow.has_value() || r.secondaryShadow.has_value() ||
        r.insetShadow.has_value() || r.textShadow.has_value() ||
        r.backdropBlur.has_value() || r.blur.has_value() || r.brightness.has_value() ||
        r.grayscale.has_value() || r.saturate.has_value() || r.contrast.has_value() ||
        r.hueRotateDegrees.has_value() || r.sepia.has_value() || r.invert.has_value() ||
        r.blendMode.has_value() ||
        r.textDecorationColor.isSet() || r.textDecorationStyle.has_value() ||
        r.underlineOffset.has_value() || r.decorationThickness.has_value() ||
        r.textIndent.isSet() || r.wordSpacing.isSet() || r.textBoxTrim.has_value() ||
        r.fontStyle.has_value() ||
        r.textTransform.has_value() || r.tabularNums.has_value() ||
        r.ligatures.has_value() || r.kerning.has_value() || r.whiteSpace.has_value() ||
        r.textGradient.isSet() || r.ellipsis.has_value() || r.lineClamp.has_value() ||
        r.textBalance.has_value() ||
        r.rotateXDegrees.has_value() || r.rotateYDegrees.has_value() ||
        r.skewDegrees.has_value() || r.perspective.has_value() || r.transformOrigin.has_value() ||
        r.overflow.has_value() || r.overflowX.has_value() || r.overflowY.has_value() ||
        r.smoothScroll.has_value() || r.scrollSnap.has_value() ||
        r.scrollSnapAlign.has_value() || r.scrollMargin.isSet() || r.scrollPadding.isSet() ||
        r.overscrollContain.has_value() ||
        r.scrollbarWidth.has_value() || r.scrollbarColor.isSet() ||
        r.scrollbarGutterStable.has_value() || r.userSelect.has_value() ||
        r.visibilityMode.has_value() ||
        r.anchorName.has_value() || r.positionAnchor.has_value() ||
        r.positionAreaY.has_value() || r.positionAreaX.has_value() ||
        r.windowDragRegion.has_value();
}
}

const ComputedStyle::RareData* ComputedStyle::defaultRareData() {
    static const RareData defaultRare;
    return &defaultRare;
}

void ComputedStyle::applyAnimatedOuterShadow(const Shadow& shadow, FrameArena* arena) {
    if (shadowsEqual(rare->outerShadow, shadow)) {
        return;
    }
    RareData* dst = cloneRareData(*rare, arena);
    dst->outerShadow = shadow;
    dst->hasOwnBoxRare = true;
    rare = dst;
}

bool ComputedStyle::hasActiveOverrides(const Style& declared, const StyleResolveContext& context) {
    const Style::RareData* r = declared.rareData();
    if (r == nullptr) {
        return false;
    }
    for (const Style::ConditionalRule& rule : r->conditionalRules) {
        if (rule.overrideStyle != nullptr && matchesCondition(rule.condition, context)) {
            return true;
        }
    }
    if (context.checked && r->checkedStyle != nullptr) {
        return true;
    }
    if (context.disabled) {
        return r->disabledStyle != nullptr;
    }
    return (context.hovered && r->hoverStyle != nullptr) ||
        (context.focused && r->focusStyle != nullptr) ||
        (context.focusVisible && r->focusVisibleStyle != nullptr) ||
        (context.active && r->activeStyle != nullptr);
}

void ComputedStyle::flattenActiveStates(
    const Style& declared,
    const StyleResolveContext& context,
    Style& outActive) {
    outActive = declared;
    const Style::RareData* r = declared.rareData();
    if (r == nullptr) {
        return;
    }

    for (const Style::ConditionalRule& rule : r->conditionalRules) {
        if (rule.overrideStyle != nullptr && matchesCondition(rule.condition, context)) {
            outActive.applyOverridesFrom(*rule.overrideStyle);
        }
    }

    if (context.checked && r->checkedStyle != nullptr) {
        outActive.applyOverridesFrom(*r->checkedStyle);
    }
    if (!context.disabled) {
        if (const Style::RareData* activeRare = outActive.rareData()) {
            if (context.hovered && activeRare->hoverStyle != nullptr) {
                const std::shared_ptr<Style> hoverOverride = activeRare->hoverStyle;
                outActive.applyOverridesFrom(*hoverOverride);
                activeRare = outActive.rareData();
            }
            if (activeRare != nullptr && context.focused && activeRare->focusStyle != nullptr) {
                const std::shared_ptr<Style> focusOverride = activeRare->focusStyle;
                outActive.applyOverridesFrom(*focusOverride);
                activeRare = outActive.rareData();
            }
            if (activeRare != nullptr && context.focusVisible && activeRare->focusVisibleStyle != nullptr) {
                const std::shared_ptr<Style> focusVisOverride = activeRare->focusVisibleStyle;
                outActive.applyOverridesFrom(*focusVisOverride);
                activeRare = outActive.rareData();
            }
            if (activeRare != nullptr && context.active && activeRare->activeStyle != nullptr) {
                const std::shared_ptr<Style> activeOverride = activeRare->activeStyle;
                outActive.applyOverridesFrom(*activeOverride);
            }
        }
    } else if (const Style::RareData* activeRare = outActive.rareData()) {
        if (activeRare->disabledStyle != nullptr) {
            const std::shared_ptr<Style> disabledOverride = activeRare->disabledStyle;
            outActive.applyOverridesFrom(*disabledOverride);
        }
    }
}

ShapeStyle ComputedStyle::toShapeStyle() const {
    ShapeStyle shape;
    shape.background = background;
    shape.radii = radii;
    shape.borderWidth = borderWidth;
    shape.borderTop = rare->borderWidths.top;
    shape.borderRight = rare->borderWidths.right;
    shape.borderBottom = rare->borderWidths.bottom;
    shape.borderLeft = rare->borderWidths.left;
    shape.hasPerSideBorder = rare->hasPerSideBorder;
    shape.borderColor = borderColor;
    shape.borderStyle = borderStyle;
    shape.outlineWidth = rare->outlineWidth;
    shape.outlineColor = rare->outlineColor;
    shape.outlineOffset = rare->outlineOffset;
    shape.outerShadow = rare->outerShadow;
    shape.secondaryShadow = rare->secondaryShadow;
    shape.insetShadow = rare->insetShadow;
    shape.opacity = opacity;
    shape.squircle = rare->squircle;
    shape.clipShape = rare->clipShape;
    return shape;
}

TextStyle ComputedStyle::toTextStyle() const {
    TextStyle text;
    text.fontFamily.assign(fontFamily);
    text.fontSize = fontSize;
    text.fontWeight = fontWeight;
    text.italic = rare->fontStyle == FontStyle::Italic;
    text.lineHeightMultiplier = lineHeight;
    text.letterSpacing = letterSpacing;
    text.align = textAlign;
    text.color = textColor.withOpacity(opacity);
    text.textShadow = rare->textShadow;
    text.textShadow.color = text.textShadow.color.withOpacity(opacity);
    text.wrap = textWrap;
    text.ellipsis = rare->ellipsis;
    text.lineClamp = rare->lineClamp;
    text.balance = rare->textBalance;
    text.decoration = textDecoration;
    text.decorationStyle = rare->decorationStyle;
    text.decorationColor = rare->decorationColor.withOpacity(opacity);
    text.hasDecorationColor = rare->hasDecorationColor;
    text.underlineOffset = rare->underlineOffset;
    text.decorationThickness = rare->decorationThickness;
    text.textIndent = rare->textIndent;
    text.wordSpacing = rare->wordSpacing;
    text.textBoxTrim = rare->textBoxTrim;
    text.transform = rare->textTransform;
    text.whiteSpace = rare->whiteSpace;
    text.tabularNums = rare->tabularNums;
    text.ligatures = rare->ligatures;
    text.kerning = rare->kerning;
    text.gradientFill = rare->textGradient;
    return text;
}

ComputedStyle ComputedStyle::resolve(
    const Style& declared,
    const ComputedStyle* parentComputed,
    const StyleResolveContext& context) {
    ComputedStyle out;
    resolveInto(declared, parentComputed, context, out);
    return out;
}

void ComputedStyle::resolveInto(
    const Style& declared,
    const ComputedStyle* parentComputed,
    const StyleResolveContext& context,
    ComputedStyle& out) {
    out = ComputedStyle();
    thread_local Style scratchFlattened;
    const bool useFlattened = hasActiveOverrides(declared, context);
    if (useFlattened) {
        flattenActiveStates(declared, context, scratchFlattened);
    }
    const Style& effective = useFlattened ? scratchFlattened : declared;
    const Theme activeTheme = context.store != nullptr ? context.store->theme() : Theme::Dark;

    const RareData* inheritedRare = defaultRareData();
    if (parentComputed != nullptr) {
        out.fontFamily = parentComputed->fontFamily;
        out.fontSize = parentComputed->fontSize;
        out.fontWeight = parentComputed->fontWeight;
        out.lineHeight = parentComputed->lineHeight;
        out.letterSpacing = parentComputed->letterSpacing;
        out.textColor = parentComputed->textColor;
        out.textAlign = parentComputed->textAlign;
        out.cursor = parentComputed->cursor;
        out.pointerEvents = parentComputed->pointerEvents;
        inheritedRare = parentComputed->rare;
    } else {
        out.textColor = context.store != nullptr
            ? context.store->resolveColorVar("text", Color(1.0f, 1.0f, 1.0f, 1.0f))
            : Color(1.0f, 1.0f, 1.0f, 1.0f);
    }

    const Style::RareData* styleRare = effective.rareData();
    const bool needsOwnRare = styleRare != nullptr && hasComputedRareProperties(*styleRare);

    if (!needsOwnRare) {
        if (!inheritedRare->hasOwnBoxRare) {
            out.rare = inheritedRare;
        } else if (!inheritedRare->hasInheritedOverrides) {
            out.rare = defaultRareData();
        } else {
            RareData* dst = allocateRareData(context.arena);
            copyInheritedRare(*dst, *inheritedRare);
            out.rare = dst;
        }
    }

    if (effective.isEmpty()) {
        return;
    }

    const Vec2 resolvedContainer(
        context.containerWidth > 0.0f ? context.containerWidth : context.parentSize.x,
        context.containerHeight > 0.0f ? context.containerHeight : context.parentSize.y);

    LengthEvalContext fontEval;
    fontEval.parentExtent = parentComputed != nullptr ? parentComputed->fontSize : context.rootFontSize;
    fontEval.fontSize = fontEval.parentExtent;
    fontEval.rootFontSize = context.rootFontSize;
    fontEval.viewportSize = context.viewportSize;
    fontEval.containerSize = resolvedContainer;
    fontEval.store = context.store;
    fontEval.usedContainerSize = context.outUsedContainerSize;

    if (effective._fontSize.isSet() && !effective._fontSize.isAuto()) {
        out.fontSize = std::max(1.0f, effective._fontSize.resolve(fontEval, out.fontSize));
    }
    if (styleRare != nullptr && styleRare->fontFamily.has_value()) {
        out.fontFamily = *styleRare->fontFamily;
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
    horizEval.containerSize = resolvedContainer;
    horizEval.store = context.store;
    horizEval.usedContainerSize = context.outUsedContainerSize;
    horizEval.usedParentExtent = context.outUsedParentWidth;

    LengthEvalContext vertEval = horizEval;
    vertEval.parentExtent = context.parentSize.y;
    vertEval.usedParentExtent = context.outUsedParentHeight;

    if (effective._letterSpacing.isSet()) {
        out.letterSpacing = effective._letterSpacing.resolve(horizEval, 0.0f);
    }
    if (effective._textColor.isSet()) {
        out.textColor = effective._textColor.resolve(activeTheme, context.store, out.textColor);
    }
    if (effective._textAlign.has_value()) {
        out.textAlign = *effective._textAlign;
    }
    if (effective._textDecoration.has_value()) {
        out.textDecoration = *effective._textDecoration;
    }
    if (effective._textWrap.has_value()) {
        out.textWrap = *effective._textWrap;
    }

    if (effective._width.isSet() && !effective._width.isAuto() &&
        !effective._width.isIntrinsicKeyword()) {
        out.width = std::max(0.0f, effective._width.resolve(horizEval));
    }
    if (effective._height.isSet() && !effective._height.isAuto() &&
        !effective._height.isIntrinsicKeyword()) {
        out.height = std::max(0.0f, effective._height.resolve(vertEval));
    }
    if (effective._minWidth.isSet() && !effective._minWidth.isAuto() &&
        !effective._minWidth.isIntrinsicKeyword()) {
        out.minWidth = std::max(0.0f, effective._minWidth.resolve(horizEval));
    }
    if (effective._maxWidth.isSet() && !effective._maxWidth.isAuto() &&
        !effective._maxWidth.isIntrinsicKeyword()) {
        out.maxWidth = std::max(0.0f, effective._maxWidth.resolve(horizEval));
    }
    if (effective._minHeight.isSet() && !effective._minHeight.isAuto() &&
        !effective._minHeight.isIntrinsicKeyword()) {
        out.minHeight = std::max(0.0f, effective._minHeight.resolve(vertEval));
    }
    if (effective._maxHeight.isSet() && !effective._maxHeight.isAuto() &&
        !effective._maxHeight.isIntrinsicKeyword()) {
        out.maxHeight = std::max(0.0f, effective._maxHeight.resolve(vertEval));
    }

    if (effective._paddingTop.isSet()) {
        out.padding.top = std::max(0.0f, effective._paddingTop.resolve(horizEval, 0.0f));
    }
    if (effective._paddingRight.isSet()) {
        out.padding.right = std::max(0.0f, effective._paddingRight.resolve(horizEval, 0.0f));
    }
    if (effective._paddingBottom.isSet()) {
        out.padding.bottom = std::max(0.0f, effective._paddingBottom.resolve(horizEval, 0.0f));
    }
    if (effective._paddingLeft.isSet()) {
        out.padding.left = std::max(0.0f, effective._paddingLeft.resolve(horizEval, 0.0f));
    }

    out.marginTopAuto = effective._marginTop.isAuto();
    out.marginRightAuto = effective._marginRight.isAuto();
    out.marginBottomAuto = effective._marginBottom.isAuto();
    out.marginLeftAuto = effective._marginLeft.isAuto();

    if (!out.marginTopAuto && effective._marginTop.isSet()) {
        out.margin.top = effective._marginTop.resolve(horizEval, 0.0f);
    }
    if (!out.marginRightAuto && effective._marginRight.isSet()) {
        out.margin.right = effective._marginRight.resolve(horizEval, 0.0f);
    }
    if (!out.marginBottomAuto && effective._marginBottom.isSet()) {
        out.margin.bottom = effective._marginBottom.resolve(horizEval, 0.0f);
    }
    if (!out.marginLeftAuto && effective._marginLeft.isSet()) {
        out.margin.left = effective._marginLeft.resolve(horizEval, 0.0f);
    }

    if (effective._borderWidth.isSet()) {
        out.borderWidth = std::max(0.0f, effective._borderWidth.resolve(horizEval, 0.0f));
    }
    if (effective._borderColor.isSet()) {
        out.borderColor = effective._borderColor.resolve(activeTheme, context.store);
    }
    if (effective._borderStyle.has_value()) {
        out.borderStyle = *effective._borderStyle;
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

    out.radii = CornerRadii(
        effective._radiusTopLeft.isSet()
            ? std::max(0.0f, effective._radiusTopLeft.resolve(horizEval, 0.0f)) : 0.0f,
        effective._radiusTopRight.isSet()
            ? std::max(0.0f, effective._radiusTopRight.resolve(horizEval, 0.0f)) : 0.0f,
        effective._radiusBottomRight.isSet()
            ? std::max(0.0f, effective._radiusBottomRight.resolve(horizEval, 0.0f)) : 0.0f,
        effective._radiusBottomLeft.isSet()
            ? std::max(0.0f, effective._radiusBottomLeft.resolve(horizEval, 0.0f)) : 0.0f);

    if (effective._cursor.has_value()) {
        out.cursor = *effective._cursor;
    }
    if (effective._pointerEvents.has_value()) {
        out.pointerEvents = *effective._pointerEvents;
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

    if (styleRare == nullptr) {
        return;
    }

    if (styleRare->translateX.isSet() || styleRare->translateY.isSet()) {
        out.translate = Vec2(
            styleRare->translateX.resolve(horizEval, 0.0f),
            styleRare->translateY.resolve(vertEval, 0.0f));
    }
    if (styleRare->scale.has_value()) {
        out.scale = *styleRare->scale;
    }
    if (styleRare->scaleX.has_value()) {
        out.scale.x = *styleRare->scaleX;
    }
    if (styleRare->scaleY.has_value()) {
        out.scale.y = *styleRare->scaleY;
    }
    if (styleRare->rotateDegrees.has_value()) {
        out.rotateDegrees = *styleRare->rotateDegrees;
    }

    if (!needsOwnRare) {
        return;
    }

    RareData* dst = allocateRareData(context.arena);
    if (inheritedRare->hasInheritedOverrides) {
        copyInheritedRare(*dst, *inheritedRare);
    }

    bool wroteInherited = dst->hasInheritedOverrides;
    bool wroteOwnBox = false;

    if (styleRare->boxSizing.has_value()) {
        dst->boxSizing = *styleRare->boxSizing;
        wroteOwnBox = true;
    }
    if (styleRare->zoomFactor.has_value()) {
        dst->zoomFactor = std::max(0.05f, *styleRare->zoomFactor);
        wroteOwnBox = true;
    }

    if (styleRare->aspectRatio.has_value()) {
        dst->aspectRatio = styleRare->aspectRatio;
        wroteOwnBox = true;
    }
    if (styleRare->objectFit.has_value()) {
        dst->objectFit = *styleRare->objectFit;
        wroteOwnBox = true;
    }
    if (styleRare->backgroundImageTexture.has_value()) {
        dst->backgroundImageTexture = *styleRare->backgroundImageTexture;
        wroteOwnBox = true;
    }
    if (styleRare->backgroundImagePath.has_value()) {
        dst->backgroundImagePath = *styleRare->backgroundImagePath;
        wroteOwnBox = true;
    }
    if (styleRare->backgroundImageFit.has_value()) {
        dst->backgroundImageFit = *styleRare->backgroundImageFit;
        wroteOwnBox = true;
    }
    if (styleRare->backgroundImageTint.isSet()) {
        dst->backgroundImageTint = styleRare->backgroundImageTint.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->nineSliceTexture.has_value()) {
        dst->nineSliceTexture = *styleRare->nineSliceTexture;
        dst->nineSliceInsets = EdgeValues{
            styleRare->nineSliceTop,
            styleRare->nineSliceRight,
            styleRare->nineSliceBottom,
            styleRare->nineSliceLeft};
        if (styleRare->nineSliceTextureSize.has_value()) {
            dst->nineSliceTextureSize = *styleRare->nineSliceTextureSize;
        }
        wroteOwnBox = true;
    }
    if (styleRare->nineSliceTint.isSet()) {
        dst->nineSliceTint = styleRare->nineSliceTint.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->outlineWidth.isSet()) {
        dst->outlineWidth = std::max(0.0f, styleRare->outlineWidth.resolve(horizEval, 0.0f));
        wroteOwnBox = true;
    }
    if (styleRare->outlineColor.isSet()) {
        dst->outlineColor = styleRare->outlineColor.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->outlineOffset.isSet()) {
        dst->outlineOffset = styleRare->outlineOffset.resolve(horizEval, 0.0f);
        wroteOwnBox = true;
    }
    if (styleRare->insetRingWidth.isSet()) {
        dst->insetRingWidth = std::max(0.0f, styleRare->insetRingWidth.resolve(horizEval, 0.0f));
        wroteOwnBox = true;
    }
    if (styleRare->insetRingColor.isSet()) {
        dst->insetRingColor = styleRare->insetRingColor.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->borderTopWidth.isSet() ||
        styleRare->borderRightWidth.isSet() ||
        styleRare->borderBottomWidth.isSet() ||
        styleRare->borderLeftWidth.isSet()) {
        dst->hasPerSideBorder = true;
        dst->borderWidths.top = styleRare->borderTopWidth.isSet()
            ? std::max(0.0f, styleRare->borderTopWidth.resolve(vertEval, 0.0f))
            : out.borderWidth;
        dst->borderWidths.right = styleRare->borderRightWidth.isSet()
            ? std::max(0.0f, styleRare->borderRightWidth.resolve(horizEval, 0.0f))
            : out.borderWidth;
        dst->borderWidths.bottom = styleRare->borderBottomWidth.isSet()
            ? std::max(0.0f, styleRare->borderBottomWidth.resolve(vertEval, 0.0f))
            : out.borderWidth;
        dst->borderWidths.left = styleRare->borderLeftWidth.isSet()
            ? std::max(0.0f, styleRare->borderLeftWidth.resolve(horizEval, 0.0f))
            : out.borderWidth;
        wroteOwnBox = true;
    }
    if (styleRare->accentColor.isSet()) {
        dst->accentColor = styleRare->accentColor.resolve(activeTheme, context.store);
        wroteInherited = true;
    }
    if (styleRare->caretColor.isSet()) {
        dst->caretColor = styleRare->caretColor.resolve(activeTheme, context.store);
        wroteInherited = true;
    }
    if (styleRare->selectionColor.isSet()) {
        dst->selectionColor = styleRare->selectionColor.resolve(activeTheme, context.store);
        wroteInherited = true;
    }
    if (styleRare->divideWidth.isSet()) {
        dst->divideWidth = std::max(0.0f, styleRare->divideWidth.resolve(horizEval, 0.0f));
        wroteOwnBox = true;
    }
    if (styleRare->divideColor.isSet()) {
        dst->divideColor = styleRare->divideColor.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->justifySelf.has_value()) {
        dst->justifySelf = *styleRare->justifySelf;
        wroteOwnBox = true;
    }

    auto appendGridTemplate = [&](const GridTemplate& tmpl) -> int32_t {
        if (context.gridTemplates == nullptr) {
            return -1;
        }
        if (context.gridTemplateCount != nullptr) {
            const size_t idx = *context.gridTemplateCount;
            *context.gridTemplateCount = idx + 1;
            if (idx >= context.gridTemplates->size()) {
                context.gridTemplates->push_back(tmpl);
            } else {
                (*context.gridTemplates)[idx] = tmpl;
            }
            return static_cast<int32_t>(idx);
        }
        const int32_t idx = static_cast<int32_t>(context.gridTemplates->size());
        context.gridTemplates->push_back(tmpl);
        return idx;
    };

    if (styleRare->gridColumns.has_value() && context.gridTemplates != nullptr) {
        dst->gridTemplateIndex = appendGridTemplate(*styleRare->gridColumns);
        wroteOwnBox = true;
    }
    if (styleRare->gridRows.has_value() && context.gridTemplates != nullptr) {
        dst->gridRowTemplateIndex = appendGridTemplate(*styleRare->gridRows);
        wroteOwnBox = true;
    }
    if (styleRare->gridAutoFlowDense.has_value()) {
        dst->gridAutoFlowDense = *styleRare->gridAutoFlowDense;
        wroteOwnBox = true;
    }
    if (styleRare->order.has_value()) {
        dst->order = *styleRare->order;
        wroteOwnBox = true;
    }
    if (styleRare->flexBasis.isSet()) {
        const bool wasUnset = !dst->flexBasis.isSet();
        dst->flexBasis = styleRare->flexBasis;
        if (wasUnset) {
            FrameArena* targetArena = context.arena != nullptr ? context.arena : &fallbackRareArena();
            targetArena->registerDestructor(dst);
        }
        wroteOwnBox = true;
    }
    if (styleRare->columnStart.has_value()) {
        dst->columnStart = *styleRare->columnStart;
        wroteOwnBox = true;
    }
    if (styleRare->columnEnd.has_value()) {
        dst->columnEnd = *styleRare->columnEnd;
        wroteOwnBox = true;
    }
    if (styleRare->rowStart.has_value()) {
        dst->rowStart = *styleRare->rowStart;
        wroteOwnBox = true;
    }
    if (styleRare->rowEnd.has_value()) {
        dst->rowEnd = *styleRare->rowEnd;
        wroteOwnBox = true;
    }
    if (styleRare->columnSpan.has_value()) {
        dst->columnSpan = std::max(1, *styleRare->columnSpan);
        wroteOwnBox = true;
    }
    if (styleRare->rowSpan.has_value()) {
        dst->rowSpan = std::max(1, *styleRare->rowSpan);
        wroteOwnBox = true;
    }

    if (styleRare->squircle.has_value()) {
        dst->squircle = *styleRare->squircle;
        wroteOwnBox = true;
    }
    if (styleRare->clipShape.has_value()) {
        dst->clipShape = *styleRare->clipShape;
        wroteOwnBox = true;
    }
    if (styleRare->maskFadeTop.has_value()) {
        dst->maskFadeTop = *styleRare->maskFadeTop;
        wroteOwnBox = true;
    }
    if (styleRare->maskFadeBottom.has_value()) {
        dst->maskFadeBottom = *styleRare->maskFadeBottom;
        wroteOwnBox = true;
    }
    if (styleRare->outerShadow.has_value()) {
        dst->outerShadow = resolveShadowSpec(*styleRare->outerShadow, activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->secondaryShadow.has_value()) {
        dst->secondaryShadow = resolveShadowSpec(*styleRare->secondaryShadow, activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->insetShadow.has_value()) {
        dst->insetShadow = resolveShadowSpec(*styleRare->insetShadow, activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->textShadow.has_value()) {
        dst->textShadow = resolveShadowSpec(*styleRare->textShadow, activeTheme, context.store);
        wroteInherited = true;
    }

    if (styleRare->backdropBlur.has_value()) {
        dst->backdropBlur = std::max(0.0f, *styleRare->backdropBlur);
        wroteOwnBox = true;
    }
    if (styleRare->blur.has_value()) {
        dst->blur = std::max(0.0f, *styleRare->blur);
        wroteOwnBox = true;
    }
    if (styleRare->brightness.has_value()) {
        dst->brightness = std::max(0.0f, *styleRare->brightness);
        wroteOwnBox = true;
    }
    if (styleRare->grayscale.has_value()) {
        dst->grayscale = std::clamp(*styleRare->grayscale, 0.0f, 1.0f);
        wroteOwnBox = true;
    }
    if (styleRare->saturate.has_value()) {
        dst->saturate = std::max(0.0f, *styleRare->saturate);
        wroteOwnBox = true;
    }
    if (styleRare->contrast.has_value()) {
        dst->contrast = std::max(0.0f, *styleRare->contrast);
        wroteOwnBox = true;
    }
    if (styleRare->hueRotateDegrees.has_value()) {
        dst->hueRotateDegrees = *styleRare->hueRotateDegrees;
        wroteOwnBox = true;
    }
    if (styleRare->sepia.has_value()) {
        dst->sepia = std::clamp(*styleRare->sepia, 0.0f, 1.0f);
        wroteOwnBox = true;
    }
    if (styleRare->invert.has_value()) {
        dst->invert = std::clamp(*styleRare->invert, 0.0f, 1.0f);
        wroteOwnBox = true;
    }
    if (styleRare->blendMode.has_value()) {
        dst->blendMode = *styleRare->blendMode;
        wroteOwnBox = true;
    }

    if (styleRare->textDecorationColor.isSet()) {
        dst->decorationColor = styleRare->textDecorationColor.resolve(activeTheme, context.store);
        dst->hasDecorationColor = true;
        wroteInherited = true;
    }
    if (styleRare->textDecorationStyle.has_value()) {
        dst->decorationStyle = *styleRare->textDecorationStyle;
        wroteInherited = true;
    }
    if (styleRare->underlineOffset.has_value()) {
        dst->underlineOffset = *styleRare->underlineOffset;
        wroteOwnBox = true;
    }
    if (styleRare->decorationThickness.has_value()) {
        dst->decorationThickness = std::max(0.5f, *styleRare->decorationThickness);
        wroteOwnBox = true;
    }
    if (styleRare->textIndent.isSet()) {
        dst->textIndent = styleRare->textIndent.resolve(horizEval, 0.0f);
        wroteInherited = true;
    }
    if (styleRare->wordSpacing.isSet()) {
        dst->wordSpacing = styleRare->wordSpacing.resolve(horizEval, 0.0f);
        wroteInherited = true;
    }
    if (styleRare->textBoxTrim.has_value()) {
        dst->textBoxTrim = *styleRare->textBoxTrim;
        wroteInherited = true;
    }
    if (styleRare->fontStyle.has_value()) {
        dst->fontStyle = *styleRare->fontStyle;
        wroteInherited = true;
    }
    if (styleRare->textTransform.has_value()) {
        dst->textTransform = *styleRare->textTransform;
        wroteInherited = true;
    }
    if (styleRare->tabularNums.has_value()) {
        dst->tabularNums = *styleRare->tabularNums;
        wroteInherited = true;
    }
    if (styleRare->ligatures.has_value()) {
        dst->ligatures = *styleRare->ligatures;
        wroteInherited = true;
    }
    if (styleRare->kerning.has_value()) {
        dst->kerning = *styleRare->kerning;
        wroteInherited = true;
    }
    if (styleRare->whiteSpace.has_value()) {
        dst->whiteSpace = *styleRare->whiteSpace;
        wroteInherited = true;
    }
    if (styleRare->textGradient.isSet()) {
        dst->textGradient = styleRare->textGradient.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    }
    if (styleRare->ellipsis.has_value()) {
        dst->ellipsis = *styleRare->ellipsis;
        wroteOwnBox = true;
    }
    if (styleRare->lineClamp.has_value()) {
        dst->lineClamp = std::max(0, *styleRare->lineClamp);
        wroteOwnBox = true;
    }
    if (styleRare->textBalance.has_value()) {
        dst->textBalance = *styleRare->textBalance;
        wroteOwnBox = true;
    }

    if (styleRare->rotateXDegrees.has_value()) {
        dst->rotateXDegrees = *styleRare->rotateXDegrees;
        wroteOwnBox = true;
    }
    if (styleRare->rotateYDegrees.has_value()) {
        dst->rotateYDegrees = *styleRare->rotateYDegrees;
        wroteOwnBox = true;
    }
    if (styleRare->skewDegrees.has_value()) {
        dst->skewDegrees = *styleRare->skewDegrees;
        wroteOwnBox = true;
    }
    if (styleRare->perspective.has_value()) {
        dst->perspective = *styleRare->perspective;
        wroteOwnBox = true;
    }
    if (styleRare->transformOrigin.has_value()) {
        dst->transformOrigin = *styleRare->transformOrigin;
        wroteOwnBox = true;
    }

    if (styleRare->overflow.has_value()) {
        dst->overflow = *styleRare->overflow;
        wroteOwnBox = true;
    }
    if (styleRare->overflowX.has_value()) {
        dst->overflowX = *styleRare->overflowX;
        wroteOwnBox = true;
    }
    if (styleRare->overflowY.has_value()) {
        dst->overflowY = *styleRare->overflowY;
        wroteOwnBox = true;
    }
    if (styleRare->smoothScroll.has_value()) {
        dst->smoothScroll = *styleRare->smoothScroll;
        wroteOwnBox = true;
    }
    if (styleRare->scrollSnap.has_value()) {
        dst->scrollSnap = *styleRare->scrollSnap;
        wroteOwnBox = true;
    }
    if (styleRare->scrollSnapAlign.has_value()) {
        dst->scrollSnapAlign = *styleRare->scrollSnapAlign;
        wroteOwnBox = true;
    }
    if (styleRare->scrollMargin.isSet()) {
        dst->scrollMargin = std::max(0.0f, styleRare->scrollMargin.resolve(vertEval, 0.0f));
        wroteOwnBox = true;
    }
    if (styleRare->scrollPadding.isSet()) {
        dst->scrollPadding = std::max(0.0f, styleRare->scrollPadding.resolve(vertEval, 0.0f));
        wroteOwnBox = true;
    }
    if (styleRare->overscrollContain.has_value()) {
        dst->overscrollContain = *styleRare->overscrollContain;
        wroteOwnBox = true;
    }
    if (styleRare->scrollbarWidth.has_value()) {
        dst->scrollbarWidth = *styleRare->scrollbarWidth;
        wroteOwnBox = true;
    }
    const bool anyScrollOverflow = dst->overflow == OverflowMode::Scroll ||
        dst->overflowX == OverflowMode::Scroll ||
        dst->overflowY == OverflowMode::Scroll;
    if (styleRare->scrollbarColor.isSet()) {
        dst->scrollbarColor = styleRare->scrollbarColor.resolve(activeTheme, context.store);
        wroteOwnBox = true;
    } else if (anyScrollOverflow) {
        dst->scrollbarColor = activeTheme == Theme::Light
            ? Color(0.32f, 0.36f, 0.44f, 1.0f)
            : Color(0.58f, 0.62f, 0.72f, 1.0f);
        wroteOwnBox = true;
    }
    if (styleRare->scrollbarGutterStable.has_value()) {
        dst->scrollbarGutterStable = *styleRare->scrollbarGutterStable;
        wroteOwnBox = true;
    }
    if (styleRare->userSelect.has_value()) {
        dst->userSelect = *styleRare->userSelect;
        dst->userSelectExplicit = *styleRare->userSelect;
        wroteInherited = true;
    }
    if (styleRare->visibilityMode.has_value()) {
        dst->visibilityMode = *styleRare->visibilityMode;
        wroteInherited = true;
    }

    if (styleRare->anchorName.has_value()) {
        dst->anchorName = *styleRare->anchorName;
        wroteOwnBox = true;
    }
    if (styleRare->positionAnchor.has_value()) {
        dst->positionAnchor = *styleRare->positionAnchor;
        wroteOwnBox = true;
    }
    if (styleRare->positionAreaY.has_value()) {
        dst->positionAreaY = *styleRare->positionAreaY;
        wroteOwnBox = true;
    }
    if (styleRare->positionAreaX.has_value()) {
        dst->positionAreaX = *styleRare->positionAreaX;
        wroteOwnBox = true;
    }
    if (styleRare->windowDragRegion.has_value()) {
        dst->windowDragRegion = *styleRare->windowDragRegion;
        wroteOwnBox = true;
    }

    if (styleRare->zoomFactor.has_value() && dst->zoomFactor != 1.0f) {
        const float z = dst->zoomFactor;
        out.fontSize = std::max(1.0f, out.fontSize * z);
        if (out.width.has_value()) {
            *out.width *= z;
        }
        if (out.height.has_value()) {
            *out.height *= z;
        }
        out.minWidth *= z;
        if (out.maxWidth.has_value()) {
            *out.maxWidth *= z;
        }
        out.minHeight *= z;
        if (out.maxHeight.has_value()) {
            *out.maxHeight *= z;
        }
        out.padding.top *= z;
        out.padding.right *= z;
        out.padding.bottom *= z;
        out.padding.left *= z;
        out.margin.top *= z;
        out.margin.right *= z;
        out.margin.bottom *= z;
        out.margin.left *= z;
        out.borderWidth *= z;
        dst->borderWidths.top *= z;
        dst->borderWidths.right *= z;
        dst->borderWidths.bottom *= z;
        dst->borderWidths.left *= z;
        out.radii.topLeft *= z;
        out.radii.topRight *= z;
        out.radii.bottomRight *= z;
        out.radii.bottomLeft *= z;
        out.rowGap *= z;
        out.columnGap *= z;
    }

    dst->hasInheritedOverrides = wroteInherited;
    dst->hasOwnBoxRare = wroteOwnBox;
    out.rare = dst;
}
}
