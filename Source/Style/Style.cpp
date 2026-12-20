#include "Style/Style.h"

#include "Memory/HandlePool.h"

#include <algorithm>

namespace holo {
namespace {
HandlePool<Style::RareData>& styleRarePool() {
    static HandlePool<Style::RareData> pool;
    return pool;
}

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
        dst = src;
    } else {
        dst = std::make_shared<Style>(dst->mergedWith(*src));
    }
}

void mergeRareData(Style::RareData& out, const Style::RareData& ov) {
    mergeOptional(out.aspectRatio, ov.aspectRatio);
    mergeOptional(out.objectFit, ov.objectFit);
    mergeOptional(out.backgroundImageTexture, ov.backgroundImageTexture);
    mergeOptional(out.backgroundImagePath, ov.backgroundImagePath);
    mergeOptional(out.backgroundImageFit, ov.backgroundImageFit);
    if (ov.backgroundImageTint.isSet()) {
        out.backgroundImageTint = ov.backgroundImageTint;
    }
    mergeOptional(out.nineSliceTexture, ov.nineSliceTexture);
    if (ov.nineSliceTexture.has_value()) {
        out.nineSliceTop = ov.nineSliceTop;
        out.nineSliceRight = ov.nineSliceRight;
        out.nineSliceBottom = ov.nineSliceBottom;
        out.nineSliceLeft = ov.nineSliceLeft;
        out.nineSliceTextureSize = ov.nineSliceTextureSize;
    }
    if (ov.nineSliceTint.isSet()) {
        out.nineSliceTint = ov.nineSliceTint;
    }

    mergeOptional(out.boxSizing, ov.boxSizing);
    mergeOptional(out.zoomFactor, ov.zoomFactor);
    mergeLength(out.outlineWidth, ov.outlineWidth);
    if (ov.outlineColor.isSet()) {
        out.outlineColor = ov.outlineColor;
    }
    mergeLength(out.outlineOffset, ov.outlineOffset);
    mergeLength(out.insetRingWidth, ov.insetRingWidth);
    if (ov.insetRingColor.isSet()) {
        out.insetRingColor = ov.insetRingColor;
    }

    mergeLength(out.borderTopWidth, ov.borderTopWidth);
    mergeLength(out.borderRightWidth, ov.borderRightWidth);
    mergeLength(out.borderBottomWidth, ov.borderBottomWidth);
    mergeLength(out.borderLeftWidth, ov.borderLeftWidth);

    if (ov.accentColor.isSet()) {
        out.accentColor = ov.accentColor;
    }
    if (ov.caretColor.isSet()) {
        out.caretColor = ov.caretColor;
    }
    if (ov.selectionColor.isSet()) {
        out.selectionColor = ov.selectionColor;
    }

    mergeLength(out.divideWidth, ov.divideWidth);
    if (ov.divideColor.isSet()) {
        out.divideColor = ov.divideColor;
    }

    mergeOptional(out.justifySelf, ov.justifySelf);
    mergeOptional(out.gridColumns, ov.gridColumns);
    mergeOptional(out.gridRows, ov.gridRows);
    mergeOptional(out.gridAutoFlowDense, ov.gridAutoFlowDense);
    mergeOptional(out.order, ov.order);
    mergeLength(out.flexBasis, ov.flexBasis);
    mergeOptional(out.columnStart, ov.columnStart);
    mergeOptional(out.columnEnd, ov.columnEnd);
    mergeOptional(out.rowStart, ov.rowStart);
    mergeOptional(out.rowEnd, ov.rowEnd);
    mergeOptional(out.columnSpan, ov.columnSpan);
    mergeOptional(out.rowSpan, ov.rowSpan);

    mergeOptional(out.squircle, ov.squircle);
    mergeOptional(out.clipShape, ov.clipShape);
    mergeOptional(out.maskFadeTop, ov.maskFadeTop);
    mergeOptional(out.maskFadeBottom, ov.maskFadeBottom);
    mergeOptional(out.outerShadow, ov.outerShadow);
    mergeOptional(out.secondaryShadow, ov.secondaryShadow);
    mergeOptional(out.insetShadow, ov.insetShadow);
    mergeOptional(out.textShadow, ov.textShadow);

    mergeOptional(out.backdropBlur, ov.backdropBlur);
    mergeOptional(out.blur, ov.blur);
    mergeOptional(out.brightness, ov.brightness);
    mergeOptional(out.grayscale, ov.grayscale);
    mergeOptional(out.saturate, ov.saturate);
    mergeOptional(out.contrast, ov.contrast);
    mergeOptional(out.hueRotateDegrees, ov.hueRotateDegrees);
    mergeOptional(out.sepia, ov.sepia);
    mergeOptional(out.invert, ov.invert);
    mergeOptional(out.blendMode, ov.blendMode);

    mergeOptional(out.fontFamily, ov.fontFamily);
    mergeOptional(out.fontStyle, ov.fontStyle);
    if (ov.textDecorationColor.isSet()) {
        out.textDecorationColor = ov.textDecorationColor;
    }
    mergeOptional(out.textDecorationStyle, ov.textDecorationStyle);
    mergeOptional(out.underlineOffset, ov.underlineOffset);
    mergeOptional(out.decorationThickness, ov.decorationThickness);
    mergeLength(out.textIndent, ov.textIndent);
    mergeLength(out.wordSpacing, ov.wordSpacing);
    mergeOptional(out.textBoxTrim, ov.textBoxTrim);
    mergeOptional(out.textTransform, ov.textTransform);
    mergeOptional(out.tabularNums, ov.tabularNums);
    mergeOptional(out.ligatures, ov.ligatures);
    mergeOptional(out.kerning, ov.kerning);
    mergeOptional(out.whiteSpace, ov.whiteSpace);
    if (ov.textGradient.isSet()) {
        out.textGradient = ov.textGradient;
    }
    mergeOptional(out.ellipsis, ov.ellipsis);
    mergeOptional(out.lineClamp, ov.lineClamp);
    mergeOptional(out.textBalance, ov.textBalance);

    mergeSharedStyle(out.hoverStyle, ov.hoverStyle);
    mergeSharedStyle(out.activeStyle, ov.activeStyle);
    mergeSharedStyle(out.focusStyle, ov.focusStyle);
    mergeSharedStyle(out.focusVisibleStyle, ov.focusVisibleStyle);
    mergeSharedStyle(out.disabledStyle, ov.disabledStyle);
    mergeSharedStyle(out.checkedStyle, ov.checkedStyle);
    mergeSharedStyle(out.startingStyle, ov.startingStyle);

    if (!ov.conditionalRules.empty()) {
        out.conditionalRules.insert(
            out.conditionalRules.end(),
            ov.conditionalRules.begin(),
            ov.conditionalRules.end());
    }
    if (!ov.childRules.empty()) {
        out.childRules.insert(
            out.childRules.end(),
            ov.childRules.begin(),
            ov.childRules.end());
    }

    mergeLength(out.translateX, ov.translateX);
    mergeLength(out.translateY, ov.translateY);
    mergeOptional(out.scale, ov.scale);
    mergeOptional(out.scaleX, ov.scaleX);
    mergeOptional(out.scaleY, ov.scaleY);
    mergeOptional(out.rotateDegrees, ov.rotateDegrees);
    mergeOptional(out.rotateXDegrees, ov.rotateXDegrees);
    mergeOptional(out.rotateYDegrees, ov.rotateYDegrees);
    mergeOptional(out.skewDegrees, ov.skewDegrees);
    mergeOptional(out.perspective, ov.perspective);
    mergeOptional(out.transformOrigin, ov.transformOrigin);

    if (!ov.transitions.empty()) {
        out.transitions.insert(
            out.transitions.end(),
            ov.transitions.begin(),
            ov.transitions.end());
    }
    mergeOptional(out.transitionDelaySeconds, ov.transitionDelaySeconds);
    mergeOptional(out.staggerSeconds, ov.staggerSeconds);
    mergeOptional(out.layoutTransition, ov.layoutTransition);
    mergeOptional(out.viewTransitionName, ov.viewTransitionName);
    mergeOptional(out.animation, ov.animation);
    mergeOptional(out.animationDelaySeconds, ov.animationDelaySeconds);
    mergeOptional(out.animationDirection, ov.animationDirection);
    mergeOptional(out.animationFillMode, ov.animationFillMode);

    mergeOptional(out.overflow, ov.overflow);
    mergeOptional(out.overflowX, ov.overflowX);
    mergeOptional(out.overflowY, ov.overflowY);
    mergeOptional(out.smoothScroll, ov.smoothScroll);
    mergeOptional(out.scrollSnap, ov.scrollSnap);
    mergeOptional(out.scrollSnapAlign, ov.scrollSnapAlign);
    mergeLength(out.scrollMargin, ov.scrollMargin);
    mergeLength(out.scrollPadding, ov.scrollPadding);
    mergeOptional(out.overscrollContain, ov.overscrollContain);
    mergeOptional(out.scrollbarWidth, ov.scrollbarWidth);
    if (ov.scrollbarColor.isSet()) {
        out.scrollbarColor = ov.scrollbarColor;
    }
    mergeOptional(out.scrollbarGutterStable, ov.scrollbarGutterStable);
    mergeOptional(out.userSelect, ov.userSelect);
    mergeOptional(out.visibilityMode, ov.visibilityMode);

    mergeOptional(out.anchorName, ov.anchorName);
    mergeOptional(out.positionAnchor, ov.positionAnchor);
    mergeOptional(out.positionAreaY, ov.positionAreaY);
    mergeOptional(out.positionAreaX, ov.positionAreaX);
    mergeOptional(out.windowDragRegion, ov.windowDragRegion);
}
}

