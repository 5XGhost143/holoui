#include "Layout/LayoutEngine.h"

#include "Text/TextLayout.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace holo {
namespace {
float clampDimension(float value, float minVal, const std::optional<float>& maxVal) {
    float result = std::max(minVal, value);
    if (maxVal.has_value()) {
        result = std::max(minVal, std::min(result, *maxVal));
    }
    return result;
}

float horizontalFrameThickness(const ComputedStyle& style) {
    return style.padding.horizontal() + style.borderWidth * 2.0f;
}

float verticalFrameThickness(const ComputedStyle& style) {
    return style.padding.vertical() + style.borderWidth * 2.0f;
}

Rect computeContentBoxFromBorderBox(const Rect& borderBox, const ComputedStyle& style) {
    const float insetLeft = style.borderWidth + style.padding.left;
    const float insetTop = style.borderWidth + style.padding.top;
    const float insetRight = style.borderWidth + style.padding.right;
    const float insetBottom = style.borderWidth + style.padding.bottom;
    return Rect(
        borderBox.x + insetLeft,
        borderBox.y + insetTop,
        std::max(0.0f, borderBox.width - insetLeft - insetRight),
        std::max(0.0f, borderBox.height - insetTop - insetBottom));
}

bool measuresMatch(const TextStyle& a, const TextStyle& b) {
    return a.fontSize == b.fontSize &&
        a.fontWeight == b.fontWeight &&
        a.lineHeightMultiplier == b.lineHeightMultiplier &&
        a.letterSpacing == b.letterSpacing &&
        a.wrap == b.wrap &&
        a.ellipsis == b.ellipsis &&
        a.lineClamp == b.lineClamp &&
        a.balance == b.balance &&
        a.fontFamily == b.fontFamily;
}
}

const Style& LayoutEngine::effectiveDeclaration(NodeId id) {
    const size_t index = static_cast<size_t>(id);
    if (_hasEffectiveStyle[index] != 0) {
        return _effectiveStyles[index];
    }

    const LayoutNode& current = _nodes[index];
    Style combined = current.defaultStyle;

    std::vector<NodeId> ancestors;
    NodeId cursor = current.parent;
    while (cursor != kInvalidNode) {
        ancestors.push_back(cursor);
        cursor = _nodes[static_cast<size_t>(cursor)].parent;
    }

    for (auto it = ancestors.rbegin(); it != ancestors.rend(); ++it) {
        const LayoutNode& ancestor = _nodes[static_cast<size_t>(*it)];
        if (!ancestor.defaultStyle._childRules.empty()) {
            combined = combined.mergedWith(ancestor.defaultStyle.childStyleFor(current.widgetType));
        }
        if (!ancestor.declaredStyle._childRules.empty()) {
            combined = combined.mergedWith(ancestor.declaredStyle.childStyleFor(current.widgetType));
        }
    }

    _effectiveStyles[index] = combined.mergedWith(current.declaredStyle);
    _hasEffectiveStyle[index] = 1;
    return _effectiveStyles[index];
}

Vec2 LayoutEngine::measureText(NodeId id, float maxWidth, const SolveEnv& env) {
    const LayoutNode& current = _nodes[static_cast<size_t>(id)];
    TextMeasureEntry& entry = _textMeasures[static_cast<size_t>(id)];
    const TextStyle style = current.computed.toTextStyle();
    if (entry.isValid && entry.maxWidth == maxWidth && measuresMatch(entry.style, style)) {
        return entry.size;
    }

    entry.size = TextLayout::build(*env.fontAtlas, current.textContent, style, maxWidth).measuredSize;
    entry.style = style;
    entry.maxWidth = maxWidth;
    entry.isValid = true;
    return entry.size;
}

void LayoutEngine::clear() {
    _nodes.clear();
}

NodeId LayoutEngine::addNode(
    NodeId parent,
    WidgetType widgetType,
    const Style& declaredStyle,
    uint64_t stableKey,
    const Style& defaultStyle) {
    const NodeId id = static_cast<NodeId>(_nodes.size());
    LayoutNode created;
    created.stableKey = stableKey;
    created.widgetType = widgetType;
    created.parent = parent;
    created.defaultStyle = defaultStyle;
    created.declaredStyle = declaredStyle;
    _nodes.push_back(std::move(created));

    if (parent != kInvalidNode && static_cast<size_t>(parent) < _nodes.size()) {
        _nodes[static_cast<size_t>(parent)].children.push_back(id);
    }
    return id;
}

LayoutNode& LayoutEngine::node(NodeId id) {
    return _nodes[static_cast<size_t>(id)];
}

const LayoutNode& LayoutEngine::node(NodeId id) const {
    return _nodes[static_cast<size_t>(id)];
}

std::span<const LayoutNode> LayoutEngine::nodes() const {
    return _nodes;
}

std::span<LayoutNode> LayoutEngine::nodesMutable() {
    return _nodes;
}

void LayoutEngine::compute(
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store,
    FontAtlas& fontAtlas) {
    if (_nodes.empty()) {
        return;
    }

    if (_effectiveStyles.size() < _nodes.size()) {
        _effectiveStyles.resize(_nodes.size());
    }
    if (_textMeasures.size() < _nodes.size()) {
        _textMeasures.resize(_nodes.size());
    }
    for (TextMeasureEntry& entry : _textMeasures) {
        entry.isValid = false;
    }
    _hasEffectiveStyle.assign(_nodes.size(), 0);
    _resolveStates.assign(_nodes.size(), ResolveState());
    _measureEntries.assign(_nodes.size(), MeasureEntry());

    SolveEnv env;
    env.viewportSize = viewportSize;
    env.rootFontSize = rootFontSize;
    env.store = &store;
    env.fontAtlas = &fontAtlas;

    for (NodeId i = 0; i < static_cast<NodeId>(_nodes.size()); i++) {
        if (_nodes[static_cast<size_t>(i)].parent == kInvalidNode) {
            resolveNodeStyle(i, viewportSize, viewportSize.x, viewportSize.y, env);
            LayoutNode& root = _nodes[static_cast<size_t>(i)];

            Rect rootBox(0.0f, 0.0f, viewportSize.x, viewportSize.y);
            const bool hasExplicitRootPlacement =
                root.computed.width.has_value() ||
                root.computed.height.has_value() ||
                root.computed.positionMode == PositionMode::Absolute ||
                root.computed.left.has_value() ||
                root.computed.top.has_value() ||
                root.computed.right.has_value() ||
                root.computed.bottom.has_value();

            if (hasExplicitRootPlacement) {
                const Vec2 measured = measureIntrinsicBorderSize(i, viewportSize.x, viewportSize.y, env);
                const float w = root.computed.width.value_or(measured.x);
                const float h = root.computed.height.value_or(measured.y);
                rootBox.width = clampDimension(w, root.computed.minWidth, root.computed.maxWidth);
                rootBox.height = clampDimension(h, root.computed.minHeight, root.computed.maxHeight);
                if (root.computed.left.has_value()) {
                    rootBox.x = *root.computed.left;
                } else if (root.computed.right.has_value()) {
                    rootBox.x = viewportSize.x - *root.computed.right - rootBox.width;
                } else if (root.computed.marginLeftAuto && root.computed.marginRightAuto) {
                    rootBox.x = std::max(0.0f, (viewportSize.x - rootBox.width) * 0.5f);
                } else {
                    rootBox.x = root.computed.margin.left;
                }
                if (root.computed.top.has_value()) {
                    rootBox.y = *root.computed.top;
                } else if (root.computed.bottom.has_value()) {
                    rootBox.y = viewportSize.y - *root.computed.bottom - rootBox.height;
                } else {
                    rootBox.y = root.computed.margin.top;
                }
            }

            layoutSubtree(i, rootBox, env);
            applyScrollAndPropagateOffset(
                i,
                Vec2(0.0f, 0.0f),
                Rect(0.0f, 0.0f, viewportSize.x, viewportSize.y),
                false);
        }
    }
}

