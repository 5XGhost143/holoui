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
        float delaySeconds = 0.0f;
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
        bool scrollDriven = false;
        float scrollRange = 0.0f;
    };

    struct LayoutTransitionSpec {
        float durationSeconds = 0.0f;
        EasingCurve curve = EasingCurve(EasingKind::EaseOut);
    };

    struct RareData;

    Style() = default;
    Style(const Style& other);
    Style(Style&& other) noexcept;
    Style& operator=(const Style& other);
    Style& operator=(Style&& other) noexcept;
    ~Style();

    Style width(const Length& value) const;
    Style height(const Length& value) const;
    Style minWidth(const Length& value) const;
    Style maxWidth(const Length& value) const;
    Style minHeight(const Length& value) const;
    Style maxHeight(const Length& value) const;
    Style aspectRatio(float ratio) const;
    Style objectFit(ObjectFit fitMode) const;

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
    Style borderStyle(BorderStyle styleValue) const;
    Style outline(const Length& widthValue, const ColorSpec& outlineColorValue) const;
    Style outlineOffset(const Length& offsetValue) const;
    Style ring(
        const Length& widthValue,
        const ColorSpec& ringColorValue,
        const Length& offsetValue = 2.0f) const;

    Style background(const BrushSpec& brushValue) const;
    Style color(const ColorSpec& textColorValue) const;
    Style accentColor(const ColorSpec& accentColorValue) const;
    Style caretColor(const ColorSpec& caretColorValue) const;
    Style selectionColor(const ColorSpec& selectionColorValue) const;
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
    Style placeItems(AlignMode value) const;
    Style placeContent(JustifyContent value) const;
    Style grow(float value) const;
    Style shrink(float value) const;
    Style wrap(bool enabled) const;
    Style divide(const Length& widthValue, const ColorSpec& dividerColor) const;

    Style grid(const GridTemplate& columns) const;
    Style grid(SubgridTag) const;
    Style gridAutoFlowDense(bool enabled = true) const;
    Style gridGap(const Length& value) const;
    Style column(int startLine, int endLine) const;
    Style row(int startLine, int endLine) const;

    Style radius(const Length& uniform) const;
    Style radius(
        const Length& topLeft,
        const Length& topRight,
        const Length& bottomRight,
        const Length& bottomLeft) const;
    Style squircle(bool enabled = true) const;
    Style clipPath(ClipShape shape) const;
    Style clipCircle() const;
    Style maskFade(float topPixels, float bottomPixels = 0.0f) const;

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
    Style shadowLayer(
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
    Style saturate(float factor) const;
    Style contrast(float factor) const;
    Style hueRotate(float degrees) const;
    Style sepia(float amount) const;
    Style invert(float amount) const;
    Style blendMode(BlendMode mode) const;

    Style font(std::string_view familyName) const;
    Style fontSize(const Length& sizeValue) const;
    Style fontWeight(int weightValue) const;
    Style lineHeight(float multiplier) const;
    Style letterSpacing(const Length& spacingValue) const;
    Style textAlign(TextAlign alignment) const;
    Style textAlign(AlignMode alignment) const;
    Style textDecoration(TextDecoration decoration) const;
    Style underlineOffset(float pixels) const;
    Style decorationThickness(float pixels) const;
    Style textTransform(TextTransform transform) const;
    Style tabularNums(bool enabled = true) const;
    Style whiteSpace(WhiteSpace mode) const;
    Style textGradient(const BrushSpec& gradient) const;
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
    Style startingStyle(const Style& initialStyle) const;

    Style when(const StyleCondition& condition, const Style& matchingStyle) const;
    Style child(WidgetType targetWidget, const Style& nestedStyle) const;

    Style translate(const Length& dx, const Length& dy) const;
    Style scale(float uniformFactor) const;
    Style scale(float scaleX, float scaleY) const;
    Style rotate(float angleDegrees) const;
    Style rotateX(float angleDegrees) const;
    Style rotateY(float angleDegrees) const;
    Style skew(float degX, float degY) const;
    Style perspective(float distancePixels) const;
    Style origin(AlignMode transformOrigin) const;

    Style transition(float durationSeconds, const EasingCurve& curve = EasingCurve(EasingKind::Ease)) const;
    Style transition(
        TransitionProperty property,
        float durationSeconds,
        const EasingCurve& curve = EasingCurve(EasingKind::Ease)) const;
    Style transitionDelay(float delaySeconds) const;
    Style stagger(float delayPerSiblingSeconds) const;
    Style layoutTransition(
        float durationSeconds,
        const EasingCurve& curve = EasingCurve(EasingKind::EaseOut)) const;
    Style viewTransition(std::string_view groupName) const;
    Style animation(
        const Keyframes& keyframesValue,
        float durationSeconds,
        int iterationCount = 1,
        const EasingCurve& curve = EasingCurve(EasingKind::EaseInOut)) const;
    Style scrollDriven(const Keyframes& keyframesValue, float maxScrollRange = 0.0f) const;

    Style cursor(CursorKind cursorValue) const;
    Style overflow(OverflowMode overflowValue) const;
    Style smoothScroll(bool enabled = true) const;
    Style scrollSnap(ScrollSnapType snapType) const;
    Style scrollSnapAlign(AlignMode alignMode) const;
    Style overscrollContain(bool enabled = true) const;
    Style scrollbarWidth(float pixels) const;
    Style scrollbarColor(const ColorSpec& thumbColor) const;
    Style scrollbarGutterStable(bool enabled = true) const;
    Style pointerEvents(bool enabled) const;
    Style userSelect(bool enabled) const;

    Style zIndex(int layerIndex) const;
    Style position(PositionMode mode) const;
    Style sticky() const;
    Style top(const Length& value) const;
    Style right(const Length& value) const;
    Style bottom(const Length& value) const;
    Style left(const Length& value) const;
    Style inset(const Length& value) const;
    Style insetInline(const Length& horizontal) const;
    Style insetBlock(const Length& vertical) const;
    Style anchorName(std::string_view name) const;
    Style positionAnchor(std::string_view anchorNameValue) const;
    Style positionArea(AlignMode vertical, AlignMode horizontal = AlignMode::Center) const;
    Style visible(bool isVisibleValue) const;
    Style windowDragRegion(bool enabled = true) const;

    Style mergedWith(const Style& overrideStyle) const;
    void applyOverridesFrom(const Style& overrideStyle);
    Style childStyleFor(WidgetType targetWidget) const;
    bool hasChildRules() const;
    bool hasConditionalRules() const;
    bool hasHoverRules() const;
    bool isEmpty() const;
    const std::vector<TransitionSpec>& transitions() const;

private:
    friend struct ComputedStyle;
    friend class LayoutEngine;
    friend class MotionEngine;

    Style cloneMutated() const;
    const RareData* rareData() const;
    RareData& mutableRare();

    Length _width;
    Length _height;
    Length _minWidth;
    Length _maxWidth;
    Length _minHeight;
    Length _maxHeight;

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
    std::optional<BorderStyle> _borderStyle;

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

    Length _radiusTopLeft;
    Length _radiusTopRight;
    Length _radiusBottomRight;
    Length _radiusBottomLeft;

    Length _fontSize;
    std::optional<int> _fontWeight;
    std::optional<float> _lineHeight;
    Length _letterSpacing;
    std::optional<TextAlign> _textAlign;
    std::optional<TextDecoration> _textDecoration;
    std::optional<bool> _textWrap;

    std::optional<CursorKind> _cursor;
    std::optional<bool> _pointerEvents;
    std::optional<int> _zIndex;
    std::optional<PositionMode> _positionMode;
    Length _top;
    Length _right;
    Length _bottom;
    Length _left;
    std::optional<bool> _visible;

    uint32_t _rareHandle = 0;
    bool _isEmpty = true;
};