Style::Style(const Style& other)
    : _width(other._width),
      _height(other._height),
      _minWidth(other._minWidth),
      _maxWidth(other._maxWidth),
      _minHeight(other._minHeight),
      _maxHeight(other._maxHeight),
      _paddingTop(other._paddingTop),
      _paddingRight(other._paddingRight),
      _paddingBottom(other._paddingBottom),
      _paddingLeft(other._paddingLeft),
      _marginTop(other._marginTop),
      _marginRight(other._marginRight),
      _marginBottom(other._marginBottom),
      _marginLeft(other._marginLeft),
      _borderWidth(other._borderWidth),
      _borderColor(other._borderColor),
      _borderStyle(other._borderStyle),
      _background(other._background),
      _textColor(other._textColor),
      _opacity(other._opacity),
      _display(other._display),
      _flexDirection(other._flexDirection),
      _rowGap(other._rowGap),
      _columnGap(other._columnGap),
      _justifyContent(other._justifyContent),
      _alignItems(other._alignItems),
      _alignSelf(other._alignSelf),
      _flexGrow(other._flexGrow),
      _flexShrink(other._flexShrink),
      _flexWrap(other._flexWrap),
      _radiusTopLeft(other._radiusTopLeft),
      _radiusTopRight(other._radiusTopRight),
      _radiusBottomRight(other._radiusBottomRight),
      _radiusBottomLeft(other._radiusBottomLeft),
      _fontSize(other._fontSize),
      _fontWeight(other._fontWeight),
      _lineHeight(other._lineHeight),
      _letterSpacing(other._letterSpacing),
      _textAlign(other._textAlign),
      _textDecoration(other._textDecoration),
      _textWrap(other._textWrap),
      _cursor(other._cursor),
      _pointerEvents(other._pointerEvents),
      _zIndex(other._zIndex),
      _positionMode(other._positionMode),
      _top(other._top),
      _right(other._right),
      _bottom(other._bottom),
      _left(other._left),
      _visible(other._visible),
      _rareHandle(other._rareHandle),
      _isEmpty(other._isEmpty) {
    if (_rareHandle != 0) {
        styleRarePool().retain(_rareHandle);
    }
}

Style::Style(Style&& other) noexcept
    : _width(std::move(other._width)),
      _height(std::move(other._height)),
      _minWidth(std::move(other._minWidth)),
      _maxWidth(std::move(other._maxWidth)),
      _minHeight(std::move(other._minHeight)),
      _maxHeight(std::move(other._maxHeight)),
      _paddingTop(std::move(other._paddingTop)),
      _paddingRight(std::move(other._paddingRight)),
      _paddingBottom(std::move(other._paddingBottom)),
      _paddingLeft(std::move(other._paddingLeft)),
      _marginTop(std::move(other._marginTop)),
      _marginRight(std::move(other._marginRight)),
      _marginBottom(std::move(other._marginBottom)),
      _marginLeft(std::move(other._marginLeft)),
      _borderWidth(std::move(other._borderWidth)),
      _borderColor(std::move(other._borderColor)),
      _borderStyle(other._borderStyle),
      _background(std::move(other._background)),
      _textColor(std::move(other._textColor)),
      _opacity(other._opacity),
      _display(other._display),
      _flexDirection(other._flexDirection),
      _rowGap(std::move(other._rowGap)),
      _columnGap(std::move(other._columnGap)),
      _justifyContent(other._justifyContent),
      _alignItems(other._alignItems),
      _alignSelf(other._alignSelf),
      _flexGrow(other._flexGrow),
      _flexShrink(other._flexShrink),
      _flexWrap(other._flexWrap),
      _radiusTopLeft(std::move(other._radiusTopLeft)),
      _radiusTopRight(std::move(other._radiusTopRight)),
      _radiusBottomRight(std::move(other._radiusBottomRight)),
      _radiusBottomLeft(std::move(other._radiusBottomLeft)),
      _fontSize(std::move(other._fontSize)),
      _fontWeight(other._fontWeight),
      _lineHeight(other._lineHeight),
      _letterSpacing(std::move(other._letterSpacing)),
      _textAlign(other._textAlign),
      _textDecoration(other._textDecoration),
      _textWrap(other._textWrap),
      _cursor(other._cursor),
      _pointerEvents(other._pointerEvents),
      _zIndex(other._zIndex),
      _positionMode(other._positionMode),
      _top(std::move(other._top)),
      _right(std::move(other._right)),
      _bottom(std::move(other._bottom)),
      _left(std::move(other._left)),
      _visible(other._visible),
      _rareHandle(other._rareHandle),
      _isEmpty(other._isEmpty) {
    other._rareHandle = 0;
    other._isEmpty = true;
}

