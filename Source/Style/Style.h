#pragma once

#include "Drawing/Shadow.h"
#include "Geometry/Vec2.h"
#include "Motion/Easing.h"
#include "Style/LayoutTypes.h"
#include "Style/Length.h"
#include "Style/StyleToken.h"
#include "Text/TextStyle.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
class Keyframes;

class Style {
public:
    struct ShadowSpec {
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        float blur = 0.0f;
        float spread = 0.0f;
        ColorSpec color;
        bool inset = false;
    };

    struct TransitionSpec {
        TransitionProperty property = TransitionProperty::All;
        float durationSeconds = 0.0f;
        EasingCurve curve = EasingCurve(EasingKind::Ease);
    };

    struct ConditionalRule {
        StyleCondition condition;
        std::shared_ptr<Style> overrideStyle;
    };

    struct ChildRule {
        WidgetType widgetType = WidgetType::Any;
        std::shared_ptr<Style> childStyle;
    };

    struct AnimationSpec {
        std::shared_ptr<Keyframes> frames;
        float durationSeconds = 0.0f;
        int iterations = 1;
        EasingCurve curve = EasingCurve(EasingKind::EaseInOut);
    };

    Style width(const Length& value) const;
    Style height(const Length& value) const;
    Style minWidth(const Length& value) const;
    Style maxWidth(const Length& value) const;
    Style minHeight(const Length& value) const;
    Style maxHeight(const Length& value) const;
    Style aspectRatio(float ratio) const;

    Style padding(const Length& uniform) const;
    Style padding(const Length& vertical, const Length& horizontal) const;
    Style padding(
        const Length& topVal,
        const Length& rightVal,
        const Length& bottomVal,
        const Length& leftVal) const;
    Style paddingInline(const Length& horizontal) const;
    Style paddingBlock(const Length& vertical) const;

    Style margin(const Length& uniform) const;
    Style margin(const Length& vertical, const Length& horizontal) const;
    Style margin(
        const Length& topVal,
        const Length& rightVal,
        const Length& bottomVal,
        const Length& leftVal) const;
    Style marginInline(const Length& horizontal) const;
    Style marginBlock(const Length& vertical) const;

    Style border(const Length& widthValue, const ColorSpec& borderColorValue) const;
    Style borderWidth(const Length& widthValue) const;
    Style borderColor(const ColorSpec& colorValue) const;
    Style outline(const Length& widthValue, const ColorSpec& outlineColorValue) const;

    Style background(const BrushSpec& brushValue) const;
    Style color(const ColorSpec& textColorValue) const;
    Style opacity(float value) const;

    Style flex(FlexDirection direction = FlexDirection::Row) const;
    Style gap(const Length& value) const;
    Style rowGap(const Length& value) const;
    Style columnGap(const Length& value) const;
    Style justify(JustifyContent value) const;
    Style justify(AlignMode value) const;
    Style align(AlignMode value) const;
    Style align(JustifyContent value) const;
    Style alignSelf(AlignMode value) const;
    Style alignSelf(JustifyContent value) const;
    Style grow(float value) const;
    Style shrink(float value) const;
    Style wrap(bool enabled) const;

    Style grid(const GridTemplate& columns) const;
    Style grid(SubgridTag) const;
    Style gridGap(const Length& value) const;
    Style column(int startLine, int endLine) const;
    Style row(int startLine, int endLine) const;

    Style radius(const Length& uniform) const;
    Style radius(
        const Length& topLeft,
        const Length& topRight,
        const Length& bottomRight,
        const Length& bottomLeft) const;
    Style shadow(
        float offsetX,
        float offsetY,
        float blurRadius,
        const ColorSpec& shadowColor,
        float spreadRadius = 0.0f) const;
    Style shadow(
        InsetTag,
        float offsetX,
        float offsetY,
        float blurRadius,
        const ColorSpec& shadowColor,
        float spreadRadius = 0.0f) const;
    Style textShadow(
        float offsetX,
        float offsetY,
        float blurRadius,
        const ColorSpec& shadowColor) const;

    Style backdropBlur(float radiusPixels) const;
    Style blur(float radiusPixels) const;
    Style brightness(float factor) const;
    Style grayscale(float amount) const;

    Style font(std::string_view familyName) const;
    Style fontSize(const Length& sizeValue) const;
    Style fontWeight(int weightValue) const;
    Style lineHeight(float multiplier) const;
    Style letterSpacing(const Length& spacingValue) const;
    Style textAlign(TextAlign alignment) const;
    Style textAlign(AlignMode alignment) const;
    Style ellipsis(bool enabled = true) const;
    Style lineClamp(int maxLines) const;
    Style textBalance(bool enabled = true) const;
    Style textWrap(bool enabled) const;

    Style hover(const Style& stateStyle) const;
    Style active(const Style& stateStyle) const;
    Style focus(const Style& stateStyle) const;
    Style focusVisible(const Style& stateStyle) const;
    Style disabled(const Style& stateStyle) const;
    Style checked(const Style& stateStyle) const;