void LayoutEngine::resolveNodeStyle(
    NodeId id,
    const Vec2& parentContentSize,
    float containerWidth,
    float containerHeight,
    const SolveEnv& env) {
    LayoutNode& target = _nodes[static_cast<size_t>(id)];
    const ComputedStyle* parentComputed = target.parent != kInvalidNode
        ? &_nodes[static_cast<size_t>(target.parent)].computed
        : nullptr;

    ResolveState& state = _resolveStates[static_cast<size_t>(id)];
    const uint32_t parentEpoch = target.parent != kInvalidNode
        ? _resolveStates[static_cast<size_t>(target.parent)].epoch
        : 0;
    if (state.isValid &&
        state.parentSize == parentContentSize &&
        state.containerWidth == containerWidth &&
        state.containerHeight == containerHeight &&
        state.parentEpoch == parentEpoch) {
        return;
    }
    state.isValid = true;
    state.parentSize = parentContentSize;
    state.containerWidth = containerWidth;
    state.containerHeight = containerHeight;
    state.parentEpoch = parentEpoch;
    state.epoch += 1;

    StyleResolveContext ctx;
    ctx.parentSize = parentContentSize;
    ctx.viewportSize = env.viewportSize;
    ctx.rootFontSize = env.rootFontSize;
    ctx.store = env.store;
    ctx.hovered = target.flags.hovered;
    ctx.active = target.flags.active;
    ctx.focused = target.flags.focused;
    ctx.focusVisible = target.flags.focusVisible;
    ctx.disabled = target.flags.disabled;
    ctx.checked = target.flags.checked;
    ctx.hasFocusedChild = target.flags.hasFocusedChild;
    ctx.hasHoveredChild = target.flags.hasHoveredChild;
    ctx.hasActiveChild = target.flags.hasActiveChild;
    ctx.containerWidth = containerWidth;
    ctx.containerHeight = containerHeight;

    target.computed = ComputedStyle::resolve(effectiveDeclaration(id), parentComputed, ctx);
}

Vec2 LayoutEngine::measureIntrinsicBorderSize(
    NodeId id,
    float availableWidth,
    float availableHeight,
    const SolveEnv& env) {
    const size_t index = static_cast<size_t>(id);
    const uint32_t epoch = _resolveStates[index].epoch;
    const MeasureEntry& cached = _measureEntries[index];
    if (cached.isValid &&
        cached.epoch == epoch &&
        cached.availableWidth == availableWidth &&
        cached.availableHeight == availableHeight) {
        return cached.size;
    }

    const Vec2 size = computeIntrinsicBorderSize(id, availableWidth, availableHeight, env);
    MeasureEntry& entry = _measureEntries[index];
    entry.isValid = true;
    entry.availableWidth = availableWidth;
    entry.availableHeight = availableHeight;
    entry.epoch = _resolveStates[index].epoch;
    entry.size = size;
    return size;
}