Style& Style::operator=(const Style& other) {
    if (this == &other) {
        return *this;
    }
    if (other._rareHandle != 0) {
        styleRarePool().retain(other._rareHandle);
    }
    if (_rareHandle != 0) {
        styleRarePool().release(_rareHandle);
    }
    _width = other._width;
    _height = other._height;
    _minWidth = other._minWidth;
    _maxWidth = other._maxWidth;
    _minHeight = other._minHeight;
    _maxHeight = other._maxHeight;
    _paddingTop = other._paddingTop;
    _paddingRight = other._paddingRight;
    _paddingBottom = other._paddingBottom;
    _paddingLeft = other._paddingLeft;
    _marginTop = other._marginTop;
    _marginRight = other._marginRight;
    _marginBottom = other._marginBottom;
    _marginLeft = other._marginLeft;
    _borderWidth = other._borderWidth;
    _borderColor = other._borderColor;
    _borderStyle = other._borderStyle;
    _background = other._background;
    _textColor = other._textColor;
    _opacity = other._opacity;
    _display = other._display;
    _flexDirection = other._flexDirection;
    _rowGap = other._rowGap;
    _columnGap = other._columnGap;
    _justifyContent = other._justifyContent;
    _alignItems = other._alignItems;
    _alignSelf = other._alignSelf;
    _flexGrow = other._flexGrow;
    _flexShrink = other._flexShrink;
    _flexWrap = other._flexWrap;
    _radiusTopLeft = other._radiusTopLeft;
    _radiusTopRight = other._radiusTopRight;
    _radiusBottomRight = other._radiusBottomRight;
    _radiusBottomLeft = other._radiusBottomLeft;
    _fontSize = other._fontSize;
    _fontWeight = other._fontWeight;
    _lineHeight = other._lineHeight;
    _letterSpacing = other._letterSpacing;
    _textAlign = other._textAlign;
    _textDecoration = other._textDecoration;
    _textWrap = other._textWrap;
    _cursor = other._cursor;
    _pointerEvents = other._pointerEvents;
    _zIndex = other._zIndex;
    _positionMode = other._positionMode;
    _top = other._top;
    _right = other._right;
    _bottom = other._bottom;
    _left = other._left;
    _visible = other._visible;
    _rareHandle = other._rareHandle;
    _isEmpty = other._isEmpty;
    return *this;
}

Style& Style::operator=(Style&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    if (_rareHandle != 0) {
        styleRarePool().release(_rareHandle);
    }
    _width = std::move(other._width);
    _height = std::move(other._height);
    _minWidth = std::move(other._minWidth);
    _maxWidth = std::move(other._maxWidth);
    _minHeight = std::move(other._minHeight);
    _maxHeight = std::move(other._maxHeight);
    _paddingTop = std::move(other._paddingTop);
    _paddingRight = std::move(other._paddingRight);
    _paddingBottom = std::move(other._paddingBottom);
    _paddingLeft = std::move(other._paddingLeft);
    _marginTop = std::move(other._marginTop);
    _marginRight = std::move(other._marginRight);
    _marginBottom = std::move(other._marginBottom);
    _marginLeft = std::move(other._marginLeft);
    _borderWidth = std::move(other._borderWidth);
    _borderColor = std::move(other._borderColor);
    _borderStyle = other._borderStyle;
    _background = std::move(other._background);
    _textColor = std::move(other._textColor);
    _opacity = other._opacity;
    _display = other._display;
    _flexDirection = other._flexDirection;
    _rowGap = std::move(other._rowGap);
    _columnGap = std::move(other._columnGap);
    _justifyContent = other._justifyContent;
    _alignItems = other._alignItems;
    _alignSelf = other._alignSelf;
    _flexGrow = other._flexGrow;
    _flexShrink = other._flexShrink;
    _flexWrap = other._flexWrap;
    _radiusTopLeft = std::move(other._radiusTopLeft);
    _radiusTopRight = std::move(other._radiusTopRight);
    _radiusBottomRight = std::move(other._radiusBottomRight);
    _radiusBottomLeft = std::move(other._radiusBottomLeft);
    _fontSize = std::move(other._fontSize);
    _fontWeight = other._fontWeight;
    _lineHeight = other._lineHeight;
    _letterSpacing = std::move(other._letterSpacing);
    _textAlign = other._textAlign;
    _textDecoration = other._textDecoration;
    _textWrap = other._textWrap;
    _cursor = other._cursor;
    _pointerEvents = other._pointerEvents;
    _zIndex = other._zIndex;
    _positionMode = other._positionMode;
    _top = std::move(other._top);
    _right = std::move(other._right);
    _bottom = std::move(other._bottom);
    _left = std::move(other._left);
    _visible = other._visible;
    _rareHandle = other._rareHandle;
    _isEmpty = other._isEmpty;
    other._rareHandle = 0;
    other._isEmpty = true;
    return *this;
}

Style::~Style() {
    if (_rareHandle != 0) {
        styleRarePool().release(_rareHandle);
        _rareHandle = 0;
    }
}

Style Style::cloneMutated() const {
    Style next = *this;
    next._isEmpty = false;
    return next;
}

const Style::RareData* Style::rareData() const {
    return _rareHandle != 0 ? styleRarePool().get(_rareHandle) : nullptr;
}

Style::RareData& Style::mutableRare() {
    if (_rareHandle == 0) {
        _rareHandle = styleRarePool().create(RareData{});
        return *styleRarePool().getMutableIfUnique(_rareHandle);
    }
    if (RareData* unique = styleRarePool().getMutableIfUnique(_rareHandle)) {
        return *unique;
    }
    const RareData* existing = styleRarePool().get(_rareHandle);
    const uint32_t nextHandle = styleRarePool().create(existing != nullptr ? RareData(*existing) : RareData{});
    styleRarePool().release(_rareHandle);
    _rareHandle = nextHandle;
    return *styleRarePool().getMutableIfUnique(_rareHandle);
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
    Style next = cloneMutated();
    next._width = value;
    return next;
}

Style Style::height(const Length& value) const {
    Style next = cloneMutated();
    next._height = value;
    return next;
}

Style Style::size(const Length& uniform) const {
    return size(uniform, uniform);
}

Style Style::size(const Length& widthValue, const Length& heightValue) const {
    Style next = cloneMutated();
    next._width = widthValue;
    next._height = heightValue;
    return next;
}

Style Style::boxSizing(BoxSizing mode) const {
    Style next = cloneMutated();
    next.mutableRare().boxSizing = mode;
    return next;
}

Style Style::zoom(float factor) const {
    Style next = cloneMutated();
    next.mutableRare().zoomFactor = std::max(0.05f, factor);
    return next;
}

Style Style::minWidth(const Length& value) const {
    Style next = cloneMutated();
    next._minWidth = value;
    return next;
}

Style Style::maxWidth(const Length& value) const {
    Style next = cloneMutated();
    next._maxWidth = value;
    return next;
}