    Style when(const StyleCondition& condition, const Style& matchingStyle) const;
    Style child(WidgetType targetWidget, const Style& nestedStyle) const;

    Style translate(const Length& dx, const Length& dy) const;
    Style scale(float uniformFactor) const;
    Style scale(float scaleX, float scaleY) const;
    Style rotate(float angleDegrees) const;
    Style origin(AlignMode transformOrigin) const;

    Style transition(float durationSeconds, const EasingCurve& curve = EasingCurve(EasingKind::Ease)) const;
    Style transition(
        TransitionProperty property,
        float durationSeconds,
        const EasingCurve& curve = EasingCurve(EasingKind::Ease)) const;
    Style animation(
        const Keyframes& keyframesValue,
        float durationSeconds,
        int iterationCount = 1,
        const EasingCurve& curve = EasingCurve(EasingKind::EaseInOut)) const;

    Style cursor(CursorKind cursorValue) const;
    Style overflow(OverflowMode overflowValue) const;
    Style smoothScroll(bool enabled = true) const;
    Style zIndex(int layerIndex) const;
    Style position(PositionMode mode) const;
    Style top(const Length& value) const;
    Style right(const Length& value) const;
    Style bottom(const Length& value) const;
    Style left(const Length& value) const;
    Style visible(bool isVisibleValue) const;

    Style mergedWith(const Style& overrideStyle) const;
    Style childStyleFor(WidgetType targetWidget) const;
    bool hasChildRules() const;
    const std::vector<TransitionSpec>& transitions() const;

private:
    friend struct ComputedStyle;
    friend class LayoutEngine;
    friend class MotionEngine;

    Length _width;
    Length _height;
    Length _minWidth;
    Length _maxWidth;
    Length _minHeight;
    Length _maxHeight;
    std::optional<float> _aspectRatio;

    Length _paddingTop;
    Length _paddingRight;
    Length _paddingBottom;
    Length _paddingLeft;

    Length _marginTop;
    Length _marginRight;
    Length _marginBottom;
    Length _marginLeft;

    Length _borderWidth;
    ColorSpec _borderColor;
    Length _outlineWidth;
    ColorSpec _outlineColor;

    BrushSpec _background;
    ColorSpec _textColor;
    std::optional<float> _opacity;

    std::optional<DisplayMode> _display;
    std::optional<FlexDirection> _flexDirection;
    Length _rowGap;
    Length _columnGap;
    std::optional<JustifyContent> _justifyContent;
    std::optional<AlignMode> _alignItems;
    std::optional<AlignMode> _alignSelf;
    std::optional<float> _flexGrow;
    std::optional<float> _flexShrink;
    std::optional<bool> _flexWrap;

    std::optional<GridTemplate> _gridColumns;
    std::optional<int> _columnStart;
    std::optional<int> _columnEnd;
    std::optional<int> _rowStart;
    std::optional<int> _rowEnd;

    Length _radiusTopLeft;
    Length _radiusTopRight;
    Length _radiusBottomRight;
    Length _radiusBottomLeft;
    std::optional<ShadowSpec> _outerShadow;
    std::optional<ShadowSpec> _insetShadow;
    std::optional<ShadowSpec> _textShadow;

    std::optional<float> _backdropBlur;
    std::optional<float> _blur;
    std::optional<float> _brightness;
    std::optional<float> _grayscale;

    std::optional<std::string> _fontFamily;
    Length _fontSize;
    std::optional<int> _fontWeight;
    std::optional<float> _lineHeight;
    Length _letterSpacing;
    std::optional<TextAlign> _textAlign;
    std::optional<bool> _ellipsis;
    std::optional<int> _lineClamp;
    std::optional<bool> _textBalance;
    std::optional<bool> _textWrap;

    std::shared_ptr<Style> _hoverStyle;
    std::shared_ptr<Style> _activeStyle;
    std::shared_ptr<Style> _focusStyle;
    std::shared_ptr<Style> _focusVisibleStyle;
    std::shared_ptr<Style> _disabledStyle;
    std::shared_ptr<Style> _checkedStyle;

    std::vector<ConditionalRule> _conditionalRules;
    std::vector<ChildRule> _childRules;

    Length _translateX;
    Length _translateY;
    std::optional<Vec2> _scale;
    std::optional<float> _rotateDegrees;
    std::optional<AlignMode> _transformOrigin;

    std::vector<TransitionSpec> _transitions;
    std::optional<AnimationSpec> _animation;

    std::optional<CursorKind> _cursor;
    std::optional<OverflowMode> _overflow;
    std::optional<bool> _smoothScroll;
    std::optional<int> _zIndex;
    std::optional<PositionMode> _positionMode;
    Length _top;
    Length _right;
    Length _bottom;
    Length _left;
    std::optional<bool> _visible;
};

Style style();

class Keyframes {
public:
    struct Stop {
        float progress = 0.0f;
        Style frameStyle;
    };

    Keyframes at(float progress, const Style& frameStyle) const;
    const std::vector<Stop>& stops() const;

private:
    std::vector<Stop> _stops;
};

Keyframes keyframes();
}