Vec2 LayoutEngine::computeIntrinsicBorderSize(
    NodeId id,
    float availableWidth,
    float availableHeight,
    const SolveEnv& env) {
    LayoutNode& current = _nodes[static_cast<size_t>(id)];
    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return Vec2(0.0f, 0.0f);
    }

    const float probeW = current.computed.width.value_or(availableWidth);
    const float probeH = current.computed.height.value_or(availableHeight);
    if ((probeW > 0.0f || probeH > 0.0f) && !effectiveDeclaration(id)._conditionalRules.empty()) {
        const Vec2 parentRef = current.parent != kInvalidNode
            ? _resolveStates[static_cast<size_t>(id)].parentSize
            : env.viewportSize;
        resolveNodeStyle(
            id,
            parentRef,
            probeW > 0.0f ? probeW : parentRef.x,
            probeH > 0.0f ? probeH : parentRef.y,
            env);
    }

    const float frameW = horizontalFrameThickness(current.computed);
    const float frameH = verticalFrameThickness(current.computed);

    float contentMaxWidth = 0.0f;
    if (current.computed.width.has_value()) {
        contentMaxWidth = std::max(0.0f, *current.computed.width - frameW);
    } else if (availableWidth > 0.0f) {
        contentMaxWidth = std::max(0.0f, availableWidth - frameW);
    }

    Vec2 contentSize = current.intrinsicContentSize;
    if (!current.textContent.empty() && env.fontAtlas != nullptr) {
        const Vec2 textSize = measureText(id, contentMaxWidth, env);
        contentSize.x = std::max(contentSize.x, textSize.x);
        contentSize.y = std::max(contentSize.y, textSize.y);
    }

    if (!current.children.empty()) {
        const Vec2 childParentHint(
            contentMaxWidth > 0.0f ? contentMaxWidth : availableWidth,
            availableHeight > 0.0f ? std::max(0.0f, availableHeight - frameH) : 0.0f);

        std::vector<Vec2> childOuters;
        std::vector<int> childColSpans;
        childOuters.reserve(current.children.size());
        childColSpans.reserve(current.children.size());

        const bool isGrid = current.computed.display == DisplayMode::Grid;
        int gridCols = 1;
        float gridCellHintW = childParentHint.x;
        if (isGrid) {
            const GridTemplate tmpl = current.computed.gridColumns.value_or(repeat(1, fr(1.0f)));
            if (tmpl.autoFill) {
                LengthEvalContext eval;
                eval.parentExtent = contentMaxWidth;
                eval.fontSize = current.computed.fontSize;
                eval.rootFontSize = env.rootFontSize;
                eval.viewportSize = env.viewportSize;
                eval.store = env.store;
                const float minTrack = std::max(1.0f, tmpl.repeatedTrack.minLength.resolve(eval, 160.0f));
                if (contentMaxWidth > minTrack) {
                    const float colGap = current.computed.columnGap;
                    gridCols = std::max(
                        1,
                        static_cast<int>(std::floor((contentMaxWidth + colGap) / (minTrack + colGap))));
                }
            } else if (!tmpl.tracks.empty()) {
                gridCols = static_cast<int>(tmpl.tracks.size());
            }
            if (contentMaxWidth > 0.0f && gridCols > 0) {
                const float gaps = gridCols > 1
                    ? current.computed.columnGap * static_cast<float>(gridCols - 1)
                    : 0.0f;
                gridCellHintW = std::max(0.0f, (contentMaxWidth - gaps) / static_cast<float>(gridCols));
            }
        }

        for (NodeId childId : current.children) {
            const Vec2 resolveHint(
                isGrid ? gridCellHintW : childParentHint.x,
                childParentHint.y);
            resolveNodeStyle(childId, resolveHint, resolveHint.x, resolveHint.y, env);
            const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
            if (!child.computed.visible ||
                child.computed.display == DisplayMode::None ||
                child.computed.positionMode == PositionMode::Absolute) {
                continue;
            }

            int span = 1;
            if (isGrid && child.computed.columnStart > 0 &&
                child.computed.columnEnd > child.computed.columnStart) {
                span = std::min(gridCols, child.computed.columnEnd - child.computed.columnStart);
            }
            const float probeChildW = isGrid
                ? (gridCellHintW * static_cast<float>(span) +
                    current.computed.columnGap * static_cast<float>(std::max(0, span - 1)))
                : childParentHint.x;

            const Vec2 childBorder = measureIntrinsicBorderSize(
                childId,
                probeChildW,
                childParentHint.y,
                env);
            childOuters.push_back(Vec2(
                childBorder.x + child.computed.margin.horizontal(),
                childBorder.y + child.computed.margin.vertical()));
            childColSpans.push_back(span);
        }

        float accumWidth = 0.0f;
        float accumHeight = 0.0f;
        if (isGrid && !childOuters.empty()) {
            int colCursor = 0;
            float rowMaxH = 0.0f;
            float rowW = 0.0f;
            int rowCount = 0;
            for (size_t i = 0; i < childOuters.size(); i++) {
                const int span = childColSpans[i];
                if (colCursor > 0 && colCursor + span > gridCols) {
                    accumWidth = std::max(accumWidth, rowW);
                    accumHeight += rowMaxH;
                    rowCount += 1;
                    colCursor = 0;
                    rowMaxH = 0.0f;
                    rowW = 0.0f;
                }
                if (colCursor > 0) {
                    rowW += current.computed.columnGap;
                }
                rowW += childOuters[i].x;
                rowMaxH = std::max(rowMaxH, childOuters[i].y);
                colCursor += span;
            }
            if (colCursor > 0 || rowCount == 0) {
                accumWidth = std::max(accumWidth, rowW);
                accumHeight += rowMaxH;
                rowCount += 1;
            }
            if (rowCount > 1) {
                accumHeight += current.computed.rowGap * static_cast<float>(rowCount - 1);
            }
        } else if (current.computed.display == DisplayMode::Flex &&
            current.computed.flexDirection == FlexDirection::Row) {
            if (current.computed.flexWrap && contentMaxWidth > 0.0f && !childOuters.empty()) {
                float lineW = 0.0f;
                float lineH = 0.0f;
                int lineCount = 0;
                for (const Vec2& outer : childOuters) {
                    const float nextW = lineW > 0.0f
                        ? (lineW + current.computed.columnGap + outer.x)
                        : outer.x;
                    if (lineW > 0.0f && nextW > contentMaxWidth) {
                        accumWidth = std::max(accumWidth, lineW);
                        accumHeight += lineH;
                        lineCount += 1;
                        lineW = outer.x;
                        lineH = outer.y;
                    } else {
                        lineW = nextW;
                        lineH = std::max(lineH, outer.y);
                    }
                }
                accumWidth = std::max(accumWidth, lineW);
                accumHeight += lineH;
                lineCount += 1;
                if (lineCount > 1) {
                    accumHeight += current.computed.rowGap * static_cast<float>(lineCount - 1);
                }
            } else {
                for (const Vec2& outer : childOuters) {
                    accumWidth += outer.x;
                    accumHeight = std::max(accumHeight, outer.y);
                }
                if (childOuters.size() > 1) {
                    accumWidth += current.computed.columnGap *
                        static_cast<float>(childOuters.size() - 1);
                }
            }
        } else {
            for (const Vec2& outer : childOuters) {
                accumWidth = std::max(accumWidth, outer.x);
                accumHeight += outer.y;
            }
            if (childOuters.size() > 1) {
                accumHeight += current.computed.rowGap *
                    static_cast<float>(childOuters.size() - 1);
            }
        }

        contentSize.x = std::max(contentSize.x, accumWidth);
        contentSize.y = std::max(contentSize.y, accumHeight);
    }

    float borderW = current.computed.width.value_or(contentSize.x + frameW);
    float borderH = current.computed.height.value_or(contentSize.y + frameH);

    if (current.computed.aspectRatio.has_value() && *current.computed.aspectRatio > 0.0f) {
        const float ratio = *current.computed.aspectRatio;
        if (current.computed.width.has_value() && !current.computed.height.has_value()) {
            borderH = borderW / ratio;
        } else if (current.computed.height.has_value() && !current.computed.width.has_value()) {
            borderW = borderH * ratio;
        }
    }

    borderW = clampDimension(borderW, current.computed.minWidth, current.computed.maxWidth);
    borderH = clampDimension(borderH, current.computed.minHeight, current.computed.maxHeight);
    return Vec2(borderW, borderH);
}