Style Style::minHeight(const Length& value) const {
    Style next = cloneMutated();
    next._minHeight = value;
    return next;
}

Style Style::maxHeight(const Length& value) const {
    Style next = cloneMutated();
    next._maxHeight = value;
    return next;
}

Style Style::aspectRatio(float ratio) const {
    Style next = cloneMutated();
    next.mutableRare().aspectRatio = ratio;
    return next;
}

Style Style::objectFit(ObjectFit fitMode) const {
    Style next = cloneMutated();
    next.mutableRare().objectFit = fitMode;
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
    Style next = cloneMutated();
    next._paddingTop = topVal;
    next._paddingRight = rightVal;
    next._paddingBottom = bottomVal;
    next._paddingLeft = leftVal;
    return next;
}

Style Style::paddingInline(const Length& horizontal) const {
    Style next = cloneMutated();
    next._paddingLeft = horizontal;
    next._paddingRight = horizontal;
    return next;
}

Style Style::paddingTop(const Length& value) const {
    Style next = cloneMutated();
    next._paddingTop = value;
    return next;
}

Style Style::paddingRight(const Length& value) const {
    Style next = cloneMutated();
    next._paddingRight = value;
    return next;
}

Style Style::paddingBottom(const Length& value) const {
    Style next = cloneMutated();
    next._paddingBottom = value;
    return next;
}

Style Style::paddingLeft(const Length& value) const {
    Style next = cloneMutated();
    next._paddingLeft = value;
    return next;
}

Style Style::paddingBlock(const Length& vertical) const {
    Style next = cloneMutated();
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
    Style next = cloneMutated();
    next._marginTop = topVal;
    next._marginRight = rightVal;
    next._marginBottom = bottomVal;
    next._marginLeft = leftVal;
    return next;
}

Style Style::marginInline(const Length& horizontal) const {
    Style next = cloneMutated();
    next._marginLeft = horizontal;
    next._marginRight = horizontal;
    return next;
}

Style Style::marginTop(const Length& value) const {
    Style next = cloneMutated();
    next._marginTop = value;
    return next;
}

Style Style::marginRight(const Length& value) const {
    Style next = cloneMutated();
    next._marginRight = value;
    return next;
}

Style Style::marginBottom(const Length& value) const {
    Style next = cloneMutated();
    next._marginBottom = value;
    return next;
}

Style Style::marginLeft(const Length& value) const {
    Style next = cloneMutated();
    next._marginLeft = value;
    return next;
}

Style Style::marginBlock(const Length& vertical) const {
    Style next = cloneMutated();
    next._marginTop = vertical;
    next._marginBottom = vertical;
    return next;
}

Style Style::border(const Length& widthValue, const ColorSpec& borderColorValue) const {
    Style next = cloneMutated();
    next._borderWidth = widthValue;
    next._borderColor = borderColorValue;
    if (next._rareHandle != 0) {
        RareData& r = next.mutableRare();
        r.borderTopWidth = Length();
        r.borderRightWidth = Length();
        r.borderBottomWidth = Length();
        r.borderLeftWidth = Length();
    }
    return next;
}

Style Style::borderWidth(const Length& widthValue) const {
    Style next = cloneMutated();
    next._borderWidth = widthValue;
    if (next._rareHandle != 0) {
        RareData& r = next.mutableRare();
        r.borderTopWidth = Length();
        r.borderRightWidth = Length();
        r.borderBottomWidth = Length();
        r.borderLeftWidth = Length();
    }
    return next;
}

Style Style::borderColor(const ColorSpec& colorValue) const {
    Style next = cloneMutated();
    next._borderColor = colorValue;
    return next;
}

Style Style::borderStyle(BorderStyle styleValue) const {
    Style next = cloneMutated();
    next._borderStyle = styleValue;
    return next;
}

Style Style::borderTop(const Length& widthValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderTopWidth = widthValue;
    return next;
}

Style Style::borderTop(const Length& widthValue, const ColorSpec& borderColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderTopWidth = widthValue;
    next._borderColor = borderColorValue;
    return next;
}

Style Style::borderRight(const Length& widthValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderRightWidth = widthValue;
    return next;
}

Style Style::borderRight(const Length& widthValue, const ColorSpec& borderColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderRightWidth = widthValue;
    next._borderColor = borderColorValue;
    return next;
}

Style Style::borderBottom(const Length& widthValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderBottomWidth = widthValue;
    return next;
}

Style Style::borderBottom(const Length& widthValue, const ColorSpec& borderColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderBottomWidth = widthValue;
    next._borderColor = borderColorValue;
    return next;
}

Style Style::borderLeft(const Length& widthValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderLeftWidth = widthValue;
    return next;
}

Style Style::borderLeft(const Length& widthValue, const ColorSpec& borderColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().borderLeftWidth = widthValue;
    next._borderColor = borderColorValue;
    return next;
}

Style Style::outline(const Length& widthValue, const ColorSpec& outlineColorValue) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.outlineWidth = widthValue;
    r.outlineColor = outlineColorValue;
    return next;
}

Style Style::outlineOffset(const Length& offsetValue) const {
    Style next = cloneMutated();
    next.mutableRare().outlineOffset = offsetValue;
    return next;
}

Style Style::ring(
    const Length& widthValue,
    const ColorSpec& ringColorValue,
    const Length& offsetValue) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.outlineWidth = widthValue;
    r.outlineColor = ringColorValue;
    r.outlineOffset = offsetValue;
    return next;
}

Style Style::insetRing(const Length& widthValue, const ColorSpec& ringColorValue) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.insetRingWidth = widthValue;
    r.insetRingColor = ringColorValue;
    return next;
}

Style Style::background(const BrushSpec& brushValue) const {
    Style next = cloneMutated();
    next._background = brushValue;
    return next;
}

Style Style::backgroundImage(
    TextureId textureId,
    ObjectFit fit,
    const ColorSpec& tint) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.backgroundImageTexture = textureId;
    r.backgroundImagePath.reset();
    r.backgroundImageFit = fit;
    r.backgroundImageTint = tint;
    return next;
}

Style Style::backgroundImage(
    std::string_view filePath,
    ObjectFit fit,
    const ColorSpec& tint) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.backgroundImagePath = internStyleString(filePath);
    r.backgroundImageTexture.reset();
    r.backgroundImageFit = fit;
    r.backgroundImageTint = tint;
    return next;
}

Style Style::nineSlice(
    TextureId textureId,
    float uniformInset,
    const Vec2& textureSize,
    const ColorSpec& tint) const {
    return nineSlice(
        textureId,
        uniformInset,
        uniformInset,
        uniformInset,
        uniformInset,
        textureSize,
        tint);
}

Style Style::nineSlice(
    TextureId textureId,
    float topInset,
    float rightInset,
    float bottomInset,
    float leftInset,
    const Vec2& textureSize,
    const ColorSpec& tint) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.nineSliceTexture = textureId;
    r.nineSliceTop = std::max(0.0f, topInset);
    r.nineSliceRight = std::max(0.0f, rightInset);
    r.nineSliceBottom = std::max(0.0f, bottomInset);
    r.nineSliceLeft = std::max(0.0f, leftInset);
    if (textureSize.x > 0.0f && textureSize.y > 0.0f) {
        r.nineSliceTextureSize = textureSize;
    }
    r.nineSliceTint = tint;
    return next;
}