struct Style::RareData {
    std::optional<float> aspectRatio;
    std::optional<ObjectFit> objectFit;

    Length outlineWidth;
    ColorSpec outlineColor;
    Length outlineOffset;

    ColorSpec accentColor;
    ColorSpec caretColor;
    ColorSpec selectionColor;

    Length divideWidth;
    ColorSpec divideColor;

    std::optional<GridTemplate> gridColumns;
    std::optional<bool> gridAutoFlowDense;
    std::optional<int> columnStart;
    std::optional<int> columnEnd;
    std::optional<int> rowStart;
    std::optional<int> rowEnd;

    std::optional<bool> squircle;
    std::optional<ClipShape> clipShape;
    std::optional<float> maskFadeTop;
    std::optional<float> maskFadeBottom;
    std::optional<ShadowSpec> outerShadow;
    std::optional<ShadowSpec> secondaryShadow;
    std::optional<ShadowSpec> insetShadow;
    std::optional<ShadowSpec> textShadow;

    std::optional<float> backdropBlur;
    std::optional<float> blur;
    std::optional<float> brightness;
    std::optional<float> grayscale;
    std::optional<float> saturate;
    std::optional<float> contrast;
    std::optional<float> hueRotateDegrees;
    std::optional<float> sepia;
    std::optional<float> invert;
    std::optional<BlendMode> blendMode;