void LayoutEngine::layoutSubtree(NodeId id, const Rect& assignedBorderBox, const SolveEnv& env) {
    LayoutNode& current = _nodes[static_cast<size_t>(id)];
    current.borderBox = assignedBorderBox;

    if (current.parent != kInvalidNode) {
        const Rect& parentContent = _nodes[static_cast<size_t>(current.parent)].contentBox;
        resolveNodeStyle(
            id,
            Vec2(parentContent.width, parentContent.height),
            assignedBorderBox.width,
            assignedBorderBox.height,
            env);
    } else {
        resolveNodeStyle(
            id,
            env.viewportSize,
            assignedBorderBox.width,
            assignedBorderBox.height,
            env);
    }

    if (current.computed.aspectRatio.has_value() &&
        *current.computed.aspectRatio > 0.0f &&
        !current.computed.height.has_value() &&
        current.borderBox.width > 0.0f &&
        current.children.empty()) {
        current.borderBox.height = clampDimension(
            current.borderBox.width / (*current.computed.aspectRatio),
            current.computed.minHeight,
            current.computed.maxHeight);
    }

    current.contentBox = computeContentBoxFromBorderBox(current.borderBox, current.computed);
    current.resolvedGridTrackOffsets.clear();
    current.resolvedGridTrackWidths.clear();

    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        current.contentExtent = Vec2(0.0f, 0.0f);
        return;
    }

    std::vector<NodeId> flowChildren;
    std::vector<NodeId> absoluteChildren;
    flowChildren.reserve(current.children.size());

    const Vec2 contentSize(current.contentBox.width, current.contentBox.height);
    for (NodeId childId : current.children) {
        resolveNodeStyle(childId, contentSize, contentSize.x, contentSize.y, env);
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
        if (!child.computed.visible || child.computed.display == DisplayMode::None) {
            continue;
        }
        if (child.computed.positionMode == PositionMode::Absolute) {
            absoluteChildren.push_back(childId);
        } else {
            flowChildren.push_back(childId);
        }
    }

    if (!flowChildren.empty()) {
        if (current.computed.display == DisplayMode::Grid) {
            layoutGridChildren(id, flowChildren, env);
        } else {
            layoutFlexChildren(id, flowChildren, env);
        }
    }

    for (NodeId absChildId : absoluteChildren) {
        layoutAbsoluteChild(id, absChildId, env);
    }

    const LayoutNode& settled = _nodes[static_cast<size_t>(id)];
    float maxRight = settled.contentBox.x;
    float maxBottom = settled.contentBox.y;
    for (NodeId childId : settled.children) {
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
        if (!child.computed.visible || child.computed.display == DisplayMode::None) {
            continue;
        }
        maxRight = std::max(maxRight, child.borderBox.right() + child.computed.margin.right);
        maxBottom = std::max(maxBottom, child.borderBox.bottom() + child.computed.margin.bottom);
    }

    LayoutNode& mutableSettled = _nodes[static_cast<size_t>(id)];
    mutableSettled.contentExtent = Vec2(
        std::max(0.0f, maxRight - mutableSettled.contentBox.x),
        std::max(0.0f, maxBottom - mutableSettled.contentBox.y));
    mutableSettled.maxScroll = Vec2(
        std::max(0.0f, mutableSettled.contentExtent.x - mutableSettled.contentBox.width),
        std::max(0.0f, mutableSettled.contentExtent.y - mutableSettled.contentBox.height));
    if (mutableSettled.computed.overflow == OverflowMode::Scroll) {
        mutableSettled.scrollOffset.x = std::clamp(
            mutableSettled.scrollOffset.x,
            0.0f,
            mutableSettled.maxScroll.x);
        mutableSettled.scrollOffset.y = std::clamp(
            mutableSettled.scrollOffset.y,
            0.0f,
            mutableSettled.maxScroll.y);
    }
}