Style Style::color(const ColorSpec& textColorValue) const {
    Style next = cloneMutated();
    next._textColor = textColorValue;
    return next;
}

Style Style::accentColor(const ColorSpec& accentColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().accentColor = accentColorValue;
    return next;
}

Style Style::caretColor(const ColorSpec& caretColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().caretColor = caretColorValue;
    return next;
}

Style Style::selectionColor(const ColorSpec& selectionColorValue) const {
    Style next = cloneMutated();
    next.mutableRare().selectionColor = selectionColorValue;
    return next;
}

Style Style::opacity(float value) const {
    Style next = cloneMutated();
    next._opacity = value;
    return next;
}

Style Style::flex(FlexDirection direction) const {
    Style next = cloneMutated();
    next._display = DisplayMode::Flex;
    next._flexDirection = direction;
    return next;
}

Style Style::flexDirection(FlexDirection direction) const {
    return flex(direction);
}

Style Style::gap(const Length& value) const {
    Style next = cloneMutated();
    next._rowGap = value;
    next._columnGap = value;
    return next;
}

Style Style::rowGap(const Length& value) const {
    Style next = cloneMutated();
    next._rowGap = value;
    return next;
}

Style Style::columnGap(const Length& value) const {
    Style next = cloneMutated();
    next._columnGap = value;
    return next;
}

Style Style::justify(JustifyContent value) const {
    Style next = cloneMutated();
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
    Style next = cloneMutated();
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
    Style next = cloneMutated();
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

Style Style::placeItems(AlignMode value) const {
    return align(value).justify(value);
}

Style Style::placeContent(JustifyContent value) const {
    return justify(value).align(value);
}

Style Style::grow(float value) const {
    Style next = cloneMutated();
    next._flexGrow = value;
    return next;
}

Style Style::shrink(float value) const {
    Style next = cloneMutated();
    next._flexShrink = value;
    return next;
}

Style Style::flexBasis(const Length& value) const {
    Style next = cloneMutated();
    next.mutableRare().flexBasis = value;
    return next;
}

Style Style::flexAuto() const {
    return grow(1.0f).shrink(1.0f).flexBasis(Auto);
}

Style Style::flexNone() const {
    return grow(0.0f).shrink(0.0f).flexBasis(Auto);
}

Style Style::justifySelf(AlignMode value) const {
    Style next = cloneMutated();
    next.mutableRare().justifySelf = value;
    return next;
}

Style Style::justifySelf(JustifyContent value) const {
    AlignMode mapped = AlignMode::Start;
    if (value == JustifyContent::Center) {
        mapped = AlignMode::Center;
    } else if (value == JustifyContent::End) {
        mapped = AlignMode::End;
    }
    return justifySelf(mapped);
}

Style Style::placeSelf(AlignMode value) const {
    return alignSelf(value).justifySelf(value);
}

Style Style::placeSelf(JustifyContent value) const {
    return alignSelf(value).justifySelf(value);
}

Style Style::order(int orderValue) const {
    Style next = cloneMutated();
    next.mutableRare().order = orderValue;
    return next;
}

Style Style::wrap(bool enabled) const {
    Style next = cloneMutated();
    next._flexWrap = enabled;
    return next;
}

Style Style::divide(const Length& widthValue, const ColorSpec& dividerColor) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.divideWidth = widthValue;
    r.divideColor = dividerColor;
    return next;
}

Style Style::grid(const GridTemplate& columns) const {
    Style next = cloneMutated();
    next._display = DisplayMode::Grid;
    next.mutableRare().gridColumns = columns;
    return next;
}

Style Style::grid(SubgridTag) const {
    Style next = cloneMutated();
    next._display = DisplayMode::Grid;
    GridTemplate templ;
    templ.subgrid = true;
    next.mutableRare().gridColumns = templ;
    return next;
}

Style Style::gridRows(const GridTemplate& rows) const {
    Style next = cloneMutated();
    next._display = DisplayMode::Grid;
    next.mutableRare().gridRows = rows;
    return next;
}

Style Style::gridAutoFlowDense(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().gridAutoFlowDense = enabled;
    return next;
}

Style Style::gridGap(const Length& value) const {
    return gap(value);
}

Style Style::column(int startLine, int endLine) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.columnStart = startLine;
    r.columnEnd = endLine;
    return next;
}

Style Style::row(int startLine, int endLine) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.rowStart = startLine;
    r.rowEnd = endLine;
    return next;
}

Style Style::colSpan(int spanCount) const {
    Style next = cloneMutated();
    next.mutableRare().columnSpan = std::max(1, spanCount);
    return next;
}

Style Style::rowSpan(int spanCount) const {
    Style next = cloneMutated();
    next.mutableRare().rowSpan = std::max(1, spanCount);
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
    Style next = cloneMutated();
    next._radiusTopLeft = topLeft;
    next._radiusTopRight = topRight;
    next._radiusBottomRight = bottomRight;
    next._radiusBottomLeft = bottomLeft;
    return next;
}

Style Style::radiusTop(const Length& value) const {
    Style next = cloneMutated();
    next._radiusTopLeft = value;
    next._radiusTopRight = value;
    return next;
}

Style Style::radiusBottom(const Length& value) const {
    Style next = cloneMutated();
    next._radiusBottomLeft = value;
    next._radiusBottomRight = value;
    return next;
}

Style Style::radiusLeft(const Length& value) const {
    Style next = cloneMutated();
    next._radiusTopLeft = value;
    next._radiusBottomLeft = value;
    return next;
}

Style Style::radiusRight(const Length& value) const {
    Style next = cloneMutated();
    next._radiusTopRight = value;
    next._radiusBottomRight = value;
    return next;
}

Style Style::radiusTopLeft(const Length& value) const {
    Style next = cloneMutated();
    next._radiusTopLeft = value;
    return next;
}

Style Style::radiusTopRight(const Length& value) const {
    Style next = cloneMutated();
    next._radiusTopRight = value;
    return next;
}

Style Style::radiusBottomRight(const Length& value) const {
    Style next = cloneMutated();
    next._radiusBottomRight = value;
    return next;
}

Style Style::radiusBottomLeft(const Length& value) const {
    Style next = cloneMutated();
    next._radiusBottomLeft = value;
    return next;
}

Style Style::roundedFull() const {
    return radius(Length::px(9999.0f));
}

Style Style::squircle(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().squircle = enabled;
    return next;
}

Style Style::clipPath(ClipShape shape) const {
    Style next = cloneMutated();
    next.mutableRare().clipShape = shape;
    return next;
}

Style Style::clipCircle() const {
    return clipPath(ClipShape::Circle);
}

Style Style::maskFade(float topPixels, float bottomPixels) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.maskFadeTop = std::max(0.0f, topPixels);
    r.maskFadeBottom = std::max(0.0f, bottomPixels);
    return next;
}