    std::optional<std::string_view> fontFamily;
    std::optional<float> underlineOffset;
    std::optional<float> decorationThickness;
    std::optional<TextTransform> textTransform;
    std::optional<bool> tabularNums;
    std::optional<WhiteSpace> whiteSpace;
    BrushSpec textGradient;
    std::optional<bool> ellipsis;
    std::optional<int> lineClamp;
    std::optional<bool> textBalance;

    std::shared_ptr<Style> hoverStyle;
    std::shared_ptr<Style> activeStyle;
    std::shared_ptr<Style> focusStyle;
    std::shared_ptr<Style> focusVisibleStyle;
    std::shared_ptr<Style> disabledStyle;
    std::shared_ptr<Style> checkedStyle;
    std::shared_ptr<Style> startingStyle;

    std::vector<ConditionalRule> conditionalRules;
    std::vector<ChildRule> childRules;

    Length translateX;
    Length translateY;
    std::optional<Vec2> scale;
    std::optional<float> rotateDegrees;
    std::optional<float> rotateXDegrees;
    std::optional<float> rotateYDegrees;
    std::optional<Vec2> skewDegrees;
    std::optional<float> perspective;
    std::optional<AlignMode> transformOrigin;

    std::vector<TransitionSpec> transitions;
    std::optional<float> transitionDelaySeconds;
    std::optional<float> staggerSeconds;
    std::optional<LayoutTransitionSpec> layoutTransition;
    std::optional<std::string_view> viewTransitionName;
    std::optional<AnimationSpec> animation;

    std::optional<OverflowMode> overflow;
    std::optional<bool> smoothScroll;
    std::optional<ScrollSnapType> scrollSnap;
    std::optional<AlignMode> scrollSnapAlign;
    std::optional<bool> overscrollContain;
    std::optional<float> scrollbarWidth;
    ColorSpec scrollbarColor;
    std::optional<bool> scrollbarGutterStable;
    std::optional<bool> userSelect;

    std::optional<std::string_view> anchorName;
    std::optional<std::string_view> positionAnchor;
    std::optional<AlignMode> positionAreaY;
    std::optional<AlignMode> positionAreaX;
    std::optional<bool> windowDragRegion;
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

template <typename Key>
class StyleVariants {
public:
    StyleVariants() = default;

    explicit StyleVariants(const Style& baseStyle)
        : _baseStyle(baseStyle) {
    }

    StyleVariants& base(const Style& baseStyle) {
        _baseStyle = baseStyle;
        return *this;
    }

    StyleVariants& add(const Key& key, const Style& variantStyle) {
        for (Entry& entry : _entries) {
            if (entry.key == key) {
                entry.variantStyle = variantStyle;
                return *this;
            }
        }
        _entries.push_back(Entry{key, variantStyle});
        return *this;
    }

    Style resolve(const Key& key, const Style& overrideStyle = Style()) const {
        Style result = _baseStyle;
        for (const Entry& entry : _entries) {
            if (entry.key == key) {
                result = result.mergedWith(entry.variantStyle);
                break;
            }
        }
        return result.mergedWith(overrideStyle);
    }

private:
    struct Entry {
        Key key;
        Style variantStyle;
    };

    Style _baseStyle;
    std::vector<Entry> _entries;
};
}