void LayoutEngine::layoutFlexChildren(
    NodeId parentId,
    const std::vector<NodeId>& flowChildren,
    const SolveEnv& env) {
    const LayoutNode& parentNode = _nodes[static_cast<size_t>(parentId)];
    const bool isRow = parentNode.computed.flexDirection == FlexDirection::Row;
    const Rect content = parentNode.contentBox;
    const float mainAvailable = isRow ? content.width : content.height;
    const float crossAvailable = isRow ? content.height : content.width;
    const float mainGap = isRow ? parentNode.computed.columnGap : parentNode.computed.rowGap;
    const float crossGap = isRow ? parentNode.computed.rowGap : parentNode.computed.columnGap;

    struct FlexItem {
        NodeId id = kInvalidNode;
        float baseMain = 0.0f;
        float baseCross = 0.0f;
        float resolvedMain = 0.0f;
        float resolvedCross = 0.0f;
        float marginMainStart = 0.0f;
        float marginMainEnd = 0.0f;
        float marginCrossStart = 0.0f;
        float marginCrossEnd = 0.0f;
        bool autoMainStart = false;
        bool autoMainEnd = false;
        bool autoCrossStart = false;
        bool autoCrossEnd = false;
        float grow = 0.0f;
        float shrink = 1.0f;
    };

    std::vector<FlexItem> items;
    items.reserve(flowChildren.size());
    for (NodeId childId : flowChildren) {
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
        float measureAvailW = content.width - child.computed.margin.horizontal();
        if (!isRow) {
            const AlignMode selfAlign = child.computed.alignSelf.value_or(parentNode.computed.alignItems);
            if (selfAlign == AlignMode::Stretch && !child.computed.width.has_value()) {
                measureAvailW = std::max(0.0f, content.width - child.computed.margin.horizontal());
            }
        }

        const Vec2 intrinsic = measureIntrinsicBorderSize(
            childId,
            std::max(0.0f, measureAvailW),
            content.height,
            env);

        FlexItem item;
        item.id = childId;
        item.baseMain = isRow ? intrinsic.x : intrinsic.y;
        item.baseCross = isRow ? intrinsic.y : intrinsic.x;
        item.resolvedMain = item.baseMain;
        item.resolvedCross = item.baseCross;
        item.marginMainStart = isRow ? child.computed.margin.left : child.computed.margin.top;
        item.marginMainEnd = isRow ? child.computed.margin.right : child.computed.margin.bottom;
        item.marginCrossStart = isRow ? child.computed.margin.top : child.computed.margin.left;
        item.marginCrossEnd = isRow ? child.computed.margin.bottom : child.computed.margin.right;
        item.autoMainStart = isRow ? child.computed.marginLeftAuto : child.computed.marginTopAuto;
        item.autoMainEnd = isRow ? child.computed.marginRightAuto : child.computed.marginBottomAuto;
        item.autoCrossStart = isRow ? child.computed.marginTopAuto : child.computed.marginLeftAuto;
        item.autoCrossEnd = isRow ? child.computed.marginBottomAuto : child.computed.marginRightAuto;
        item.grow = child.computed.flexGrow;
        item.shrink = child.computed.flexShrink;
        items.push_back(item);
    }

    struct FlexLine {
        size_t first = 0;
        size_t count = 0;
        float lineCrossSize = 0.0f;
    };

    std::vector<FlexLine> lines;
    if (!parentNode.computed.flexWrap || mainAvailable <= 0.0f) {
        lines.push_back(FlexLine{0, items.size(), 0.0f});
    } else {
        size_t startIdx = 0;
        float runningMain = 0.0f;
        for (size_t i = 0; i < items.size(); i++) {
            const float itemOuterMain =
                items[i].baseMain + items[i].marginMainStart + items[i].marginMainEnd;
            const float gapBefore = (i > startIdx) ? mainGap : 0.0f;
            if (i > startIdx && runningMain + gapBefore + itemOuterMain > mainAvailable) {
                lines.push_back(FlexLine{startIdx, i - startIdx, 0.0f});
                startIdx = i;
                runningMain = itemOuterMain;
            } else {
                runningMain += gapBefore + itemOuterMain;
            }
        }
        if (startIdx < items.size()) {
            lines.push_back(FlexLine{startIdx, items.size() - startIdx, 0.0f});
        }
    }

    for (FlexLine& line : lines) {
        float usedMain = 0.0f;
        float totalGrow = 0.0f;
        float totalShrinkWeight = 0.0f;
        int autoMainMargins = 0;

        for (size_t k = 0; k < line.count; k++) {
            const FlexItem& item = items[line.first + k];
            usedMain += item.baseMain + item.marginMainStart + item.marginMainEnd;
            totalGrow += item.grow;
            totalShrinkWeight += item.shrink * std::max(1.0f, item.baseMain);
            if (item.autoMainStart) {
                autoMainMargins += 1;
            }
            if (item.autoMainEnd) {
                autoMainMargins += 1;
            }
        }
        if (line.count > 1) {
            usedMain += mainGap * static_cast<float>(line.count - 1);
        }

        const bool allowsShrink = parentNode.computed.overflow != OverflowMode::Scroll;
        const float freeSpace = mainAvailable - usedMain;
        if (freeSpace > 0.0f && totalGrow > 0.0f && autoMainMargins == 0) {
            std::vector<uint8_t> frozen(line.count, 0u);
            for (size_t k = 0; k < line.count; k++) {
                if (items[line.first + k].grow <= 0.0f) {
                    frozen[k] = 1u;
                }
            }
            for (size_t pass = 0; pass < line.count; pass++) {
                float activeGrow = 0.0f;
                float currentUsed = line.count > 1
                    ? mainGap * static_cast<float>(line.count - 1)
                    : 0.0f;
                for (size_t k = 0; k < line.count; k++) {
                    const FlexItem& item = items[line.first + k];
                    currentUsed += (frozen[k] != 0u ? item.resolvedMain : item.baseMain) +
                        item.marginMainStart + item.marginMainEnd;
                    if (frozen[k] == 0u) {
                        activeGrow += item.grow;
                    }
                }
                const float remFree = mainAvailable - currentUsed;
                if (remFree <= 0.0f || activeGrow <= 0.0f) {
                    break;
                }
                bool newlyFrozen = false;
                for (size_t k = 0; k < line.count; k++) {
                    if (frozen[k] != 0u) {
                        continue;
                    }
                    FlexItem& item = items[line.first + k];
                    const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
                    const float target = item.baseMain + remFree * (item.grow / activeGrow);
                    const float clamped = isRow
                        ? clampDimension(target, child.computed.minWidth, child.computed.maxWidth)
                        : clampDimension(target, child.computed.minHeight, child.computed.maxHeight);
                    item.resolvedMain = clamped;
                    if (std::fabs(clamped - target) > 0.001f) {
                        frozen[k] = 1u;
                        newlyFrozen = true;
                    }
                }
                if (!newlyFrozen) {
                    break;
                }
            }
        } else if (allowsShrink && freeSpace < 0.0f && totalShrinkWeight > 0.0f && mainAvailable > 0.0f) {
            std::vector<uint8_t> frozen(line.count, 0u);
            for (size_t k = 0; k < line.count; k++) {
                if (items[line.first + k].shrink <= 0.0f) {
                    frozen[k] = 1u;
                }
            }
            for (size_t pass = 0; pass < line.count; pass++) {
                float activeShrinkWeight = 0.0f;
                float currentUsed = line.count > 1
                    ? mainGap * static_cast<float>(line.count - 1)
                    : 0.0f;
                for (size_t k = 0; k < line.count; k++) {
                    const FlexItem& item = items[line.first + k];
                    currentUsed += (frozen[k] != 0u ? item.resolvedMain : item.baseMain) +
                        item.marginMainStart + item.marginMainEnd;
                    if (frozen[k] == 0u) {
                        activeShrinkWeight += item.shrink * std::max(1.0f, item.baseMain);
                    }
                }
                const float deficit = currentUsed - mainAvailable;
                if (deficit <= 0.0f || activeShrinkWeight <= 0.0f) {
                    break;
                }
                bool newlyFrozen = false;
                for (size_t k = 0; k < line.count; k++) {
                    if (frozen[k] != 0u) {
                        continue;
                    }
                    FlexItem& item = items[line.first + k];
                    const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
                    const float share =
                        (item.shrink * std::max(1.0f, item.baseMain)) / activeShrinkWeight;
                    const float target = std::max(0.0f, item.baseMain - deficit * share);
                    const float clamped = isRow
                        ? clampDimension(target, child.computed.minWidth, child.computed.maxWidth)
                        : clampDimension(target, child.computed.minHeight, child.computed.maxHeight);
                    item.resolvedMain = clamped;
                    if (std::fabs(clamped - target) > 0.001f) {
                        frozen[k] = 1u;
                        newlyFrozen = true;
                    }
                }
                if (!newlyFrozen) {
                    break;
                }
            }
        }

        if (isRow) {
            for (size_t k = 0; k < line.count; k++) {
                FlexItem& item = items[line.first + k];
                if (std::fabs(item.resolvedMain - item.baseMain) > 0.5f) {
                    const Vec2 remeasured = measureIntrinsicBorderSize(
                        item.id,
                        item.resolvedMain,
                        crossAvailable,
                        env);
                    item.baseCross = remeasured.y;
                    item.resolvedCross = remeasured.y;
                }
            }
        }

        float maxCross = 0.0f;
        for (size_t k = 0; k < line.count; k++) {
            const FlexItem& item = items[line.first + k];
            maxCross = std::max(
                maxCross,
                item.baseCross + item.marginCrossStart + item.marginCrossEnd);
        }
        line.lineCrossSize = (lines.size() == 1 && crossAvailable > 0.0f)
            ? std::max(maxCross, crossAvailable)
            : maxCross;
    }

    float crossCursor = isRow ? content.y : content.x;
    for (size_t lineIdx = 0; lineIdx < lines.size(); lineIdx++) {
        const FlexLine& line = lines[lineIdx];
        if (lineIdx > 0) {
            crossCursor += crossGap;
        }

        float totalResolvedMain = 0.0f;
        int autoMainCount = 0;
        for (size_t k = 0; k < line.count; k++) {
            const FlexItem& item = items[line.first + k];
            totalResolvedMain += item.resolvedMain + item.marginMainStart + item.marginMainEnd;
            if (item.autoMainStart) {
                autoMainCount += 1;
            }
            if (item.autoMainEnd) {
                autoMainCount += 1;
            }
        }
        if (line.count > 1) {
            totalResolvedMain += mainGap * static_cast<float>(line.count - 1);
        }

        const float leftoverMain = std::max(0.0f, mainAvailable - totalResolvedMain);
        float mainOffset = 0.0f;
        float extraBetween = 0.0f;
        const float autoMainShare = autoMainCount > 0
            ? leftoverMain / static_cast<float>(autoMainCount)
            : 0.0f;

        if (autoMainCount == 0) {
            switch (parentNode.computed.justifyContent) {
            case JustifyContent::Start:
                mainOffset = 0.0f;
                break;
            case JustifyContent::Center:
                mainOffset = leftoverMain * 0.5f;
                break;
            case JustifyContent::End:
                mainOffset = leftoverMain;
                break;
            case JustifyContent::SpaceBetween:
                if (line.count > 1) {
                    extraBetween = leftoverMain / static_cast<float>(line.count - 1);
                }
                break;
            case JustifyContent::SpaceAround:
                if (line.count > 0) {
                    extraBetween = leftoverMain / static_cast<float>(line.count);
                    mainOffset = extraBetween * 0.5f;
                }
                break;
            case JustifyContent::SpaceEvenly:
                if (line.count > 0) {
                    extraBetween = leftoverMain / static_cast<float>(line.count + 1);
                    mainOffset = extraBetween;
                }
                break;
            }
        }

        float mainCursor = (isRow ? content.x : content.y) + mainOffset;

        for (size_t k = 0; k < line.count; k++) {
            FlexItem& item = items[line.first + k];
            const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
            const AlignMode crossAlign =
                child.computed.alignSelf.value_or(parentNode.computed.alignItems);

            const bool hasExplicitCross = isRow
                ? child.computed.height.has_value()
                : child.computed.width.has_value();

            float crossSize = item.resolvedCross;
            const float availCrossForItem = std::max(
                0.0f,
                line.lineCrossSize - item.marginCrossStart - item.marginCrossEnd);

            if (!hasExplicitCross &&
                crossAlign == AlignMode::Stretch &&
                !item.autoCrossStart &&
                !item.autoCrossEnd &&
                availCrossForItem > 0.0f) {
                crossSize = isRow
                    ? clampDimension(availCrossForItem, child.computed.minHeight, child.computed.maxHeight)
                    : clampDimension(availCrossForItem, child.computed.minWidth, child.computed.maxWidth);
            }

            float crossPos = crossCursor + item.marginCrossStart;
            const float freeCross = std::max(
                0.0f,
                line.lineCrossSize - crossSize - item.marginCrossStart - item.marginCrossEnd);

            if (item.autoCrossStart && item.autoCrossEnd) {
                crossPos = crossCursor + freeCross * 0.5f;
            } else if (item.autoCrossStart) {
                crossPos = crossCursor + line.lineCrossSize - crossSize - item.marginCrossEnd;
            } else if (crossAlign == AlignMode::Center) {
                crossPos = crossCursor + item.marginCrossStart + freeCross * 0.5f;
            } else if (crossAlign == AlignMode::End) {
                crossPos = crossCursor + item.marginCrossStart + freeCross;
            }

            mainCursor += item.autoMainStart ? autoMainShare : item.marginMainStart;

            if (!isRow && std::fabs(crossSize - item.baseCross) > 0.5f &&
                !child.computed.height.has_value()) {
                const Vec2 remeasured = measureIntrinsicBorderSize(
                    item.id,
                    crossSize,
                    item.resolvedMain,
                    env);
                item.resolvedMain = clampDimension(
                    std::max(item.resolvedMain, remeasured.y),
                    child.computed.minHeight,
                    child.computed.maxHeight);
            }

            const Rect childBorderBox = isRow
                ? Rect(mainCursor, crossPos, item.resolvedMain, crossSize)
                : Rect(crossPos, mainCursor, crossSize, item.resolvedMain);

            layoutSubtree(item.id, childBorderBox, env);

            mainCursor += item.resolvedMain + (item.autoMainEnd ? autoMainShare : item.marginMainEnd);
            if (k + 1 < line.count) {
                mainCursor += mainGap + extraBetween;
            }
        }

        crossCursor += line.lineCrossSize;
    }
}