Style Style::shadow(
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor,
    float spreadRadius) const {
    Style next = cloneMutated();
    next.mutableRare().outerShadow = ShadowSpec{offsetX, offsetY, blurRadius, spreadRadius, shadowColor, false};
    return next;
}

Style Style::shadow(
    InsetTag,
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor,
    float spreadRadius) const {
    Style next = cloneMutated();
    next.mutableRare().insetShadow = ShadowSpec{offsetX, offsetY, blurRadius, spreadRadius, shadowColor, true};
    return next;
}

Style Style::shadowLayer(
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor,
    float spreadRadius) const {
    Style next = cloneMutated();
    next.mutableRare().secondaryShadow = ShadowSpec{offsetX, offsetY, blurRadius, spreadRadius, shadowColor, false};
    return next;
}

Style Style::textShadow(
    float offsetX,
    float offsetY,
    float blurRadius,
    const ColorSpec& shadowColor) const {
    Style next = cloneMutated();
    next.mutableRare().textShadow = ShadowSpec{offsetX, offsetY, blurRadius, 0.0f, shadowColor, false};
    return next;
}

Style Style::backdropBlur(float radiusPixels) const {
    Style next = cloneMutated();
    next.mutableRare().backdropBlur = radiusPixels;
    return next;
}

Style Style::blur(float radiusPixels) const {
    Style next = cloneMutated();
    next.mutableRare().blur = radiusPixels;
    return next;
}

Style Style::brightness(float factor) const {
    Style next = cloneMutated();
    next.mutableRare().brightness = factor;
    return next;
}

Style Style::grayscale(float amount) const {
    Style next = cloneMutated();
    next.mutableRare().grayscale = amount;
    return next;
}

Style Style::saturate(float factor) const {
    Style next = cloneMutated();
    next.mutableRare().saturate = factor;
    return next;
}

Style Style::contrast(float factor) const {
    Style next = cloneMutated();
    next.mutableRare().contrast = factor;
    return next;
}

Style Style::hueRotate(float degrees) const {
    Style next = cloneMutated();
    next.mutableRare().hueRotateDegrees = degrees;
    return next;
}

Style Style::sepia(float amount) const {
    Style next = cloneMutated();
    next.mutableRare().sepia = amount;
    return next;
}

Style Style::invert(float amount) const {
    Style next = cloneMutated();
    next.mutableRare().invert = amount;
    return next;
}

Style Style::blendMode(BlendMode mode) const {
    Style next = cloneMutated();
    next.mutableRare().blendMode = mode;
    return next;
}

Style Style::font(std::string_view familyName) const {
    Style next = cloneMutated();
    next.mutableRare().fontFamily = internStyleString(familyName);
    return next;
}

Style Style::fontSize(const Length& sizeValue) const {
    Style next = cloneMutated();
    next._fontSize = sizeValue;
    return next;
}

Style Style::fontWeight(int weightValue) const {
    Style next = cloneMutated();
    next._fontWeight = weightValue;
    return next;
}

Style Style::fontStyle(FontStyle styleValue) const {
    Style next = cloneMutated();
    next.mutableRare().fontStyle = styleValue;
    return next;
}

Style Style::lineHeight(float multiplier) const {
    Style next = cloneMutated();
    next._lineHeight = multiplier;
    return next;
}

Style Style::letterSpacing(const Length& spacingValue) const {
    Style next = cloneMutated();
    next._letterSpacing = spacingValue;
    return next;
}

