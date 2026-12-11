#include "Style/Style.h"

#include <algorithm>

namespace holo {
namespace {
template <typename T>
void mergeOptional(std::optional<T>& dst, const std::optional<T>& src) {
    if (src.has_value()) {
        dst = src;
    }
}

void mergeLength(Length& dst, const Length& src) {
    if (src.isSet()) {
        dst = src;
    }
}

void mergeSharedStyle(std::shared_ptr<Style>& dst, const std::shared_ptr<Style>& src) {
    if (src == nullptr) {
        return;
    }
    if (dst == nullptr) {
        dst = std::make_shared<Style>(*src);
    } else {
        dst = std::make_shared<Style>(dst->mergedWith(*src));
    }
}
}

Style style() {
    return Style();
}

Keyframes keyframes() {
    return Keyframes();
}

Keyframes Keyframes::at(float progress, const Style& frameStyle) const {
    Keyframes next = *this;
    const float clamped = std::clamp(progress, 0.0f, 1.0f);
    next._stops.push_back(Stop{clamped, frameStyle});
    std::stable_sort(
        next._stops.begin(),
        next._stops.end(),
        [](const Stop& a, const Stop& b) {
            return a.progress < b.progress;
        });
    return next;
}

const std::vector<Keyframes::Stop>& Keyframes::stops() const {
    return _stops;
}

Style Style::width(const Length& value) const {
    Style next = *this;
    next._width = value;
    return next;
}

Style Style::height(const Length& value) const {
    Style next = *this;
    next._height = value;
    return next;
}

Style Style::minWidth(const Length& value) const {
    Style next = *this;
    next._minWidth = value;
    return next;
}

Style Style::maxWidth(const Length& value) const {
    Style next = *this;
    next._maxWidth = value;
    return next;
}

Style Style::minHeight(const Length& value) const {
    Style next = *this;
    next._minHeight = value;
    return next;
}

Style Style::maxHeight(const Length& value) const {
    Style next = *this;
    next._maxHeight = value;
    return next;
}

Style Style::aspectRatio(float ratio) const {
    Style next = *this;
    next._aspectRatio = ratio;
    return next;
}

Style Style::padding(const Length& uniform) const {
    return padding(uniform, uniform, uniform, uniform);
}

Style Style::padding(const Length& vertical, const Length& horizontal) const {
    return padding(vertical, horizontal, vertical, horizontal);
}

Style Style::padding(
    const Length& topVal,
    const Length& rightVal,
    const Length& bottomVal,
    const Length& leftVal) const {
    Style next = *this;
    next._paddingTop = topVal;
    next._paddingRight = rightVal;
    next._paddingBottom = bottomVal;
    next._paddingLeft = leftVal;
    return next;
}

Style Style::paddingInline(const Length& horizontal) const {
    Style next = *this;
    next._paddingLeft = horizontal;
    next._paddingRight = horizontal;
    return next;
}

Style Style::paddingBlock(const Length& vertical) const {
    Style next = *this;
    next._paddingTop = vertical;
    next._paddingBottom = vertical;
    return next;
}

Style Style::margin(const Length& uniform) const {
    return margin(uniform, uniform, uniform, uniform);
}

Style Style::margin(const Length& vertical, const Length& horizontal) const {
    return margin(vertical, horizontal, vertical, horizontal);
}

Style Style::margin(
    const Length& topVal,
    const Length& rightVal,
    const Length& bottomVal,
    const Length& leftVal) const {
    Style next = *this;
    next._marginTop = topVal;
    next._marginRight = rightVal;
    next._marginBottom = bottomVal;
    next._marginLeft = leftVal;
    return next;
}

Style Style::marginInline(const Length& horizontal) const {
    Style next = *this;
    next._marginLeft = horizontal;
    next._marginRight = horizontal;
    return next;
}

Style Style::marginBlock(const Length& vertical) const {
    Style next = *this;
    next._marginTop = vertical;
    next._marginBottom = vertical;
    return next;
}

Style Style::border(const Length& widthValue, const ColorSpec& borderColorValue) const {
    Style next = *this;
    next._borderWidth = widthValue;
    next._borderColor = borderColorValue;
    return next;
}

Style Style::borderWidth(const Length& widthValue) const {
    Style next = *this;
    next._borderWidth = widthValue;
    return next;
}

Style Style::borderColor(const ColorSpec& colorValue) const {
    Style next = *this;
    next._borderColor = colorValue;
    return next;
}

Style Style::outline(const Length& widthValue, const ColorSpec& outlineColorValue) const {
    Style next = *this;
    next._outlineWidth = widthValue;
    next._outlineColor = outlineColorValue;
    return next;
}

Style Style::background(const BrushSpec& brushValue) const {
    Style next = *this;
    next._background = brushValue;
    return next;
}

Style Style::color(const ColorSpec& textColorValue) const {
    Style next = *this;
    next._textColor = textColorValue;
    return next;
}

Style Style::opacity(float value) const {
    Style next = *this;
    next._opacity = value;
    return next;
}

Style Style::flex(FlexDirection direction) const {
    Style next = *this;
    next._display = DisplayMode::Flex;
    next._flexDirection = direction;
    return next;
}

Style Style::gap(const Length& value) const {
    Style next = *this;
    next._rowGap = value;
    next._columnGap = value;
    return next;
}

Style Style::rowGap(const Length& value) const {
    Style next = *this;
    next._rowGap = value;
    return next;
}

Style Style::columnGap(const Length& value) const {
    Style next = *this;
    next._columnGap = value;
    return next;
}

Style Style::justify(JustifyContent value) const {
    Style next = *this;
    next._justifyContent = value;
    return next;
}

Style Style::justify(AlignMode value) const {
    JustifyContent mapped = JustifyContent::Start;
    if (value == AlignMode::Center) {
        mapped = JustifyContent::Center;
    } else if (value == AlignMode::End) {
        mapped = JustifyContent::End;
    }
    return justify(mapped);
}

Style Style::align(AlignMode value) const {
    Style next = *this;
    next._alignItems = value;
    return next;
}

Style Style::align(JustifyContent value) const {
    AlignMode mapped = AlignMode::Start;
    if (value == JustifyContent::Center) {
        mapped = AlignMode::Center;
    } else if (value == JustifyContent::End) {
        mapped = AlignMode::End;
    }
    return align(mapped);
}

Style Style::alignSelf(AlignMode value) const {
    Style next = *this;
    next._alignSelf = value;
    return next;
}

Style Style::alignSelf(JustifyContent value) const {
    AlignMode mapped = AlignMode::Start;
    if (value == JustifyContent::Center) {
        mapped = AlignMode::Center;
    } else if (value == JustifyContent::End) {
        mapped = AlignMode::End;
    }
    return alignSelf(mapped);
}

Style Style::grow(float value) const {
    Style next = *this;
    next._flexGrow = value;
    return next;
}

Style Style::shrink(float value) const {
    Style next = *this;
    next._flexShrink = value;
    return next;
}

Style Style::wrap(bool enabled) const {
    Style next = *this;
    next._flexWrap = enabled;
    return next;
}

Style Style::grid(const GridTemplate& columns) const {
    Style next = *this;
    next._display = DisplayMode::Grid;
    next._gridColumns = columns;
    return next;
}

Style Style::grid(SubgridTag) const {
    Style next = *this;
    next._display = DisplayMode::Grid;
    GridTemplate sub;
    sub.subgrid = true;
    next._gridColumns = sub;
    return next;
}

Style Style::gridGap(const Length& value) const {
    return gap(value);
}

Style Style::column(int startLine, int endLine) const {
    Style next = *this;
    next._columnStart = startLine;
    next._columnEnd = endLine;
    return next;
}

Style Style::row(int startLine, int endLine) const {
    Style next = *this;
    next._rowStart = startLine;
    next._rowEnd = endLine;
    return next;
}

Style Style::radius(const Length& uniform) const {
    return radius(uniform, uniform, uniform, uniform);
}

Style Style::radius(
    const Length& topLeft,
    const Length& topRight,
    const Length& bottomRight,
    const Length& bottomLeft) const {
    Style next = *this;
    next._radiusTopLeft = topLeft;
    next._radiusTopRight = topRight;
    next._radiusBottomRight = bottomRight;
    next._radiusBottomLeft = bottomLeft;
    return next;
}

Style Style::shadow(
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor,
    float spreadRadius) const {
    Style next = *this;
    next._outerShadow = ShadowSpec{offsetX, offsetY, blurRadius, spreadRadius, shadowColor, false};
    return next;
}

Style Style::shadow(
    InsetTag,
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor,
    float spreadRadius) const {
    Style next = *this;
    next._insetShadow = ShadowSpec{offsetX, offsetY, blurRadius, spreadRadius, shadowColor, true};
    return next;
}

Style Style::textShadow(
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor) const {
    Style next = *this;
    next._textShadow = ShadowSpec{offsetX, offsetY, blurRadius, 0.0f, shadowColor, false};
    return next;
}

Style Style::backdropBlur(float radiusPixels) const {
    Style next = *this;
    next._backdropBlur = radiusPixels;
    return next;
}

Style Style::blur(float radiusPixels) const {
    Style next = *this;
    next._blur = radiusPixels;
    return next;
}

Style Style::brightness(float factor) const {
    Style next = *this;
    next._brightness = factor;
    return next;
}

Style Style::grayscale(float amount) const {
    Style next = *this;
    next._grayscale = amount;
    return next;
}

Style Style::font(std::string_view familyName) const {
    Style next = *this;
    next._fontFamily = std::string(familyName);
    return next;
}

Style Style::fontSize(const Length& sizeValue) const {
    Style next = *this;
    next._fontSize = sizeValue;
    return next;
}

Style Style::fontWeight(int weightValue) const {
    Style next = *this;
    next._fontWeight = weightValue;
    return next;
}

Style Style::lineHeight(float multiplier) const {
    Style next = *this;
    next._lineHeight = multiplier;
    return next;
}

Style Style::letterSpacing(const Length& spacingValue) const {
    Style next = *this;
    next._letterSpacing = spacingValue;
    return next;
}

Style Style::textAlign(TextAlign alignment) const {
    Style next = *this;
    next._textAlign = alignment;
    return next;
}

Style Style::textAlign(AlignMode alignment) const {
    TextAlign mapped = TextAlign::Left;
    if (alignment == AlignMode::Center) {
        mapped = TextAlign::Center;
    } else if (alignment == AlignMode::End) {
        mapped = TextAlign::Right;
    }
    return textAlign(mapped);
}

Style Style::ellipsis(bool enabled) const {
    Style next = *this;
    next._ellipsis = enabled;
    return next;
}

Style Style::lineClamp(int maxLines) const {
    Style next = *this;
    next._lineClamp = maxLines;
    return next;
}

Style Style::textBalance(bool enabled) const {
    Style next = *this;
    next._textBalance = enabled;
    return next;
}

Style Style::textWrap(bool enabled) const {
    Style next = *this;
    next._textWrap = enabled;
    return next;
}

Style Style::hover(const Style& stateStyle) const {
    Style next = *this;
    next._hoverStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::active(const Style& stateStyle) const {
    Style next = *this;
    next._activeStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::focus(const Style& stateStyle) const {
    Style next = *this;
    next._focusStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::focusVisible(const Style& stateStyle) const {
    Style next = *this;
    next._focusVisibleStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::disabled(const Style& stateStyle) const {
    Style next = *this;
    next._disabledStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::checked(const Style& stateStyle) const {
    Style next = *this;
    next._checkedStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::when(const StyleCondition& condition, const Style& matchingStyle) const {
    Style next = *this;
    next._conditionalRules.push_back(
        ConditionalRule{condition, std::make_shared<Style>(matchingStyle)});
    return next;
}

Style Style::child(WidgetType targetWidget, const Style& nestedStyle) const {
    Style next = *this;
    next._childRules.push_back(ChildRule{targetWidget, std::make_shared<Style>(nestedStyle)});
    return next;
}

Style Style::translate(const Length& dx, const Length& dy) const {
    Style next = *this;
    next._translateX = dx;
    next._translateY = dy;
    return next;
}

Style Style::scale(float uniformFactor) const {
    return scale(uniformFactor, uniformFactor);
}

Style Style::scale(float scaleX, float scaleY) const {
    Style next = *this;
    next._scale = Vec2(scaleX, scaleY);
    return next;
}

Style Style::rotate(float angleDegrees) const {
    Style next = *this;
    next._rotateDegrees = angleDegrees;
    return next;
}

Style Style::origin(AlignMode transformOrigin) const {
    Style next = *this;
    next._transformOrigin = transformOrigin;
    return next;
}

Style Style::transition(float durationSeconds, const EasingCurve& curve) const {
    return transition(TransitionProperty::All, durationSeconds, curve);
}

Style Style::transition(
    TransitionProperty property,
    float durationSeconds,
    const EasingCurve& curve) const {
    Style next = *this;
    next._transitions.push_back(TransitionSpec{property, durationSeconds, curve});
    return next;
}

Style Style::animation(
    const Keyframes& keyframesValue,
    float durationSeconds,
    int iterationCount,
    const EasingCurve& curve) const {
    Style next = *this;
    next._animation = AnimationSpec{
        std::make_shared<Keyframes>(keyframesValue),
        durationSeconds,
        iterationCount,
        curve
    };
    return next;
}

Style Style::cursor(CursorKind cursorValue) const {
    Style next = *this;
    next._cursor = cursorValue;
    return next;
}

Style Style::overflow(OverflowMode overflowValue) const {
    Style next = *this;
    next._overflow = overflowValue;
    return next;
}

Style Style::smoothScroll(bool enabled) const {
    Style next = *this;
    next._smoothScroll = enabled;
    return next;
}

Style Style::zIndex(int layerIndex) const {
    Style next = *this;
    next._zIndex = layerIndex;
    return next;
}

Style Style::position(PositionMode mode) const {
    Style next = *this;
    next._positionMode = mode;
    return next;
}

Style Style::top(const Length& value) const {
    Style next = *this;
    next._top = value;
    return next;
}

Style Style::right(const Length& value) const {
    Style next = *this;
    next._right = value;
    return next;
}

Style Style::bottom(const Length& value) const {
    Style next = *this;
    next._bottom = value;
    return next;
}

Style Style::left(const Length& value) const {
    Style next = *this;
    next._left = value;
    return next;
}

Style Style::visible(bool isVisibleValue) const {
    Style next = *this;
    next._visible = isVisibleValue;
    return next;
}

Style Style::mergedWith(const Style& overrideStyle) const {
    Style out = *this;

    mergeLength(out._width, overrideStyle._width);
    mergeLength(out._height, overrideStyle._height);
    mergeLength(out._minWidth, overrideStyle._minWidth);
    mergeLength(out._maxWidth, overrideStyle._maxWidth);
    mergeLength(out._minHeight, overrideStyle._minHeight);
    mergeLength(out._maxHeight, overrideStyle._maxHeight);
    mergeOptional(out._aspectRatio, overrideStyle._aspectRatio);

    mergeLength(out._paddingTop, overrideStyle._paddingTop);
    mergeLength(out._paddingRight, overrideStyle._paddingRight);
    mergeLength(out._paddingBottom, overrideStyle._paddingBottom);
    mergeLength(out._paddingLeft, overrideStyle._paddingLeft);

    mergeLength(out._marginTop, overrideStyle._marginTop);
    mergeLength(out._marginRight, overrideStyle._marginRight);
    mergeLength(out._marginBottom, overrideStyle._marginBottom);
    mergeLength(out._marginLeft, overrideStyle._marginLeft);

    mergeLength(out._borderWidth, overrideStyle._borderWidth);
    if (overrideStyle._borderColor.isSet()) {
        out._borderColor = overrideStyle._borderColor;
    }
    mergeLength(out._outlineWidth, overrideStyle._outlineWidth);
    if (overrideStyle._outlineColor.isSet()) {
        out._outlineColor = overrideStyle._outlineColor;
    }

    if (overrideStyle._background.isSet()) {
        out._background = overrideStyle._background;
    }
    if (overrideStyle._textColor.isSet()) {
        out._textColor = overrideStyle._textColor;
    }
    mergeOptional(out._opacity, overrideStyle._opacity);

    mergeOptional(out._display, overrideStyle._display);
    mergeOptional(out._flexDirection, overrideStyle._flexDirection);
    mergeLength(out._rowGap, overrideStyle._rowGap);
    mergeLength(out._columnGap, overrideStyle._columnGap);
    mergeOptional(out._justifyContent, overrideStyle._justifyContent);
    mergeOptional(out._alignItems, overrideStyle._alignItems);
    mergeOptional(out._alignSelf, overrideStyle._alignSelf);
    mergeOptional(out._flexGrow, overrideStyle._flexGrow);
    mergeOptional(out._flexShrink, overrideStyle._flexShrink);
    mergeOptional(out._flexWrap, overrideStyle._flexWrap);

    mergeOptional(out._gridColumns, overrideStyle._gridColumns);
    mergeOptional(out._columnStart, overrideStyle._columnStart);
    mergeOptional(out._columnEnd, overrideStyle._columnEnd);
    mergeOptional(out._rowStart, overrideStyle._rowStart);
    mergeOptional(out._rowEnd, overrideStyle._rowEnd);

    mergeLength(out._radiusTopLeft, overrideStyle._radiusTopLeft);
    mergeLength(out._radiusTopRight, overrideStyle._radiusTopRight);
    mergeLength(out._radiusBottomRight, overrideStyle._radiusBottomRight);
    mergeLength(out._radiusBottomLeft, overrideStyle._radiusBottomLeft);
    mergeOptional(out._outerShadow, overrideStyle._outerShadow);
    mergeOptional(out._insetShadow, overrideStyle._insetShadow);
    mergeOptional(out._textShadow, overrideStyle._textShadow);

    mergeOptional(out._backdropBlur, overrideStyle._backdropBlur);
    mergeOptional(out._blur, overrideStyle._blur);
    mergeOptional(out._brightness, overrideStyle._brightness);
    mergeOptional(out._grayscale, overrideStyle._grayscale);

    mergeOptional(out._fontFamily, overrideStyle._fontFamily);
    mergeLength(out._fontSize, overrideStyle._fontSize);
    mergeOptional(out._fontWeight, overrideStyle._fontWeight);
    mergeOptional(out._lineHeight, overrideStyle._lineHeight);
    mergeLength(out._letterSpacing, overrideStyle._letterSpacing);
    mergeOptional(out._textAlign, overrideStyle._textAlign);
    mergeOptional(out._ellipsis, overrideStyle._ellipsis);
    mergeOptional(out._lineClamp, overrideStyle._lineClamp);
    mergeOptional(out._textBalance, overrideStyle._textBalance);
    mergeOptional(out._textWrap, overrideStyle._textWrap);

    mergeSharedStyle(out._hoverStyle, overrideStyle._hoverStyle);
    mergeSharedStyle(out._activeStyle, overrideStyle._activeStyle);
    mergeSharedStyle(out._focusStyle, overrideStyle._focusStyle);
    mergeSharedStyle(out._focusVisibleStyle, overrideStyle._focusVisibleStyle);
    mergeSharedStyle(out._disabledStyle, overrideStyle._disabledStyle);
    mergeSharedStyle(out._checkedStyle, overrideStyle._checkedStyle);

    out._conditionalRules.insert(
        out._conditionalRules.end(),
        overrideStyle._conditionalRules.begin(),
        overrideStyle._conditionalRules.end());
    out._childRules.insert(
        out._childRules.end(),
        overrideStyle._childRules.begin(),
        overrideStyle._childRules.end());

    mergeLength(out._translateX, overrideStyle._translateX);
    mergeLength(out._translateY, overrideStyle._translateY);
    mergeOptional(out._scale, overrideStyle._scale);
    mergeOptional(out._rotateDegrees, overrideStyle._rotateDegrees);
    mergeOptional(out._transformOrigin, overrideStyle._transformOrigin);

    if (!overrideStyle._transitions.empty()) {
        out._transitions.insert(
            out._transitions.end(),
            overrideStyle._transitions.begin(),
            overrideStyle._transitions.end());
    }
    mergeOptional(out._animation, overrideStyle._animation);

    mergeOptional(out._cursor, overrideStyle._cursor);
    mergeOptional(out._overflow, overrideStyle._overflow);
    mergeOptional(out._smoothScroll, overrideStyle._smoothScroll);
    mergeOptional(out._zIndex, overrideStyle._zIndex);
    mergeOptional(out._positionMode, overrideStyle._positionMode);
    mergeLength(out._top, overrideStyle._top);
    mergeLength(out._right, overrideStyle._right);
    mergeLength(out._bottom, overrideStyle._bottom);
    mergeLength(out._left, overrideStyle._left);
    mergeOptional(out._visible, overrideStyle._visible);

    return out;
}

Style Style::childStyleFor(WidgetType targetWidget) const {
    Style accumulated;
    for (const ChildRule& rule : _childRules) {
        if (rule.childStyle != nullptr &&
            (rule.widgetType == WidgetType::Any || rule.widgetType == targetWidget)) {
            accumulated = accumulated.mergedWith(*rule.childStyle);
        }
    }
    return accumulated;
}

bool Style::hasChildRules() const {
    return !_childRules.empty();
}

const std::vector<Style::TransitionSpec>& Style::transitions() const {
    return _transitions;
}
}