void LayoutEngine::layoutGridChildren(
    NodeId parentId,
    const std::vector<NodeId>& flowChildren,
    const SolveEnv& env) {
    LayoutNode& parentNode = _nodes[static_cast<size_t>(parentId)];
    const Rect content = parentNode.contentBox;
    const float colGap = parentNode.computed.columnGap;
    const float rowGap = parentNode.computed.rowGap;

    LengthEvalContext eval;
    eval.parentExtent = content.width;
    eval.fontSize = parentNode.computed.fontSize;
    eval.rootFontSize = env.rootFontSize;
    eval.viewportSize = env.viewportSize;
    eval.store = env.store;

    std::vector<float> trackOffsets;
    std::vector<float> trackWidths;

    const GridTemplate tmpl = parentNode.computed.gridColumns.value_or(repeat(1, fr(1.0f)));
    if (tmpl.subgrid && parentNode.parent != kInvalidNode) {
        const LayoutNode& ancestor = _nodes[static_cast<size_t>(parentNode.parent)];
        if (!ancestor.resolvedGridTrackWidths.empty()) {
            const int startCol = std::max(1, parentNode.computed.columnStart);
            const int endCol = parentNode.computed.columnEnd > startCol
                ? parentNode.computed.columnEnd
                : static_cast<int>(ancestor.resolvedGridTrackWidths.size()) + 1;
            const int clampedStart = std::min(
                startCol - 1,
                static_cast<int>(ancestor.resolvedGridTrackWidths.size()) - 1);
            const int clampedEnd = std::min(
                endCol - 1,
                static_cast<int>(ancestor.resolvedGridTrackWidths.size()));
            const float baseX = ancestor.resolvedGridTrackOffsets[static_cast<size_t>(clampedStart)];
            for (int c = clampedStart; c < clampedEnd; c++) {
                trackOffsets.push_back(
                    content.x + (ancestor.resolvedGridTrackOffsets[static_cast<size_t>(c)] - baseX));
                trackWidths.push_back(ancestor.resolvedGridTrackWidths[static_cast<size_t>(c)]);
            }
        }
    }

    if (trackWidths.empty()) {
        std::vector<GridTrack> tracks;
        if (tmpl.autoFill) {
            const float minTrack = std::max(1.0f, tmpl.repeatedTrack.minLength.resolve(eval, 160.0f));
            int count = 1;
            if (content.width > minTrack) {
                count = std::max(
                    1,
                    static_cast<int>(std::floor((content.width + colGap) / (minTrack + colGap))));
            }
            tracks.assign(static_cast<size_t>(count), tmpl.repeatedTrack);
        } else if (!tmpl.tracks.empty()) {
            tracks = tmpl.tracks;
        } else {
            tracks.push_back(fr(1.0f));
        }

        const size_t colCount = tracks.size();
        trackWidths.assign(colCount, 0.0f);
        const float totalGaps = colCount > 1
            ? colGap * static_cast<float>(colCount - 1)
            : 0.0f;

        float fixedSum = 0.0f;
        float fractionSum = 0.0f;
        for (size_t i = 0; i < colCount; i++) {
            const GridTrack& tr = tracks[i];
            if (tr.unit == TrackUnit::Fixed || (tr.unit == TrackUnit::MinMax && tr.fraction <= 0.0f)) {
                const float fixedPx = tr.maxLength.isSet()
                    ? tr.maxLength.resolve(eval, tr.minLength.resolve(eval, 0.0f))
                    : tr.minLength.resolve(eval, 0.0f);
                trackWidths[i] = std::max(0.0f, fixedPx);
                fixedSum += trackWidths[i];
            } else {
                const float minPx = tr.minLength.isSet() ? tr.minLength.resolve(eval, 0.0f) : 0.0f;
                trackWidths[i] = std::max(0.0f, minPx);
                fixedSum += trackWidths[i];
                fractionSum += std::max(0.0f, tr.fraction);
            }
        }

        const float remaining = std::max(0.0f, content.width - totalGaps - fixedSum);
        if (remaining > 0.0f && fractionSum > 0.0f) {
            for (size_t i = 0; i < colCount; i++) {
                if (tracks[i].fraction > 0.0f) {
                    trackWidths[i] += remaining * (tracks[i].fraction / fractionSum);
                }
            }
        }

        trackOffsets.resize(colCount, content.x);
        float runningX = content.x;
        for (size_t i = 0; i < colCount; i++) {
            trackOffsets[i] = runningX;
            runningX += trackWidths[i] + colGap;
        }
    }

    parentNode.resolvedGridTrackOffsets = trackOffsets;
    parentNode.resolvedGridTrackWidths = trackWidths;

    const int numCols = static_cast<int>(trackWidths.size());
    struct PlacedCell {
        NodeId id = kInvalidNode;
        int colStart = 0;
        int colSpan = 1;
        int rowStart = 0;
        int rowSpan = 1;
        float cellWidth = 0.0f;
        Vec2 measured;
    };

    std::vector<std::vector<bool>> occupied;
    const auto ensureRows = [&](int rowCount) {
        while (static_cast<int>(occupied.size()) < rowCount) {
            occupied.emplace_back(static_cast<size_t>(numCols), false);
        }
    };

    const auto regionFree = [&](int r, int c, int rSpan, int cSpan) {
        ensureRows(r + rSpan);
        for (int rr = r; rr < r + rSpan; rr++) {
            for (int cc = c; cc < c + cSpan; cc++) {
                if (occupied[static_cast<size_t>(rr)][static_cast<size_t>(cc)]) {
                    return false;
                }
            }
        }
        return true;
    };

    const auto markOccupied = [&](int r, int c, int rSpan, int cSpan) {
        ensureRows(r + rSpan);
        for (int rr = r; rr < r + rSpan; rr++) {
            for (int cc = c; cc < c + cSpan; cc++) {
                occupied[static_cast<size_t>(rr)][static_cast<size_t>(cc)] = true;
            }
        }
    };

    std::vector<PlacedCell> placements;
    placements.reserve(flowChildren.size());
    int autoCursorRow = 0;
    int autoCursorCol = 0;
    int maxRowEnd = 0;

    for (NodeId childId : flowChildren) {
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];

        int explicitColStart = child.computed.columnStart > 0 ? child.computed.columnStart - 1 : -1;
        int colSpan = 1;
        if (child.computed.columnStart > 0 && child.computed.columnEnd > child.computed.columnStart) {
            colSpan = child.computed.columnEnd - child.computed.columnStart;
        }
        colSpan = std::clamp(colSpan, 1, numCols);
        if (explicitColStart >= 0) {
            explicitColStart = std::min(explicitColStart, numCols - colSpan);
        }

        int explicitRowStart = child.computed.rowStart > 0 ? child.computed.rowStart - 1 : -1;
        int rowSpan = 1;
        if (child.computed.rowStart > 0 && child.computed.rowEnd > child.computed.rowStart) {
            rowSpan = child.computed.rowEnd - child.computed.rowStart;
        }

        int placedRow = 0;
        int placedCol = 0;
        if (explicitRowStart >= 0 && explicitColStart >= 0) {
            placedRow = explicitRowStart;
            placedCol = explicitColStart;
        } else if (explicitColStart >= 0) {
            placedCol = explicitColStart;
            placedRow = autoCursorRow;
            while (!regionFree(placedRow, placedCol, rowSpan, colSpan)) {
                placedRow += 1;
            }
        } else {
            placedRow = explicitRowStart >= 0 ? explicitRowStart : autoCursorRow;
            placedCol = explicitRowStart >= 0 ? 0 : autoCursorCol;
            while (true) {
                if (placedCol + colSpan > numCols) {
                    placedCol = 0;
                    placedRow += 1;
                }
                if (regionFree(placedRow, placedCol, rowSpan, colSpan)) {
                    break;
                }
                placedCol += 1;
            }
            autoCursorRow = placedRow;
            autoCursorCol = placedCol + colSpan;
            if (autoCursorCol >= numCols) {
                autoCursorCol = 0;
                autoCursorRow += 1;
            }
        }

        markOccupied(placedRow, placedCol, rowSpan, colSpan);
        maxRowEnd = std::max(maxRowEnd, placedRow + rowSpan);

        const int lastCol = placedCol + colSpan - 1;
        const float spanRight =
            trackOffsets[static_cast<size_t>(lastCol)] + trackWidths[static_cast<size_t>(lastCol)];
        const float cellWidth = spanRight - trackOffsets[static_cast<size_t>(placedCol)];

        const Vec2 measured = measureIntrinsicBorderSize(
            childId,
            std::max(0.0f, cellWidth - child.computed.margin.horizontal()),
            content.height,
            env);

        placements.push_back(
            PlacedCell{childId, placedCol, colSpan, placedRow, rowSpan, cellWidth, measured});
    }

    std::vector<float> rowHeights(static_cast<size_t>(std::max(1, maxRowEnd)), 0.0f);
    for (const PlacedCell& cell : placements) {
        const LayoutNode& child = _nodes[static_cast<size_t>(cell.id)];
        const float outerHeight = cell.measured.y + child.computed.margin.vertical();
        const float perRow = (outerHeight - rowGap * static_cast<float>(cell.rowSpan - 1)) /
            static_cast<float>(cell.rowSpan);
        for (int r = cell.rowStart; r < cell.rowStart + cell.rowSpan; r++) {
            rowHeights[static_cast<size_t>(r)] = std::max(rowHeights[static_cast<size_t>(r)], perRow);
        }
    }

    std::vector<float> rowOffsets(rowHeights.size(), content.y);
    float runningY = content.y;
    for (size_t r = 0; r < rowHeights.size(); r++) {
        rowOffsets[r] = runningY;
        runningY += rowHeights[r] + rowGap;
    }

    for (const PlacedCell& cell : placements) {
        const LayoutNode& child = _nodes[static_cast<size_t>(cell.id)];
        const float cellX = trackOffsets[static_cast<size_t>(cell.colStart)];
        const float cellY = rowOffsets[static_cast<size_t>(cell.rowStart)];
        const int lastRow = cell.rowStart + cell.rowSpan - 1;
        const float cellHeight =
            (rowOffsets[static_cast<size_t>(lastRow)] + rowHeights[static_cast<size_t>(lastRow)]) - cellY;

        const float boxWidth = child.computed.width.has_value()
            ? cell.measured.x
            : clampDimension(
                std::max(0.0f, cell.cellWidth - child.computed.margin.horizontal()),
                child.computed.minWidth,
                child.computed.maxWidth);
        const float boxHeight = child.computed.height.has_value()
            ? cell.measured.y
            : clampDimension(
                std::max(0.0f, cellHeight - child.computed.margin.vertical()),
                child.computed.minHeight,
                child.computed.maxHeight);

        const AlignMode alignY = child.computed.alignSelf.value_or(parentNode.computed.alignItems);
        const float freeCellH = std::max(0.0f, cellHeight - child.computed.margin.vertical() - boxHeight);
        float offsetY = child.computed.margin.top;
        if (alignY == AlignMode::Center) {
            offsetY += freeCellH * 0.5f;
        } else if (alignY == AlignMode::End) {
            offsetY += freeCellH;
        }

        const Rect childBox(
            cellX + child.computed.margin.left,
            cellY + offsetY,
            boxWidth,
            boxHeight);
        layoutSubtree(cell.id, childBox, env);
    }
}