Style Style::textAlign(TextAlign alignment) const {
    Style next = cloneMutated();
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

Style Style::textDecoration(TextDecoration decoration) const {
    Style next = cloneMutated();
    next._textDecoration = decoration;
    return next;
}

Style Style::textDecorationColor(const ColorSpec& colorValue) const {
    Style next = cloneMutated();
    next.mutableRare().textDecorationColor = colorValue;
    return next;
}

Style Style::textDecorationStyle(TextDecorationStyle styleValue) const {
    Style next = cloneMutated();
    next.mutableRare().textDecorationStyle = styleValue;
    return next;
}

Style Style::underlineOffset(float pixels) const {
    Style next = cloneMutated();
    next.mutableRare().underlineOffset = pixels;
    return next;
}

Style Style::decorationThickness(float pixels) const {
    Style next = cloneMutated();
    next.mutableRare().decorationThickness = pixels;
    return next;
}

Style Style::textIndent(const Length& indentValue) const {
    Style next = cloneMutated();
    next.mutableRare().textIndent = indentValue;
    return next;
}

Style Style::wordSpacing(const Length& spacingValue) const {
    Style next = cloneMutated();
    next.mutableRare().wordSpacing = spacingValue;
    return next;
}

Style Style::textBoxTrim(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().textBoxTrim = enabled;
    return next;
}

Style Style::textTransform(TextTransform transform) const {
    Style next = cloneMutated();
    next.mutableRare().textTransform = transform;
    return next;
}

Style Style::tabularNums(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().tabularNums = enabled;
    return next;
}

Style Style::ligatures(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().ligatures = enabled;
    return next;
}

Style Style::kerning(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().kerning = enabled;
    return next;
}

Style Style::whiteSpace(WhiteSpace mode) const {
    Style next = cloneMutated();
    next.mutableRare().whiteSpace = mode;
    return next;
}

Style Style::textGradient(const BrushSpec& gradient) const {
    Style next = cloneMutated();
    next.mutableRare().textGradient = gradient;
    return next;
}

Style Style::ellipsis(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().ellipsis = enabled;
    return next;
}

Style Style::lineClamp(int maxLines) const {
    Style next = cloneMutated();
    next.mutableRare().lineClamp = maxLines;
    return next;
}

Style Style::textBalance(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().textBalance = enabled;
    return next;
}

Style Style::textWrap(bool enabled) const {
    Style next = cloneMutated();
    next._textWrap = enabled;
    return next;
}

Style Style::hover(const Style& stateStyle) const {
    Style next = cloneMutated();
    next.mutableRare().hoverStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::active(const Style& stateStyle) const {
    Style next = cloneMutated();
    next.mutableRare().activeStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::focus(const Style& stateStyle) const {
    Style next = cloneMutated();
    next.mutableRare().focusStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::focusVisible(const Style& stateStyle) const {
    Style next = cloneMutated();
    next.mutableRare().focusVisibleStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::disabled(const Style& stateStyle) const {
    Style next = cloneMutated();
    next.mutableRare().disabledStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::checked(const Style& stateStyle) const {
    Style next = cloneMutated();
    next.mutableRare().checkedStyle = std::make_shared<Style>(stateStyle);
    return next;
}

Style Style::startingStyle(const Style& initialStyle) const {
    Style next = cloneMutated();
    next.mutableRare().startingStyle = std::make_shared<Style>(initialStyle);
    return next;
}

Style Style::when(const StyleCondition& condition, const Style& matchingStyle) const {
    Style next = cloneMutated();
    next.mutableRare().conditionalRules.push_back(
        ConditionalRule{condition, std::make_shared<Style>(matchingStyle)});
    return next;
}

Style Style::ifTrue(bool condition, const Style& matchingStyle) const {
    return condition ? mergedWith(matchingStyle) : *this;
}

Style Style::ifTrue(bool condition, const Style& whenTrue, const Style& whenFalse) const {
    return mergedWith(condition ? whenTrue : whenFalse);
}

Style Style::child(WidgetType targetWidget, const Style& nestedStyle) const {
    Style next = cloneMutated();
    next.mutableRare().childRules.push_back(ChildRule{targetWidget, std::make_shared<Style>(nestedStyle)});
    return next;
}

Style Style::translate(const Length& dx, const Length& dy) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.translateX = dx;
    r.translateY = dy;
    return next;
}

Style Style::translateX(const Length& dx) const {
    Style next = cloneMutated();
    next.mutableRare().translateX = dx;
    return next;
}

Style Style::translateY(const Length& dy) const {
    Style next = cloneMutated();
    next.mutableRare().translateY = dy;
    return next;
}

Style Style::scale(float uniformFactor) const {
    return scale(uniformFactor, uniformFactor);
}

Style Style::scale(float scaleXVal, float scaleYVal) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.scale = Vec2(scaleXVal, scaleYVal);
    r.scaleX = scaleXVal;
    r.scaleY = scaleYVal;
    return next;
}

Style Style::scaleX(float factor) const {
    Style next = cloneMutated();
    next.mutableRare().scaleX = factor;
    return next;
}

Style Style::scaleY(float factor) const {
    Style next = cloneMutated();
    next.mutableRare().scaleY = factor;
    return next;
}

Style Style::rotate(float angleDegrees) const {
    Style next = cloneMutated();
    next.mutableRare().rotateDegrees = angleDegrees;
    return next;
}

Style Style::rotateX(float angleDegrees) const {
    Style next = cloneMutated();
    next.mutableRare().rotateXDegrees = angleDegrees;
    return next;
}

Style Style::rotateY(float angleDegrees) const {
    Style next = cloneMutated();
    next.mutableRare().rotateYDegrees = angleDegrees;
    return next;
}

Style Style::skew(float degX, float degY) const {
    Style next = cloneMutated();
    next.mutableRare().skewDegrees = Vec2(degX, degY);
    return next;
}

Style Style::perspective(float distancePixels) const {
    Style next = cloneMutated();
    next.mutableRare().perspective = std::max(0.0f, distancePixels);
    return next;
}

Style Style::origin(AlignMode transformOrigin) const {
    Style next = cloneMutated();
    next.mutableRare().transformOrigin = transformOrigin;
    return next;
}

Style Style::transition(float durationSeconds, const EasingCurve& curve) const {
    return transition(TransitionProperty::All, durationSeconds, curve);
}

Style Style::transition(
    TransitionProperty property,
    float durationSeconds,
    const EasingCurve& curve) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    const float delay = r.transitionDelaySeconds.value_or(0.0f);
    r.transitions.push_back(TransitionSpec{property, durationSeconds, curve, delay});
    return next;
}

Style Style::transitionDelay(float delaySeconds) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    const float safeDelay = std::max(0.0f, delaySeconds);
    r.transitionDelaySeconds = safeDelay;
    for (TransitionSpec& spec : r.transitions) {
        spec.delaySeconds = safeDelay;
    }
    return next;
}

Style Style::stagger(float delayPerSiblingSeconds) const {
    Style next = cloneMutated();
    next.mutableRare().staggerSeconds = std::max(0.0f, delayPerSiblingSeconds);
    return next;
}

Style Style::layoutTransition(float durationSeconds, const EasingCurve& curve) const {
    Style next = cloneMutated();
    next.mutableRare().layoutTransition = LayoutTransitionSpec{std::max(0.0f, durationSeconds), curve};
    return next;
}

Style Style::viewTransition(std::string_view groupName) const {
    Style next = cloneMutated();
    next.mutableRare().viewTransitionName = internStyleString(groupName);
    return next;
}

Style Style::animation(
    const Keyframes& keyframesValue,
    float durationSeconds,
    int iterationCount,
    const EasingCurve& curve) const {
    Style next = cloneMutated();
    next.mutableRare().animation = AnimationSpec{
        std::make_shared<Keyframes>(keyframesValue),
        durationSeconds,
        iterationCount,
        curve,
        false,
        0.0f
    };
    return next;
}

Style Style::animationDelay(float delaySeconds) const {
    Style next = cloneMutated();
    next.mutableRare().animationDelaySeconds = std::max(0.0f, delaySeconds);
    return next;
}

Style Style::animationDirection(AnimationDirection direction) const {
    Style next = cloneMutated();
    next.mutableRare().animationDirection = direction;
    return next;
}

Style Style::animationFillMode(AnimationFillMode fillMode) const {
    Style next = cloneMutated();
    next.mutableRare().animationFillMode = fillMode;
    return next;
}

Style Style::scrollDriven(const Keyframes& keyframesValue, float maxScrollRange) const {
    Style next = cloneMutated();
    next.mutableRare().animation = AnimationSpec{
        std::make_shared<Keyframes>(keyframesValue),
        1.0f,
        1,
        EasingCurve(EasingKind::Linear),
        true,
        std::max(0.0f, maxScrollRange)
    };
    return next;
}

Style Style::cursor(CursorKind cursorValue) const {
    Style next = cloneMutated();
    next._cursor = cursorValue;
    return next;
}

Style Style::overflow(OverflowMode overflowValue) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.overflow = overflowValue;
    r.overflowX = overflowValue;
    r.overflowY = overflowValue;
    return next;
}

Style Style::overflowX(OverflowMode overflowValue) const {
    Style next = cloneMutated();
    next.mutableRare().overflowX = overflowValue;
    return next;
}

Style Style::overflowY(OverflowMode overflowValue) const {
    Style next = cloneMutated();
    next.mutableRare().overflowY = overflowValue;
    return next;
}

Style Style::smoothScroll(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().smoothScroll = enabled;
    return next;
}

Style Style::scrollSnap(ScrollSnapType snapType) const {
    Style next = cloneMutated();
    next.mutableRare().scrollSnap = snapType;
    return next;
}

Style Style::scrollSnapAlign(AlignMode alignMode) const {
    Style next = cloneMutated();
    next.mutableRare().scrollSnapAlign = alignMode;
    return next;
}

Style Style::scrollMargin(const Length& marginValue) const {
    Style next = cloneMutated();
    next.mutableRare().scrollMargin = marginValue;
    return next;
}

Style Style::scrollPadding(const Length& paddingValue) const {
    Style next = cloneMutated();
    next.mutableRare().scrollPadding = paddingValue;
    return next;
}

Style Style::overscrollContain(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().overscrollContain = enabled;
    return next;
}

Style Style::scrollbarWidth(float pixels) const {
    Style next = cloneMutated();
    next.mutableRare().scrollbarWidth = std::max(0.0f, pixels);
    return next;
}

Style Style::scrollbarColor(const ColorSpec& thumbColor) const {
    Style next = cloneMutated();
    next.mutableRare().scrollbarColor = thumbColor;
    return next;
}

Style Style::scrollbarGutterStable(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().scrollbarGutterStable = enabled;
    return next;
}

Style Style::pointerEvents(bool enabled) const {
    Style next = cloneMutated();
    next._pointerEvents = enabled;
    return next;
}

Style Style::userSelect(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().userSelect = enabled;
    return next;
}

Style Style::zIndex(int layerIndex) const {
    Style next = cloneMutated();
    next._zIndex = layerIndex;
    return next;
}

Style Style::position(PositionMode mode) const {
    Style next = cloneMutated();
    next._positionMode = mode;
    return next;
}

Style Style::sticky() const {
    return position(PositionMode::Sticky);
}

Style Style::top(const Length& value) const {
    Style next = cloneMutated();
    next._top = value;
    return next;
}

Style Style::right(const Length& value) const {
    Style next = cloneMutated();
    next._right = value;
    return next;
}

Style Style::bottom(const Length& value) const {
    Style next = cloneMutated();
    next._bottom = value;
    return next;
}

Style Style::left(const Length& value) const {
    Style next = cloneMutated();
    next._left = value;
    return next;
}

Style Style::inset(const Length& value) const {
    Style next = cloneMutated();
    next._top = value;
    next._right = value;
    next._bottom = value;
    next._left = value;
    return next;
}

Style Style::insetInline(const Length& horizontal) const {
    Style next = cloneMutated();
    next._left = horizontal;
    next._right = horizontal;
    return next;
}

Style Style::insetBlock(const Length& vertical) const {
    Style next = cloneMutated();
    next._top = vertical;
    next._bottom = vertical;
    return next;
}

Style Style::anchorName(std::string_view name) const {
    Style next = cloneMutated();
    next.mutableRare().anchorName = internStyleString(name);
    return next;
}

Style Style::positionAnchor(std::string_view anchorNameValue) const {
    Style next = cloneMutated();
    next.mutableRare().positionAnchor = internStyleString(anchorNameValue);
    return next;
}

Style Style::positionArea(AlignMode vertical, AlignMode horizontal) const {
    Style next = cloneMutated();
    RareData& r = next.mutableRare();
    r.positionAreaY = vertical;
    r.positionAreaX = horizontal;
    return next;
}

Style Style::centerInParent() const {
    return position(PositionMode::Absolute).alignSelf(AlignMode::Center).justifySelf(AlignMode::Center);
}

Style Style::anchorInParent(AlignMode vertical, AlignMode horizontal) const {
    return position(PositionMode::Absolute).alignSelf(vertical).justifySelf(horizontal);
}

Style Style::visible(bool isVisibleValue) const {
    Style next = cloneMutated();
    next._visible = isVisibleValue;
    return next;
}

Style Style::visibility(VisibilityMode mode) const {
    Style next = cloneMutated();
    next.mutableRare().visibilityMode = mode;
    return next;
}

Style Style::windowDragRegion(bool enabled) const {
    Style next = cloneMutated();
    next.mutableRare().windowDragRegion = enabled;
    return next;
}

Style Style::mergedWith(const Style& overrideStyle) const {
    if (overrideStyle._isEmpty) {
        return *this;
    }
    if (_isEmpty) {
        return overrideStyle;
    }
    Style out = *this;
    out.applyOverridesFrom(overrideStyle);
    return out;
}

void Style::applyOverridesFrom(const Style& overrideStyle) {
    if (overrideStyle._isEmpty) {
        return;
    }
    if (_isEmpty) {
        *this = overrideStyle;
        return;
    }
    Style& out = *this;
    out._isEmpty = false;

    mergeLength(out._width, overrideStyle._width);
    mergeLength(out._height, overrideStyle._height);
    mergeLength(out._minWidth, overrideStyle._minWidth);
    mergeLength(out._maxWidth, overrideStyle._maxWidth);
    mergeLength(out._minHeight, overrideStyle._minHeight);
    mergeLength(out._maxHeight, overrideStyle._maxHeight);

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
    mergeOptional(out._borderStyle, overrideStyle._borderStyle);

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

    mergeLength(out._radiusTopLeft, overrideStyle._radiusTopLeft);
    mergeLength(out._radiusTopRight, overrideStyle._radiusTopRight);
    mergeLength(out._radiusBottomRight, overrideStyle._radiusBottomRight);
    mergeLength(out._radiusBottomLeft, overrideStyle._radiusBottomLeft);

    mergeLength(out._fontSize, overrideStyle._fontSize);
    mergeOptional(out._fontWeight, overrideStyle._fontWeight);
    mergeOptional(out._lineHeight, overrideStyle._lineHeight);
    mergeLength(out._letterSpacing, overrideStyle._letterSpacing);
    mergeOptional(out._textAlign, overrideStyle._textAlign);
    mergeOptional(out._textDecoration, overrideStyle._textDecoration);
    mergeOptional(out._textWrap, overrideStyle._textWrap);

    mergeOptional(out._cursor, overrideStyle._cursor);
    mergeOptional(out._pointerEvents, overrideStyle._pointerEvents);
    mergeOptional(out._zIndex, overrideStyle._zIndex);
    mergeOptional(out._positionMode, overrideStyle._positionMode);
    mergeLength(out._top, overrideStyle._top);
    mergeLength(out._right, overrideStyle._right);
    mergeLength(out._bottom, overrideStyle._bottom);
    mergeLength(out._left, overrideStyle._left);
    mergeOptional(out._visible, overrideStyle._visible);

    if (const RareData* ovRare = overrideStyle.rareData()) {
        if (out._rareHandle == 0) {
            styleRarePool().retain(overrideStyle._rareHandle);
            out._rareHandle = overrideStyle._rareHandle;
        } else {
            mergeRareData(out.mutableRare(), *ovRare);
        }
    }
}

Style Style::childStyleFor(WidgetType targetWidget) const {
    Style accumulated;
    const RareData* r = rareData();
    if (r == nullptr) {
        return accumulated;
    }
    for (const ChildRule& rule : r->childRules) {
        if (rule.childStyle != nullptr &&
            (rule.widgetType == WidgetType::Any || rule.widgetType == targetWidget)) {
            accumulated.applyOverridesFrom(*rule.childStyle);
        }
    }
    return accumulated;
}

bool Style::hasChildRules() const {
    const RareData* r = rareData();
    return r != nullptr && !r->childRules.empty();
}

bool Style::hasConditionalRules() const {
    const RareData* r = rareData();
    return r != nullptr && !r->conditionalRules.empty();
}

bool Style::hasHoverRules() const {
    const RareData* r = rareData();
    return r != nullptr && (r->hoverStyle != nullptr || !r->conditionalRules.empty());
}

bool Style::hasExplicitUserSelect() const {
    const RareData* r = rareData();
    return r != nullptr && r->userSelect.value_or(false);
}

bool Style::isEmpty() const {
    return _isEmpty;
}

const std::vector<Style::TransitionSpec>& Style::transitions() const {
    if (const RareData* r = rareData()) {
        return r->transitions;
    }
    static const std::vector<TransitionSpec> empty;
    return empty;
}
}