void LayoutEngine::layoutAbsoluteChild(NodeId parentId, NodeId childId, const SolveEnv& env) {
    const LayoutNode& parentNode = _nodes[static_cast<size_t>(parentId)];
    const Rect anchor = parentNode.borderBox;
    resolveNodeStyle(childId, Vec2(anchor.width, anchor.height), anchor.width, anchor.height, env);

    const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
    const Vec2 intrinsic = measureIntrinsicBorderSize(childId, anchor.width, anchor.height, env);

    float width = intrinsic.x;
    float posX = anchor.x + child.computed.margin.left;
    if (child.computed.left.has_value() && child.computed.right.has_value() &&
        !child.computed.width.has_value()) {
        width = clampDimension(
            std::max(0.0f, anchor.width - *child.computed.left - *child.computed.right -
                child.computed.margin.horizontal()),
            child.computed.minWidth,
            child.computed.maxWidth);
        posX = anchor.x + *child.computed.left + child.computed.margin.left;
    } else if (child.computed.left.has_value()) {
        posX = anchor.x + *child.computed.left + child.computed.margin.left;
    } else if (child.computed.right.has_value()) {
        posX = anchor.right() - *child.computed.right - child.computed.margin.right - width;
    }

    float height = intrinsic.y;
    float posY = anchor.y + child.computed.margin.top;
    if (child.computed.top.has_value() && child.computed.bottom.has_value() &&
        !child.computed.height.has_value()) {
        height = clampDimension(
            std::max(0.0f, anchor.height - *child.computed.top - *child.computed.bottom -
                child.computed.margin.vertical()),
            child.computed.minHeight,
            child.computed.maxHeight);
        posY = anchor.y + *child.computed.top + child.computed.margin.top;
    } else if (child.computed.top.has_value()) {
        posY = anchor.y + *child.computed.top + child.computed.margin.top;
    } else if (child.computed.bottom.has_value()) {
        posY = anchor.bottom() - *child.computed.bottom - child.computed.margin.bottom - height;
    }

    layoutSubtree(childId, Rect(posX, posY, width, height), env);
}

void LayoutEngine::applyScrollAndPropagateOffset(
    NodeId id,
    const Vec2& delta,
    const Rect& activeClip,
    bool parentClipped) {
    LayoutNode& current = _nodes[static_cast<size_t>(id)];
    current.borderBox.x += delta.x;
    current.borderBox.y += delta.y;
    current.contentBox.x += delta.x;
    current.contentBox.y += delta.y;
    for (float& trackX : current.resolvedGridTrackOffsets) {
        trackX += delta.x;
    }

    current.hasClip = parentClipped;
    current.clipBox = activeClip;

    Rect childClip = activeClip;
    bool childClipped = parentClipped;
    if (current.computed.overflow != OverflowMode::Visible) {
        childClip = parentClipped ? activeClip.intersect(current.contentBox) : current.contentBox;
        childClipped = true;
    }

    const Vec2 childDelta = delta - current.scrollOffset;
    for (NodeId childId : current.children) {
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
        const Vec2 effectiveDelta = child.computed.positionMode == PositionMode::Absolute
            ? delta
            : childDelta;
        applyScrollAndPropagateOffset(childId, effectiveDelta, childClip, childClipped);
    }
}
}
