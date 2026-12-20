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

float scrollbarGutterRight(const ComputedStyle& style) {
    if (style.rare == nullptr) {
        return 0.0f;
    }
    if (style.rare->overflow == OverflowMode::Scroll &&
        style.rare->scrollbarGutterStable &&
        style.rare->scrollbarWidth > 0.0f) {
        return style.rare->scrollbarWidth;
    }
    return 0.0f;
}

float horizontalFrameThickness(const ComputedStyle& style) {
    return style.padding.horizontal() +
        style.effectiveBorderLeft() +
        style.effectiveBorderRight() +
        scrollbarGutterRight(style);
}

float verticalFrameThickness(const ComputedStyle& style) {
    return style.padding.vertical() +
        style.effectiveBorderTop() +
        style.effectiveBorderBottom();
}

Rect computeContentBoxFromBorderBox(const Rect& borderBox, const ComputedStyle& style) {
    const float insetLeft = style.effectiveBorderLeft() + style.padding.left;
    const float insetTop = style.effectiveBorderTop() + style.padding.top;
    const float insetRight = style.effectiveBorderRight() + style.padding.right + scrollbarGutterRight(style);
    const float insetBottom = style.effectiveBorderBottom() + style.padding.bottom;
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
        a.italic == b.italic &&
        a.transform == b.transform &&
        a.whiteSpace == b.whiteSpace &&
        a.tabularNums == b.tabularNums &&
        a.wrap == b.wrap &&
        a.ellipsis == b.ellipsis &&
        a.lineClamp == b.lineClamp &&
        a.balance == b.balance &&
        a.fontFamily == b.fontFamily;
}
}

const Style* LayoutEngine::resolveDefaultStylePtr(const LayoutNode& node) const {
    if (node.sharedDefaultStyle != nullptr) {
        return node.sharedDefaultStyle;
    }
    if (node.ownedDefaultIndex != kNoOwnedDefaultStyle &&
        node.ownedDefaultIndex < _ownedDefaultStyles.size()) {
        return &_ownedDefaultStyles[node.ownedDefaultIndex];
    }
    return nullptr;
}

const Style& LayoutEngine::resolveCachedStyle(const CachedStyleRef& ref, size_t index) const {
    const LayoutNode& current = _nodes[index];
    switch (ref.source) {
    case CachedStyleRef::Declared:
        return current.declaredStyle;
    case CachedStyleRef::OwnedDefault:
        return _ownedDefaultStyles[current.ownedDefaultIndex];
    case CachedStyleRef::SharedDefault:
        return *current.sharedDefaultStyle;
    case CachedStyleRef::Effective:
        return _effectiveStyles[index];
    case CachedStyleRef::Uncached:
    default:
        return current.declaredStyle;
    }
}

const Style& LayoutEngine::effectiveDeclaration(NodeId id) {
    const size_t index = static_cast<size_t>(id);
    if (id == kInvalidNode || index >= _nodeCount) {
        static const Style emptyStyle;
        return emptyStyle;
    }
    if (_effectiveStylePtrs.size() < _nodeCount) {
        _effectiveStylePtrs.resize(_nodeCount);
    }
    if (_effectiveStyles.size() < _nodeCount) {
        _effectiveStyles.resize(_nodeCount);
    }
    if (_effectiveStylePtrs[index].source != CachedStyleRef::Uncached) {
        return resolveCachedStyle(_effectiveStylePtrs[index], index);
    }

    const LayoutNode& current = _nodes[index];
    const Style* defaultPtr = resolveDefaultStylePtr(current);
    if (!current.hasAncestorChildRules) {
        if (defaultPtr == nullptr) {
            _effectiveStylePtrs[index].source = CachedStyleRef::Declared;
            return current.declaredStyle;
        }
        if (current.declaredStyle.isEmpty()) {
            _effectiveStylePtrs[index].source = current.ownedDefaultIndex != kNoOwnedDefaultStyle
                ? CachedStyleRef::OwnedDefault
                : CachedStyleRef::SharedDefault;
            return *defaultPtr;
        }
        _effectiveStyles[index] = *defaultPtr;
        _effectiveStyles[index].applyOverridesFrom(current.declaredStyle);
        _effectiveStylePtrs[index].source = CachedStyleRef::Effective;
        return _effectiveStyles[index];
    }

    _effectiveStyles[index] = defaultPtr != nullptr ? *defaultPtr : Style();
    _scratchAncestors.clear();
    NodeId cursor = current.parent;
    while (cursor != kInvalidNode) {
        _scratchAncestors.push_back(cursor);
        cursor = _nodes[static_cast<size_t>(cursor)].parent;
    }

    for (auto it = _scratchAncestors.rbegin(); it != _scratchAncestors.rend(); ++it) {
        const LayoutNode& ancestor = _nodes[static_cast<size_t>(*it)];
        if (const Style* ancDefault = resolveDefaultStylePtr(ancestor)) {
            if (ancDefault->hasChildRules()) {
                _effectiveStyles[index].applyOverridesFrom(ancDefault->childStyleFor(current.widgetType));
            }
        }
        if (ancestor.declaredStyle.hasChildRules()) {
            _effectiveStyles[index].applyOverridesFrom(
                ancestor.declaredStyle.childStyleFor(current.widgetType));
        }
    }

    _effectiveStyles[index].applyOverridesFrom(current.declaredStyle);
    _effectiveStylePtrs[index].source = CachedStyleRef::Effective;
    return _effectiveStyles[index];
}

const Style& LayoutEngine::effectiveStyle(NodeId id) {
    return effectiveDeclaration(id);
}

bool LayoutEngine::nodeAffectedByHover(NodeId id) const {
    const LayoutNode& current = _nodes[static_cast<size_t>(id)];
    if (current.hasAncestorChildRules || current.declaredStyle.hasHoverRules()) {
        return true;
    }
    if (const Style* defPtr = resolveDefaultStylePtr(current)) {
        if (defPtr->hasHoverRules()) {
            return true;
        }
    }
    NodeId cursor = current.parent;
    while (cursor != kInvalidNode) {
        const LayoutNode& anc = _nodes[static_cast<size_t>(cursor)];
        if (anc.declaredStyle.hasConditionalRules()) {
            return true;
        }
        if (const Style* ancDef = resolveDefaultStylePtr(anc)) {
            if (ancDef->hasConditionalRules()) {
                return true;
            }
        }
        cursor = anc.parent;
    }
    return false;
}

bool LayoutEngine::hasScrollNodes() const {
    return _hasScrollNodes;
}

Vec2 LayoutEngine::measureText(NodeId id, float maxWidth, const SolveEnv& env) {
    const LayoutNode& current = _nodes[static_cast<size_t>(id)];
    TextMeasureEntry& entry = _textMeasures[static_cast<size_t>(id)];
    const TextStyle style = current.computed.toTextStyle();
    if (entry.isValid && entry.maxWidth == maxWidth && measuresMatch(entry.style, style)) {
        return entry.size;
    }

    if (env.textCache != nullptr) {
        int unusedW = 0;
        int unusedH = 0;
        entry.size = env.textCache->resolve(
            *env.fontAtlas,
            current.textContent,
            style,
            maxWidth,
            env.frameIndex,
            unusedW,
            unusedH).measuredSize;
    } else {
        entry.size = TextLayout::build(*env.fontAtlas, current.textContent, style, maxWidth).measuredSize;
    }
    entry.style = style;
    entry.maxWidth = maxWidth;
    entry.isValid = true;
    return entry.size;
}

void LayoutEngine::clear() {
    _nodeCount = 0;
    _ownedDefaultStyles.clear();
    _effectiveStylePtrs.clear();
    _gridTemplateCount = 0;
    _rareArena.reset();
    _hasAnchorCandidates = false;
    _hasScrollNodes = false;
}

NodeId LayoutEngine::addNode(
    NodeId parent,
    WidgetType widgetType,
    const Style& declaredStyle,
    uint64_t stableKey) {
    const NodeId id = static_cast<NodeId>(_nodeCount);
    if (_nodeCount >= _nodes.size()) {
        _nodes.emplace_back();
    }
    LayoutNode& created = _nodes[_nodeCount];
    _nodeCount += 1;

    created.stableKey = stableKey;
    created.widgetType = widgetType;
    created.parent = parent;
    created.children.clear();
    created.sharedDefaultStyle = nullptr;
    created.ownedDefaultIndex = kNoOwnedDefaultStyle;
    created.declaredStyle = declaredStyle;
    created.flags = NodeInteractionFlags{};
    created.hasAncestorChildRules = false;
    created.textContent.clear();
    created.richSpans.clear();
    created.intrinsicContentSize = Vec2();
    created.imageTexture = kNoTexture;
    created.overlay = NodeVisualOverlay::None;
    created.caretOffsetX = 0.0f;
    created.caretOffsetY = 0.0f;
    created.hasExplicitCaretY = false;
    created.selectionStartX = 0.0f;
    created.selectionEndX = 0.0f;
    created.hasTextSelection = false;
    created.imeStartX = 0.0f;
    created.imeEndX = 0.0f;
    created.hasImeComposition = false;
    created.iconKind = IconKind::None;
    created.svgPath.clear();
    created.svgDocKey = 0;
    created.svgFilled = false;
    created.svgViewBox = 24.0f;
    created.iconStrokeWidth = 2.0f;
    created.spinnerAngle = 0.0f;
    created.windowHitZone = WindowHitZone::Client;
    created.scrollOffset = Vec2();
    created.maxScroll = Vec2();
    created.contentExtent = Vec2();
    created.borderBox = Rect();
    created.contentBox = Rect();
    created.clipBox = Rect();
    created.hasClip = false;
    created.animatedWidth.reset();
    created.animatedHeight.reset();
    created.resolvedGridTrackOffsets.clear();
    created.resolvedGridTrackWidths.clear();

    if (parent != kInvalidNode && static_cast<size_t>(parent) < _nodeCount) {
        LayoutNode& parentNode = _nodes[static_cast<size_t>(parent)];
        parentNode.children.push_back(id);
        const Style* parentDef = resolveDefaultStylePtr(parentNode);
        created.hasAncestorChildRules = parentNode.hasAncestorChildRules ||
            parentNode.declaredStyle.hasChildRules() ||
            (parentDef != nullptr && parentDef->hasChildRules());
    }
    return id;
}

NodeId LayoutEngine::addNode(
    NodeId parent,
    WidgetType widgetType,
    const Style& declaredStyle,
    uint64_t stableKey,
    const Style& defaultStyle) {
    const NodeId id = addNode(parent, widgetType, declaredStyle, stableKey);
    if (!defaultStyle.isEmpty()) {
        const uint32_t defIndex = static_cast<uint32_t>(_ownedDefaultStyles.size());
        _ownedDefaultStyles.push_back(defaultStyle);
        _nodes[static_cast<size_t>(id)].ownedDefaultIndex = defIndex;
    }
    return id;
}

NodeId LayoutEngine::addNodeWithDefault(
    NodeId parent,
    WidgetType widgetType,
    const Style& declaredStyle,
    uint64_t stableKey,
    const Style& persistentDefaultStyle) {
    const NodeId id = addNode(parent, widgetType, declaredStyle, stableKey);
    if (!persistentDefaultStyle.isEmpty()) {
        _nodes[static_cast<size_t>(id)].sharedDefaultStyle = &persistentDefaultStyle;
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
    return std::span<const LayoutNode>(_nodes.data(), _nodeCount);
}

std::span<LayoutNode> LayoutEngine::nodesMutable() {
    return std::span<LayoutNode>(_nodes.data(), _nodeCount);
}

void LayoutEngine::compute(
    const Vec2& viewportSize,
    float rootFontSize,
    const StyleStore& store,
    FontAtlas& fontAtlas,
    TextLayoutCache* textCache,
    uint64_t frameIndex) {
    if (_nodeCount == 0) {
        return;
    }

    if (_effectiveStyles.size() < _nodeCount) {
        _effectiveStyles.resize(_nodeCount);
    }
    if (_textMeasures.size() < _nodeCount) {
        _textMeasures.resize(_nodeCount);
    }
    for (size_t i = 0; i < _nodeCount; i++) {
        _textMeasures[i].isValid = false;
    }
    _effectiveStylePtrs.assign(_nodeCount, CachedStyleRef{});
    _resolveStates.assign(_nodeCount, ResolveState());
    _measureEntries.assign(_nodeCount, MeasureEntry());
    _gridTemplateCount = 0;
    if (_rareArena.bytesUsed() > 0) {
        _rareArena.reset();
    }
    _hasAnchorCandidates = false;
    _hasScrollNodes = false;

    SolveEnv env;
    env.viewportSize = viewportSize;
    env.rootFontSize = rootFontSize;
    env.store = &store;
    env.fontAtlas = &fontAtlas;
    env.textCache = textCache;
    env.frameIndex = frameIndex;

    for (NodeId i = 0; i < static_cast<NodeId>(_nodeCount); i++) {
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

    applyAnchorPositioning(viewportSize);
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
        state.parentEpoch == parentEpoch &&
        (!state.dependsOnParentWidth || state.parentSize.x == parentContentSize.x) &&
        (!state.dependsOnParentHeight || state.parentSize.y == parentContentSize.y) &&
        (!state.dependsOnContainerSize ||
            (state.containerWidth == containerWidth && state.containerHeight == containerHeight))) {
        return;
    }
    state.isValid = true;
    state.dependsOnContainerSize = false;
    state.dependsOnParentWidth = false;
    state.dependsOnParentHeight = false;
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
    ctx.arena = &_rareArena;
    ctx.gridTemplates = &_gridTemplates;
    ctx.gridTemplateCount = &_gridTemplateCount;
    ctx.outUsedContainerSize = &state.dependsOnContainerSize;
    ctx.outUsedParentWidth = &state.dependsOnParentWidth;
    ctx.outUsedParentHeight = &state.dependsOnParentHeight;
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

    ComputedStyle::resolveInto(effectiveDeclaration(id), parentComputed, ctx, target.computed);
    if (target.computed.rare->boxSizing == BoxSizing::ContentBox) {
        const float frameW = horizontalFrameThickness(target.computed);
        const float frameH = verticalFrameThickness(target.computed);
        if (target.computed.width.has_value()) {
            *target.computed.width += frameW;
        }
        if (target.computed.minWidth > 0.0f) {
            target.computed.minWidth += frameW;
        }
        if (target.computed.maxWidth.has_value()) {
            *target.computed.maxWidth += frameW;
        }
        if (target.computed.height.has_value()) {
            *target.computed.height += frameH;
        }
        if (target.computed.minHeight > 0.0f) {
            target.computed.minHeight += frameH;
        }
        if (target.computed.maxHeight.has_value()) {
            *target.computed.maxHeight += frameH;
        }
    }
    if (target.animatedWidth.has_value()) {
        target.computed.width = *target.animatedWidth;
        target.computed.minWidth = 0.0f;
        target.computed.maxWidth.reset();
    }
    if (target.animatedHeight.has_value()) {
        target.computed.height = *target.animatedHeight;
        target.computed.minHeight = 0.0f;
        target.computed.maxHeight.reset();
    }
    const OverflowMode ovX = target.computed.rare->overflowX.value_or(target.computed.rare->overflow);
    const OverflowMode ovY = target.computed.rare->overflowY.value_or(target.computed.rare->overflow);
    if (ovX == OverflowMode::Scroll || ovY == OverflowMode::Scroll) {
        _hasScrollNodes = true;
    }
    if (!target.computed.rare->anchorName.empty() ||
        !target.computed.rare->positionAnchor.empty()) {
        _hasAnchorCandidates = true;
    }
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
    const float probeW = current.computed.width.value_or(availableWidth);
    const float probeH = current.computed.height.value_or(availableHeight);
    if ((probeW > 0.0f || probeH > 0.0f) && effectiveDeclaration(id).hasConditionalRules()) {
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

    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return Vec2(0.0f, 0.0f);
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
    if (!current.richSpans.empty() && env.fontAtlas != nullptr) {
        const RichTextLayoutResult rich = TextLayout::buildRich(
            *env.fontAtlas,
            current.richSpans,
            contentMaxWidth);
        contentSize.x = std::max(contentSize.x, rich.measuredSize.x);
        contentSize.y = std::max(contentSize.y, rich.measuredSize.y);
    } else if (!current.textContent.empty() && env.fontAtlas != nullptr) {
        const Vec2 textSize = measureText(id, contentMaxWidth, env);
        contentSize.x = std::max(contentSize.x, textSize.x);
        contentSize.y = std::max(contentSize.y, textSize.y);
    }

    if (!current.children.empty()) {
        const Vec2 childParentHint(
            contentMaxWidth > 0.0f ? contentMaxWidth : availableWidth,
            availableHeight > 0.0f ? std::max(0.0f, availableHeight - frameH) : 0.0f);

        const size_t outersBase = _scratchChildOuters.size();
        const size_t spansBase = _scratchChildColSpans.size();

        const bool isGrid = current.computed.display == DisplayMode::Grid;
        int gridCols = 1;
        float gridCellHintW = childParentHint.x;
        if (isGrid) {
            const GridTemplate defaultGrid = repeat(1, fr(1.0f));
            const int32_t gIdx = current.computed.rare->gridTemplateIndex;
            const GridTemplate& tmpl = (gIdx >= 0 && static_cast<size_t>(gIdx) < _gridTemplateCount)
                ? _gridTemplates[static_cast<size_t>(gIdx)]
                : defaultGrid;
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

        const size_t childCount = current.children.size();
        for (size_t ci = 0; ci < childCount; ci++) {
            const NodeId childId = _nodes[static_cast<size_t>(id)].children[ci];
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
            if (isGrid && child.computed.rare->columnStart > 0 &&
                child.computed.rare->columnEnd > child.computed.rare->columnStart) {
                span = std::min(gridCols, child.computed.rare->columnEnd - child.computed.rare->columnStart);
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
            const LayoutNode& settledChild = _nodes[static_cast<size_t>(childId)];
            _scratchChildOuters.push_back(Vec2(
                childBorder.x + settledChild.computed.margin.horizontal(),
                childBorder.y + settledChild.computed.margin.vertical()));
            _scratchChildColSpans.push_back(span);
        }

        const size_t outerCount = _scratchChildOuters.size() - outersBase;
        float accumWidth = 0.0f;
        float accumHeight = 0.0f;
        if (isGrid && outerCount > 0) {
            int colCursor = 0;
            float rowMaxH = 0.0f;
            float rowW = 0.0f;
            int rowCount = 0;
            for (size_t i = 0; i < outerCount; i++) {
                const int span = _scratchChildColSpans[spansBase + i];
                const Vec2 outer = _scratchChildOuters[outersBase + i];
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
                rowW += outer.x;
                rowMaxH = std::max(rowMaxH, outer.y);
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
            if (current.computed.flexWrap && contentMaxWidth > 0.0f && outerCount > 0) {
                float lineW = 0.0f;
                float lineH = 0.0f;
                int lineCount = 0;
                for (size_t i = 0; i < outerCount; i++) {
                    const Vec2 outer = _scratchChildOuters[outersBase + i];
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
                for (size_t i = 0; i < outerCount; i++) {
                    const Vec2 outer = _scratchChildOuters[outersBase + i];
                    accumWidth += outer.x;
                    accumHeight = std::max(accumHeight, outer.y);
                }
                if (outerCount > 1) {
                    accumWidth += current.computed.columnGap *
                        static_cast<float>(outerCount - 1);
                }
            }
        } else {
            for (size_t i = 0; i < outerCount; i++) {
                const Vec2 outer = _scratchChildOuters[outersBase + i];
                accumWidth = std::max(accumWidth, outer.x);
                accumHeight += outer.y;
            }
            if (outerCount > 1) {
                accumHeight += current.computed.rowGap *
                    static_cast<float>(outerCount - 1);
            }
        }

        _scratchChildOuters.resize(outersBase);
        _scratchChildColSpans.resize(spansBase);
        contentSize.x = std::max(contentSize.x, accumWidth);
        contentSize.y = std::max(contentSize.y, accumHeight);
    }

    float borderW = current.computed.width.value_or(contentSize.x + frameW);
    float borderH = current.computed.height.value_or(contentSize.y + frameH);

    if (current.computed.rare->aspectRatio.has_value() && *current.computed.rare->aspectRatio > 0.0f) {
        const float ratio = *current.computed.rare->aspectRatio;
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
        const LayoutNode& parentNode = _nodes[static_cast<size_t>(current.parent)];
        const Rect& parentRef = current.computed.positionMode == PositionMode::Absolute
            ? parentNode.borderBox
            : parentNode.contentBox;
        resolveNodeStyle(
            id,
            Vec2(parentRef.width, parentRef.height),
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

    if (current.computed.rare->aspectRatio.has_value() &&
        *current.computed.rare->aspectRatio > 0.0f &&
        !current.computed.height.has_value() &&
        current.borderBox.width > 0.0f &&
        current.children.empty()) {
        current.borderBox.height = clampDimension(
            current.borderBox.width / (*current.computed.rare->aspectRatio),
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

    const size_t flowBase = _scratchFlowChildren.size();
    const size_t absBase = _scratchAbsoluteChildren.size();

    const Vec2 contentSize(current.contentBox.width, current.contentBox.height);
    const size_t childCount = current.children.size();
    for (size_t ci = 0; ci < childCount; ci++) {
        const NodeId childId = _nodes[static_cast<size_t>(id)].children[ci];
        resolveNodeStyle(childId, contentSize, contentSize.x, contentSize.y, env);
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
        if (!child.computed.visible || child.computed.display == DisplayMode::None) {
            continue;
        }
        if (child.computed.positionMode == PositionMode::Absolute) {
            _scratchAbsoluteChildren.push_back(childId);
        } else {
            _scratchFlowChildren.push_back(childId);
        }
    }

    const size_t flowCount = _scratchFlowChildren.size() - flowBase;
    if (flowCount > 0) {
        bool hasNonZeroOrder = false;
        for (size_t fi = 0; fi < flowCount; fi++) {
            const NodeId childId = _scratchFlowChildren[flowBase + fi];
            if (_nodes[static_cast<size_t>(childId)].computed.rare->order != 0) {
                hasNonZeroOrder = true;
                break;
            }
        }
        if (hasNonZeroOrder) {
            std::stable_sort(
                _scratchFlowChildren.begin() + static_cast<ptrdiff_t>(flowBase),
                _scratchFlowChildren.end(),
                [this](NodeId a, NodeId b) {
                    return _nodes[static_cast<size_t>(a)].computed.rare->order <
                        _nodes[static_cast<size_t>(b)].computed.rare->order;
                });
        }
        if (_nodes[static_cast<size_t>(id)].computed.display == DisplayMode::Grid) {
            layoutGridChildren(id, flowBase, flowCount, env);
        } else {
            layoutFlexChildren(id, flowBase, flowCount, env);
        }
    }

    const size_t absCount = _scratchAbsoluteChildren.size() - absBase;
    for (size_t ai = 0; ai < absCount; ai++) {
        layoutAbsoluteChild(id, _scratchAbsoluteChildren[absBase + ai], env);
    }

    _scratchFlowChildren.resize(flowBase);
    _scratchAbsoluteChildren.resize(absBase);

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
    const OverflowMode effOvX = mutableSettled.computed.rare->overflowX.value_or(
        mutableSettled.computed.rare->overflow);
    const OverflowMode effOvY = mutableSettled.computed.rare->overflowY.value_or(
        mutableSettled.computed.rare->overflow);
    mutableSettled.contentExtent = Vec2(
        std::max(0.0f, maxRight - mutableSettled.contentBox.x),
        std::max(0.0f, maxBottom - mutableSettled.contentBox.y));
    mutableSettled.maxScroll = Vec2(
        effOvX == OverflowMode::Scroll
            ? std::max(0.0f, mutableSettled.contentExtent.x - mutableSettled.contentBox.width)
            : 0.0f,
        effOvY == OverflowMode::Scroll
            ? std::max(0.0f, mutableSettled.contentExtent.y - mutableSettled.contentBox.height)
            : 0.0f);
    if (effOvX == OverflowMode::Scroll) {
        mutableSettled.scrollOffset.x = std::clamp(
            mutableSettled.scrollOffset.x,
            0.0f,
            mutableSettled.maxScroll.x);
    }
    if (effOvY == OverflowMode::Scroll) {
        mutableSettled.scrollOffset.y = std::clamp(
            mutableSettled.scrollOffset.y,
            0.0f,
            mutableSettled.maxScroll.y);
    }
}

void LayoutEngine::layoutFlexChildren(
    NodeId parentId,
    size_t flowFirst,
    size_t flowCount,
    const SolveEnv& env) {
    const LayoutNode& parentNode = _nodes[static_cast<size_t>(parentId)];
    const bool isRow = parentNode.computed.flexDirection == FlexDirection::Row ||
        parentNode.computed.flexDirection == FlexDirection::RowReverse;
    const bool isReverse = parentNode.computed.flexDirection == FlexDirection::RowReverse ||
        parentNode.computed.flexDirection == FlexDirection::ColumnReverse;
    const Rect content = parentNode.contentBox;
    const float mainAvailable = isRow ? content.width : content.height;
    const float crossAvailable = isRow ? content.height : content.width;
    const float mainGap = isRow ? parentNode.computed.columnGap : parentNode.computed.rowGap;
    const float crossGap = isRow ? parentNode.computed.rowGap : parentNode.computed.columnGap;

    const size_t itemsBase = _scratchFlexItems.size();
    for (size_t fi = 0; fi < flowCount; fi++) {
        const NodeId childId = _scratchFlowChildren[flowFirst + fi];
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
        const LayoutNode& measuredChild = _nodes[static_cast<size_t>(childId)];

        FlexItemScratch item;
        item.id = childId;
        item.baseMain = isRow ? intrinsic.x : intrinsic.y;
        item.baseCross = isRow ? intrinsic.y : intrinsic.x;
        if (measuredChild.computed.rare->flexBasis.isSet()) {
            LengthEvalContext basisEval;
            basisEval.parentExtent = mainAvailable;
            basisEval.fontSize = measuredChild.computed.fontSize;
            basisEval.rootFontSize = env.rootFontSize;
            basisEval.viewportSize = env.viewportSize;
            basisEval.store = env.store;
            const float basisPx = std::max(
                0.0f,
                measuredChild.computed.rare->flexBasis.resolve(basisEval, item.baseMain));
            item.baseMain = isRow
                ? clampDimension(basisPx, measuredChild.computed.minWidth, measuredChild.computed.maxWidth)
                : clampDimension(basisPx, measuredChild.computed.minHeight, measuredChild.computed.maxHeight);
        } else if (measuredChild.computed.flexGrow > 0.0f &&
            measuredChild.computed.rare->overflow == OverflowMode::Scroll) {
            const bool hasExplicitMain = isRow
                ? measuredChild.computed.width.has_value()
                : measuredChild.computed.height.has_value();
            if (!hasExplicitMain) {
                item.baseMain = isRow
                    ? clampDimension(0.0f, measuredChild.computed.minWidth, measuredChild.computed.maxWidth)
                    : clampDimension(0.0f, measuredChild.computed.minHeight, measuredChild.computed.maxHeight);
            }
        }
        if (measuredChild.textContent.empty()) {
            item.baseline = item.baseCross;
        } else {
            item.baseline = measuredChild.computed.effectiveBorderTop() +
                measuredChild.computed.padding.top +
                measuredChild.computed.fontSize * 0.8f;
        }
        item.resolvedMain = item.baseMain;
        item.resolvedCross = item.baseCross;
        item.marginMainStart = isRow ? measuredChild.computed.margin.left : measuredChild.computed.margin.top;
        item.marginMainEnd = isRow ? measuredChild.computed.margin.right : measuredChild.computed.margin.bottom;
        item.marginCrossStart = isRow ? measuredChild.computed.margin.top : measuredChild.computed.margin.left;
        item.marginCrossEnd = isRow ? measuredChild.computed.margin.bottom : measuredChild.computed.margin.right;
        item.autoMainStart = isRow ? measuredChild.computed.marginLeftAuto : measuredChild.computed.marginTopAuto;
        item.autoMainEnd = isRow ? measuredChild.computed.marginRightAuto : measuredChild.computed.marginBottomAuto;
        item.autoCrossStart = isRow ? measuredChild.computed.marginTopAuto : measuredChild.computed.marginLeftAuto;
        item.autoCrossEnd = isRow ? measuredChild.computed.marginBottomAuto : measuredChild.computed.marginRightAuto;
        item.grow = measuredChild.computed.flexGrow;
        item.shrink = measuredChild.computed.flexShrink;
        _scratchFlexItems.push_back(item);
    }

    const size_t itemCount = _scratchFlexItems.size() - itemsBase;
    const size_t linesBase = _scratchFlexLines.size();
    if (!parentNode.computed.flexWrap || mainAvailable <= 0.0f) {
        _scratchFlexLines.push_back(FlexLineScratch{itemsBase, itemCount, 0.0f});
    } else {
        size_t startIdx = 0;
        float runningMain = 0.0f;
        for (size_t i = 0; i < itemCount; i++) {
            const FlexItemScratch& it = _scratchFlexItems[itemsBase + i];
            const float itemOuterMain = it.baseMain + it.marginMainStart + it.marginMainEnd;
            const float gapBefore = (i > startIdx) ? mainGap : 0.0f;
            if (i > startIdx && runningMain + gapBefore + itemOuterMain > mainAvailable) {
                _scratchFlexLines.push_back(FlexLineScratch{itemsBase + startIdx, i - startIdx, 0.0f});
                startIdx = i;
                runningMain = itemOuterMain;
            } else {
                runningMain += gapBefore + itemOuterMain;
            }
        }
        if (startIdx < itemCount) {
            _scratchFlexLines.push_back(FlexLineScratch{itemsBase + startIdx, itemCount - startIdx, 0.0f});
        }
    }

    const size_t lineCount = _scratchFlexLines.size() - linesBase;
    for (size_t lineOffset = 0; lineOffset < lineCount; lineOffset++) {
        FlexLineScratch& line = _scratchFlexLines[linesBase + lineOffset];
        float usedMain = 0.0f;
        float totalGrow = 0.0f;
        float totalShrinkWeight = 0.0f;
        int autoMainMargins = 0;

        for (size_t k = 0; k < line.count; k++) {
            const FlexItemScratch& item = _scratchFlexItems[line.first + k];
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

        const bool allowsShrink = parentNode.computed.rare->overflow != OverflowMode::Scroll;
        const float freeSpace = mainAvailable - usedMain;
        if (freeSpace > 0.0f && totalGrow > 0.0f && autoMainMargins == 0) {
            const size_t frozenBase = _scratchFlexFrozen.size();
            _scratchFlexFrozen.resize(frozenBase + line.count, 0u);
            for (size_t k = 0; k < line.count; k++) {
                if (_scratchFlexItems[line.first + k].grow <= 0.0f) {
                    _scratchFlexFrozen[frozenBase + k] = 1u;
                }
            }
            for (size_t pass = 0; pass < line.count; pass++) {
                float activeGrow = 0.0f;
                float currentUsed = line.count > 1
                    ? mainGap * static_cast<float>(line.count - 1)
                    : 0.0f;
                for (size_t k = 0; k < line.count; k++) {
                    const FlexItemScratch& item = _scratchFlexItems[line.first + k];
                    const bool isFrozen = _scratchFlexFrozen[frozenBase + k] != 0u;
                    currentUsed += (isFrozen ? item.resolvedMain : item.baseMain) +
                        item.marginMainStart + item.marginMainEnd;
                    if (!isFrozen) {
                        activeGrow += item.grow;
                    }
                }
                const float remFree = mainAvailable - currentUsed;
                if (remFree <= 0.0f || activeGrow <= 0.0f) {
                    break;
                }
                bool newlyFrozen = false;
                for (size_t k = 0; k < line.count; k++) {
                    if (_scratchFlexFrozen[frozenBase + k] != 0u) {
                        continue;
                    }
                    FlexItemScratch& item = _scratchFlexItems[line.first + k];
                    const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
                    const float target = item.baseMain + remFree * (item.grow / activeGrow);
                    const float clamped = isRow
                        ? clampDimension(target, child.computed.minWidth, child.computed.maxWidth)
                        : clampDimension(target, child.computed.minHeight, child.computed.maxHeight);
                    item.resolvedMain = clamped;
                    if (std::fabs(clamped - target) > 0.001f) {
                        _scratchFlexFrozen[frozenBase + k] = 1u;
                        newlyFrozen = true;
                    }
                }
                if (!newlyFrozen) {
                    break;
                }
            }
            _scratchFlexFrozen.resize(frozenBase);
        } else if (allowsShrink && freeSpace < 0.0f && totalShrinkWeight > 0.0f && mainAvailable > 0.0f) {
            const size_t frozenBase = _scratchFlexFrozen.size();
            _scratchFlexFrozen.resize(frozenBase + line.count, 0u);
            for (size_t k = 0; k < line.count; k++) {
                if (_scratchFlexItems[line.first + k].shrink <= 0.0f) {
                    _scratchFlexFrozen[frozenBase + k] = 1u;
                }
            }
            for (size_t pass = 0; pass < line.count; pass++) {
                float activeShrinkWeight = 0.0f;
                float currentUsed = line.count > 1
                    ? mainGap * static_cast<float>(line.count - 1)
                    : 0.0f;
                for (size_t k = 0; k < line.count; k++) {
                    const FlexItemScratch& item = _scratchFlexItems[line.first + k];
                    const bool isFrozen = _scratchFlexFrozen[frozenBase + k] != 0u;
                    currentUsed += (isFrozen ? item.resolvedMain : item.baseMain) +
                        item.marginMainStart + item.marginMainEnd;
                    if (!isFrozen) {
                        activeShrinkWeight += item.shrink * std::max(1.0f, item.baseMain);
                    }
                }
                const float deficit = currentUsed - mainAvailable;
                if (deficit <= 0.0f || activeShrinkWeight <= 0.0f) {
                    break;
                }
                bool newlyFrozen = false;
                for (size_t k = 0; k < line.count; k++) {
                    if (_scratchFlexFrozen[frozenBase + k] != 0u) {
                        continue;
                    }
                    FlexItemScratch& item = _scratchFlexItems[line.first + k];
                    const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
                    const float share =
                        (item.shrink * std::max(1.0f, item.baseMain)) / activeShrinkWeight;
                    const float rawTarget = item.baseMain - deficit * share;
                    const float target = std::max(0.0f, rawTarget);
                    const float clamped = isRow
                        ? clampDimension(target, child.computed.minWidth, child.computed.maxWidth)
                        : clampDimension(target, child.computed.minHeight, child.computed.maxHeight);
                    item.resolvedMain = clamped;
                    if (std::fabs(clamped - rawTarget) > 0.001f) {
                        _scratchFlexFrozen[frozenBase + k] = 1u;
                        newlyFrozen = true;
                    }
                }
                if (!newlyFrozen) {
                    break;
                }
            }
            _scratchFlexFrozen.resize(frozenBase);
        }

        if (isRow) {
            for (size_t k = 0; k < line.count; k++) {
                FlexItemScratch& item = _scratchFlexItems[line.first + k];
                if (std::fabs(item.resolvedMain - item.baseMain) > 0.5f) {
                    const Vec2 remeasured = measureIntrinsicBorderSize(
                        item.id,
                        item.resolvedMain,
                        crossAvailable,
                        env);
                    item.baseCross = remeasured.y;
                    item.resolvedCross = remeasured.y;
                    if (_nodes[static_cast<size_t>(item.id)].textContent.empty()) {
                        item.baseline = item.baseCross;
                    }
                }
            }
        }

        float maxCross = 0.0f;
        float maxAscent = 0.0f;
        float maxDescent = 0.0f;
        for (size_t k = 0; k < line.count; k++) {
            const FlexItemScratch& item = _scratchFlexItems[line.first + k];
            const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
            const AlignMode crossAlign = child.computed.alignSelf.value_or(parentNode.computed.alignItems);
            if (isRow && crossAlign == AlignMode::Baseline) {
                const float ascent = item.marginCrossStart + item.baseline;
                const float descent = std::max(0.0f, item.baseCross - item.baseline) + item.marginCrossEnd;
                maxAscent = std::max(maxAscent, ascent);
                maxDescent = std::max(maxDescent, descent);
            }
            maxCross = std::max(
                maxCross,
                item.baseCross + item.marginCrossStart + item.marginCrossEnd);
        }
        maxCross = std::max(maxCross, maxAscent + maxDescent);
        line.lineMaxBaseline = maxAscent;
        line.lineCrossSize = (lineCount == 1 && crossAvailable > 0.0f)
            ? std::max(maxCross, crossAvailable)
            : maxCross;
    }

    float crossCursor = isRow ? content.y : content.x;
    for (size_t lineIdx = 0; lineIdx < lineCount; lineIdx++) {
        const size_t lineFirst = _scratchFlexLines[linesBase + lineIdx].first;
        const size_t lineItemCount = _scratchFlexLines[linesBase + lineIdx].count;
        const float lineCrossSize = _scratchFlexLines[linesBase + lineIdx].lineCrossSize;
        const float lineMaxBaseline = _scratchFlexLines[linesBase + lineIdx].lineMaxBaseline;
        if (lineIdx > 0) {
            crossCursor += crossGap;
        }

        float totalResolvedMain = 0.0f;
        int autoMainCount = 0;
        for (size_t k = 0; k < lineItemCount; k++) {
            const FlexItemScratch& item = _scratchFlexItems[lineFirst + k];
            totalResolvedMain += item.resolvedMain + item.marginMainStart + item.marginMainEnd;
            if (item.autoMainStart) {
                autoMainCount += 1;
            }
            if (item.autoMainEnd) {
                autoMainCount += 1;
            }
        }
        if (lineItemCount > 1) {
            totalResolvedMain += mainGap * static_cast<float>(lineItemCount - 1);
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
                if (lineItemCount > 1) {
                    extraBetween = leftoverMain / static_cast<float>(lineItemCount - 1);
                }
                break;
            case JustifyContent::SpaceAround:
                if (lineItemCount > 0) {
                    extraBetween = leftoverMain / static_cast<float>(lineItemCount);
                    mainOffset = extraBetween * 0.5f;
                }
                break;
            case JustifyContent::SpaceEvenly:
                if (lineItemCount > 0) {
                    extraBetween = leftoverMain / static_cast<float>(lineItemCount + 1);
                    mainOffset = extraBetween;
                }
                break;
            }
        }

        float mainCursor = isReverse
            ? ((isRow ? content.right() : content.bottom()) - mainOffset)
            : ((isRow ? content.x : content.y) + mainOffset);

        for (size_t k = 0; k < lineItemCount; k++) {
            FlexItemScratch item = _scratchFlexItems[lineFirst + k];
            const LayoutNode& child = _nodes[static_cast<size_t>(item.id)];
            const AlignMode crossAlign =
                child.computed.alignSelf.value_or(parentNode.computed.alignItems);

            const bool hasExplicitCross = isRow
                ? child.computed.height.has_value()
                : child.computed.width.has_value();

            float crossSize = item.resolvedCross;
            const float availCrossForItem = std::max(
                0.0f,
                lineCrossSize - item.marginCrossStart - item.marginCrossEnd);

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
                lineCrossSize - crossSize - item.marginCrossStart - item.marginCrossEnd);

            if (item.autoCrossStart && item.autoCrossEnd) {
                crossPos = crossCursor + freeCross * 0.5f;
            } else if (item.autoCrossStart) {
                crossPos = crossCursor + lineCrossSize - crossSize - item.marginCrossEnd;
            } else if (crossAlign == AlignMode::Center) {
                crossPos = crossCursor + item.marginCrossStart + freeCross * 0.5f;
            } else if (crossAlign == AlignMode::End) {
                crossPos = crossCursor + item.marginCrossStart + freeCross;
            } else if (isRow && crossAlign == AlignMode::Baseline) {
                crossPos = crossCursor + std::max(item.marginCrossStart, lineMaxBaseline - item.baseline);
            }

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

            if (isReverse) {
                mainCursor -= item.autoMainEnd ? autoMainShare : item.marginMainEnd;
                mainCursor -= item.resolvedMain;
            } else {
                mainCursor += item.autoMainStart ? autoMainShare : item.marginMainStart;
            }

            const Rect childBorderBox = isRow
                ? Rect(mainCursor, crossPos, item.resolvedMain, crossSize)
                : Rect(crossPos, mainCursor, crossSize, item.resolvedMain);

            layoutSubtree(item.id, childBorderBox, env);

            if (isReverse) {
                mainCursor -= item.autoMainStart ? autoMainShare : item.marginMainStart;
                if (k + 1 < lineItemCount) {
                    mainCursor -= mainGap + extraBetween;
                }
            } else {
                mainCursor += item.resolvedMain + (item.autoMainEnd ? autoMainShare : item.marginMainEnd);
                if (k + 1 < lineItemCount) {
                    mainCursor += mainGap + extraBetween;
                }
            }
        }

        crossCursor += lineCrossSize;
    }

    _scratchFlexLines.resize(linesBase);
    _scratchFlexItems.resize(itemsBase);
}

void LayoutEngine::layoutGridChildren(
    NodeId parentId,
    size_t flowFirst,
    size_t flowCount,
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

    const size_t offsetsBase = _scratchGridOffsets.size();
    const size_t widthsBase = _scratchGridWidths.size();

    const GridTemplate defaultGrid = repeat(1, fr(1.0f));
    const int32_t gIdx = parentNode.computed.rare->gridTemplateIndex;
    const GridTemplate& tmpl = (gIdx >= 0 && static_cast<size_t>(gIdx) < _gridTemplateCount)
        ? _gridTemplates[static_cast<size_t>(gIdx)]
        : defaultGrid;
    if (tmpl.subgrid && parentNode.parent != kInvalidNode) {
        const LayoutNode& ancestor = _nodes[static_cast<size_t>(parentNode.parent)];
        if (!ancestor.resolvedGridTrackWidths.empty()) {
            const int startCol = std::max(1, parentNode.computed.rare->columnStart);
            const int endCol = parentNode.computed.rare->columnEnd > startCol
                ? parentNode.computed.rare->columnEnd
                : static_cast<int>(ancestor.resolvedGridTrackWidths.size()) + 1;
            const int clampedStart = std::min(
                startCol - 1,
                static_cast<int>(ancestor.resolvedGridTrackWidths.size()) - 1);
            const int clampedEnd = std::min(
                endCol - 1,
                static_cast<int>(ancestor.resolvedGridTrackWidths.size()));
            const float baseX = ancestor.resolvedGridTrackOffsets[static_cast<size_t>(clampedStart)];
            for (int c = clampedStart; c < clampedEnd; c++) {
                _scratchGridOffsets.push_back(
                    content.x + (ancestor.resolvedGridTrackOffsets[static_cast<size_t>(c)] - baseX));
                _scratchGridWidths.push_back(ancestor.resolvedGridTrackWidths[static_cast<size_t>(c)]);
            }
        }
    }

    if (_scratchGridWidths.size() == widthsBase) {
        const size_t tracksBase = _scratchGridTracks.size();
        if (tmpl.autoFill) {
            const float minTrack = std::max(1.0f, tmpl.repeatedTrack.minLength.resolve(eval, 160.0f));
            int count = 1;
            if (content.width > minTrack) {
                count = std::max(
                    1,
                    static_cast<int>(std::floor((content.width + colGap) / (minTrack + colGap))));
            }
            if (tmpl.autoFit && flowCount > 0) {
                count = std::min(count, static_cast<int>(flowCount));
            }
            _scratchGridTracks.insert(
                _scratchGridTracks.end(),
                static_cast<size_t>(count),
                tmpl.repeatedTrack);
        } else if (!tmpl.tracks.empty()) {
            _scratchGridTracks.insert(
                _scratchGridTracks.end(),
                tmpl.tracks.begin(),
                tmpl.tracks.end());
        } else {
            _scratchGridTracks.push_back(fr(1.0f));
        }

        const size_t colCount = _scratchGridTracks.size() - tracksBase;
        _scratchGridWidths.resize(widthsBase + colCount, 0.0f);
        const float totalGaps = colCount > 1
            ? colGap * static_cast<float>(colCount - 1)
            : 0.0f;

        float fixedSum = 0.0f;
        float fractionSum = 0.0f;
        for (size_t i = 0; i < colCount; i++) {
            const GridTrack& tr = _scratchGridTracks[tracksBase + i];
            if (tr.unit == TrackUnit::Fixed || (tr.unit == TrackUnit::MinMax && tr.fraction <= 0.0f)) {
                const float minPx = tr.minLength.isSet() ? tr.minLength.resolve(eval, 0.0f) : 0.0f;
                const float maxPx = tr.maxLength.isSet()
                    ? tr.maxLength.resolve(eval, minPx)
                    : minPx;
                const float resolvedPx = tr.unit == TrackUnit::MinMax ? std::max(minPx, maxPx) : maxPx;
                _scratchGridWidths[widthsBase + i] = std::max(0.0f, resolvedPx);
                fixedSum += _scratchGridWidths[widthsBase + i];
            } else {
                const float minPx = tr.minLength.isSet() ? tr.minLength.resolve(eval, 0.0f) : 0.0f;
                _scratchGridWidths[widthsBase + i] = std::max(0.0f, minPx);
                fixedSum += _scratchGridWidths[widthsBase + i];
                fractionSum += std::max(0.0f, tr.fraction);
            }
        }

        const float remaining = std::max(0.0f, content.width - totalGaps - fixedSum);
        if (remaining > 0.0f && fractionSum > 0.0f) {
            for (size_t i = 0; i < colCount; i++) {
                if (_scratchGridTracks[tracksBase + i].fraction > 0.0f) {
                    _scratchGridWidths[widthsBase + i] +=
                        remaining * (_scratchGridTracks[tracksBase + i].fraction / fractionSum);
                }
            }
        }

        _scratchGridOffsets.resize(offsetsBase + colCount, content.x);
        float runningX = content.x;
        for (size_t i = 0; i < colCount; i++) {
            _scratchGridOffsets[offsetsBase + i] = runningX;
            runningX += _scratchGridWidths[widthsBase + i] + colGap;
        }
        _scratchGridTracks.resize(tracksBase);
    }

    const size_t numColsSize = _scratchGridWidths.size() - widthsBase;
    parentNode.resolvedGridTrackOffsets.assign(
        _scratchGridOffsets.begin() + static_cast<ptrdiff_t>(offsetsBase),
        _scratchGridOffsets.end());
    parentNode.resolvedGridTrackWidths.assign(
        _scratchGridWidths.begin() + static_cast<ptrdiff_t>(widthsBase),
        _scratchGridWidths.end());

    const int numCols = static_cast<int>(numColsSize);
    const size_t occBase = _scratchGridOccupied.size();
    int occupiedRows = 0;
    const auto ensureRows = [&](int rowCount) {
        if (rowCount > occupiedRows) {
            occupiedRows = rowCount;
            _scratchGridOccupied.resize(
                occBase + static_cast<size_t>(occupiedRows) * numColsSize,
                0u);
        }
    };

    const auto regionFree = [&](int r, int c, int rSpan, int cSpan) {
        ensureRows(r + rSpan);
        for (int rr = r; rr < r + rSpan; rr++) {
            for (int cc = c; cc < c + cSpan; cc++) {
                if (_scratchGridOccupied[occBase + static_cast<size_t>(rr) * numColsSize +
                        static_cast<size_t>(cc)] != 0u) {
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
                _scratchGridOccupied[occBase + static_cast<size_t>(rr) * numColsSize +
                    static_cast<size_t>(cc)] = 1u;
            }
        }
    };

    const size_t placementsBase = _scratchGridPlacements.size();
    int autoCursorRow = 0;
    int autoCursorCol = 0;
    int maxRowEnd = 0;

    for (size_t fi = 0; fi < flowCount; fi++) {
        const NodeId childId = _scratchFlowChildren[flowFirst + fi];
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];

        int explicitColStart = child.computed.rare->columnStart > 0 ? child.computed.rare->columnStart - 1 : -1;
        int colSpan = std::max(1, child.computed.rare->columnSpan);
        if (child.computed.rare->columnStart > 0 &&
            child.computed.rare->columnEnd > child.computed.rare->columnStart) {
            colSpan = child.computed.rare->columnEnd - child.computed.rare->columnStart;
        }
        colSpan = std::clamp(colSpan, 1, numCols);
        if (explicitColStart >= 0) {
            explicitColStart = std::min(explicitColStart, numCols - colSpan);
        }

        int explicitRowStart = child.computed.rare->rowStart > 0 ? child.computed.rare->rowStart - 1 : -1;
        int rowSpan = std::max(1, child.computed.rare->rowSpan);
        if (child.computed.rare->rowStart > 0 && child.computed.rare->rowEnd > child.computed.rare->rowStart) {
            rowSpan = child.computed.rare->rowEnd - child.computed.rare->rowStart;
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
            placedRow = explicitRowStart >= 0
                ? explicitRowStart
                : (parentNode.computed.rare->gridAutoFlowDense ? 0 : autoCursorRow);
            placedCol = explicitRowStart >= 0
                ? 0
                : (parentNode.computed.rare->gridAutoFlowDense ? 0 : autoCursorCol);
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
            _scratchGridOffsets[offsetsBase + static_cast<size_t>(lastCol)] +
            _scratchGridWidths[widthsBase + static_cast<size_t>(lastCol)];
        const float cellWidth = spanRight -
            _scratchGridOffsets[offsetsBase + static_cast<size_t>(placedCol)];

        const Vec2 measured = measureIntrinsicBorderSize(
            childId,
            std::max(0.0f, cellWidth - child.computed.margin.horizontal()),
            content.height,
            env);

        _scratchGridPlacements.push_back(
            GridPlacementScratch{childId, placedCol, colSpan, placedRow, rowSpan, cellWidth, measured});
    }

    _scratchGridOccupied.resize(occBase);

    const size_t placementCount = _scratchGridPlacements.size() - placementsBase;
    const int32_t gRowIdx = parentNode.computed.rare->gridRowTemplateIndex;
    const bool hasExplicitRows = gRowIdx >= 0 && static_cast<size_t>(gRowIdx) < _gridTemplateCount;
    const size_t explicitRowCount = hasExplicitRows
        ? _gridTemplates[static_cast<size_t>(gRowIdx)].tracks.size()
        : 0u;
    const size_t rowCount = std::max(static_cast<size_t>(std::max(1, maxRowEnd)), explicitRowCount);
    const size_t rowHeightsBase = _scratchGridRowHeights.size();
    _scratchGridRowHeights.resize(rowHeightsBase + rowCount, 0.0f);
    for (size_t pi = 0; pi < placementCount; pi++) {
        const GridPlacementScratch& cell = _scratchGridPlacements[placementsBase + pi];
        const LayoutNode& child = _nodes[static_cast<size_t>(cell.id)];
        const float outerHeight = cell.measured.y + child.computed.margin.vertical();
        const float perRow = (outerHeight - rowGap * static_cast<float>(cell.rowSpan - 1)) /
            static_cast<float>(cell.rowSpan);
        for (int r = cell.rowStart; r < cell.rowStart + cell.rowSpan; r++) {
            const size_t rIdx = rowHeightsBase + static_cast<size_t>(r);
            _scratchGridRowHeights[rIdx] = std::max(_scratchGridRowHeights[rIdx], perRow);
        }
    }

    if (hasExplicitRows) {
        const GridTemplate& rowTmpl = _gridTemplates[static_cast<size_t>(gRowIdx)];
        LengthEvalContext rowEval = eval;
        rowEval.parentExtent = content.height;
        const bool hasRepeatedRows = rowTmpl.autoFill && rowTmpl.tracks.empty();
        const size_t definedRowCount = hasRepeatedRows ? rowCount : explicitRowCount;
        float fixedRowSum = 0.0f;
        float fractionRowSum = 0.0f;
        for (size_t r = 0; r < rowCount; r++) {
            if (r < definedRowCount) {
                const GridTrack& tr = hasRepeatedRows ? rowTmpl.repeatedTrack : rowTmpl.tracks[r];
                if (tr.unit == TrackUnit::Fixed || (tr.unit == TrackUnit::MinMax && tr.fraction <= 0.0f)) {
                    const float minPx = tr.minLength.isSet() ? tr.minLength.resolve(rowEval, 0.0f) : 0.0f;
                    const float maxPx = tr.maxLength.isSet()
                        ? tr.maxLength.resolve(rowEval, minPx)
                        : minPx;
                    const float resolvedPx = tr.unit == TrackUnit::MinMax
                        ? std::max(minPx, maxPx)
                        : maxPx;
                    _scratchGridRowHeights[rowHeightsBase + r] = std::max(0.0f, resolvedPx);
                    fixedRowSum += _scratchGridRowHeights[rowHeightsBase + r];
                } else {
                    const float minPx = tr.minLength.isSet()
                        ? tr.minLength.resolve(rowEval, 0.0f)
                        : (content.height > 0.0f ? 0.0f : _scratchGridRowHeights[rowHeightsBase + r]);
                    _scratchGridRowHeights[rowHeightsBase + r] = std::max(0.0f, minPx);
                    fixedRowSum += _scratchGridRowHeights[rowHeightsBase + r];
                    fractionRowSum += std::max(0.0f, tr.fraction);
                }
            } else {
                fixedRowSum += _scratchGridRowHeights[rowHeightsBase + r];
            }
        }
        const float totalRowGaps = rowCount > 1
            ? rowGap * static_cast<float>(rowCount - 1)
            : 0.0f;
        const float availRowRemaining = content.height > 0.0f
            ? std::max(0.0f, content.height - totalRowGaps - fixedRowSum)
            : 0.0f;
        if (availRowRemaining > 0.0f && fractionRowSum > 0.0f) {
            for (size_t r = 0; r < definedRowCount; r++) {
                const GridTrack& tr = hasRepeatedRows ? rowTmpl.repeatedTrack : rowTmpl.tracks[r];
                const float frac = tr.fraction;
                if (frac > 0.0f) {
                    _scratchGridRowHeights[rowHeightsBase + r] +=
                        availRowRemaining * (frac / fractionRowSum);
                }
            }
        }
    }

    const size_t rowOffsetsBase = _scratchGridRowOffsets.size();
    _scratchGridRowOffsets.resize(rowOffsetsBase + rowCount, content.y);
    float runningY = content.y;
    for (size_t r = 0; r < rowCount; r++) {
        _scratchGridRowOffsets[rowOffsetsBase + r] = runningY;
        runningY += _scratchGridRowHeights[rowHeightsBase + r] + rowGap;
    }

    const AlignMode parentAlignItems = parentNode.computed.alignItems;
    for (size_t pi = 0; pi < placementCount; pi++) {
        const GridPlacementScratch cell = _scratchGridPlacements[placementsBase + pi];
        const LayoutNode& child = _nodes[static_cast<size_t>(cell.id)];
        const float cellX = _scratchGridOffsets[offsetsBase + static_cast<size_t>(cell.colStart)];
        const float cellY = _scratchGridRowOffsets[rowOffsetsBase + static_cast<size_t>(cell.rowStart)];
        const int lastRow = cell.rowStart + cell.rowSpan - 1;
        const float cellHeight =
            (_scratchGridRowOffsets[rowOffsetsBase + static_cast<size_t>(lastRow)] +
                _scratchGridRowHeights[rowHeightsBase + static_cast<size_t>(lastRow)]) -
            cellY;

        const AlignMode justifyX = child.computed.rare->justifySelf.value_or(AlignMode::Stretch);
        const float boxWidth = child.computed.width.has_value()
            ? cell.measured.x
            : (justifyX != AlignMode::Stretch
                ? std::min(cell.measured.x, std::max(0.0f, cell.cellWidth - child.computed.margin.horizontal()))
                : clampDimension(
                    std::max(0.0f, cell.cellWidth - child.computed.margin.horizontal()),
                    child.computed.minWidth,
                    child.computed.maxWidth));
        const float boxHeight = child.computed.height.has_value()
            ? cell.measured.y
            : clampDimension(
                std::max(0.0f, cellHeight - child.computed.margin.vertical()),
                child.computed.minHeight,
                child.computed.maxHeight);

        const float freeCellW = std::max(0.0f, cell.cellWidth - child.computed.margin.horizontal() - boxWidth);
        float offsetX = child.computed.margin.left;
        if (justifyX == AlignMode::Center) {
            offsetX += freeCellW * 0.5f;
        } else if (justifyX == AlignMode::End) {
            offsetX += freeCellW;
        }

        const AlignMode alignY = child.computed.alignSelf.value_or(parentAlignItems);
        const float freeCellH = std::max(0.0f, cellHeight - child.computed.margin.vertical() - boxHeight);
        float offsetY = child.computed.margin.top;
        if (alignY == AlignMode::Center) {
            offsetY += freeCellH * 0.5f;
        } else if (alignY == AlignMode::End) {
            offsetY += freeCellH;
        }

        const Rect childBox(
            cellX + offsetX,
            cellY + offsetY,
            boxWidth,
            boxHeight);
        layoutSubtree(cell.id, childBox, env);
    }

    _scratchGridRowOffsets.resize(rowOffsetsBase);
    _scratchGridRowHeights.resize(rowHeightsBase);
    _scratchGridPlacements.resize(placementsBase);
    _scratchGridOffsets.resize(offsetsBase);
    _scratchGridWidths.resize(widthsBase);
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
    } else if (child.computed.rare->justifySelf.has_value()) {
        const AlignMode justify = *child.computed.rare->justifySelf;
        if (justify == AlignMode::Center) {
            posX = anchor.x + (anchor.width - width) * 0.5f +
                (child.computed.margin.left - child.computed.margin.right) * 0.5f;
        } else if (justify == AlignMode::End) {
            posX = anchor.right() - width - child.computed.margin.right;
        }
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
    } else if (child.computed.alignSelf.has_value()) {
        const AlignMode align = *child.computed.alignSelf;
        if (align == AlignMode::Center) {
            posY = anchor.y + (anchor.height - height) * 0.5f +
                (child.computed.margin.top - child.computed.margin.bottom) * 0.5f;
        } else if (align == AlignMode::End) {
            posY = anchor.bottom() - height - child.computed.margin.bottom;
        }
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

    float stickyDx = 0.0f;
    float stickyDy = 0.0f;
    if (current.computed.positionMode == PositionMode::Sticky && parentClipped) {
        if (current.computed.top.has_value()) {
            const float minY = activeClip.y + *current.computed.top;
            const float maxY = std::max(minY, activeClip.bottom() - current.borderBox.height);
            if (current.borderBox.y < minY) {
                stickyDy = std::min(minY - current.borderBox.y, maxY - current.borderBox.y);
            }
        } else if (current.computed.bottom.has_value()) {
            const float maxY = activeClip.bottom() - *current.computed.bottom - current.borderBox.height;
            if (current.borderBox.y > maxY) {
                stickyDy = std::max(maxY - current.borderBox.y, activeClip.y - current.borderBox.y);
            }
        }
        if (current.computed.left.has_value()) {
            const float minX = activeClip.x + *current.computed.left;
            const float maxX = std::max(minX, activeClip.right() - current.borderBox.width);
            if (current.borderBox.x < minX) {
                stickyDx = std::min(minX - current.borderBox.x, maxX - current.borderBox.x);
            }
        } else if (current.computed.right.has_value()) {
            const float maxX = activeClip.right() - *current.computed.right - current.borderBox.width;
            if (current.borderBox.x > maxX) {
                stickyDx = std::max(maxX - current.borderBox.x, activeClip.x - current.borderBox.x);
            }
        }
        if (stickyDx != 0.0f || stickyDy != 0.0f) {
            current.borderBox.x += stickyDx;
            current.borderBox.y += stickyDy;
            current.contentBox.x += stickyDx;
            current.contentBox.y += stickyDy;
            for (float& trackX : current.resolvedGridTrackOffsets) {
                trackX += stickyDx;
            }
        }
    }

    current.hasClip = parentClipped;
    current.clipBox = activeClip;

    Rect childClip = activeClip;
    bool childClipped = parentClipped;
    const OverflowMode effOvX = current.computed.rare->overflowX.value_or(current.computed.rare->overflow);
    const OverflowMode effOvY = current.computed.rare->overflowY.value_or(current.computed.rare->overflow);
    if (effOvX != OverflowMode::Visible || effOvY != OverflowMode::Visible) {
        const float borderL = current.computed.effectiveBorderLeft();
        const float borderT = current.computed.effectiveBorderTop();
        const float borderR = current.computed.effectiveBorderRight();
        const float borderB = current.computed.effectiveBorderBottom();
        const float padLeft = current.borderBox.x + borderL;
        const float padTop = current.borderBox.y + borderT;
        const float padWidth = std::max(0.0f, current.borderBox.width - borderL - borderR);
        const float padHeight = std::max(0.0f, current.borderBox.height - borderT - borderB);
        const Rect axisClip(
            effOvX != OverflowMode::Visible ? padLeft : activeClip.x,
            effOvY != OverflowMode::Visible ? padTop : activeClip.y,
            effOvX != OverflowMode::Visible ? padWidth : activeClip.width,
            effOvY != OverflowMode::Visible ? padHeight : activeClip.height);
        childClip = parentClipped ? activeClip.intersect(axisClip) : axisClip;
        childClipped = true;
    }

    const Vec2 absDelta(delta.x + stickyDx, delta.y + stickyDy);
    const Vec2 childDelta = absDelta - current.scrollOffset;
    for (NodeId childId : current.children) {
        const LayoutNode& child = _nodes[static_cast<size_t>(childId)];
        const Vec2 effectiveDelta = child.computed.positionMode == PositionMode::Absolute
            ? absDelta
            : childDelta;
        applyScrollAndPropagateOffset(childId, effectiveDelta, childClip, childClipped);
    }
}

void LayoutEngine::shiftSubtree(NodeId id, const Vec2& delta, bool shiftOwnClip) {
    LayoutNode& current = _nodes[static_cast<size_t>(id)];
    current.borderBox.x += delta.x;
    current.borderBox.y += delta.y;
    current.contentBox.x += delta.x;
    current.contentBox.y += delta.y;
    if (shiftOwnClip && current.hasClip) {
        current.clipBox.x += delta.x;
        current.clipBox.y += delta.y;
    }
    for (float& trackX : current.resolvedGridTrackOffsets) {
        trackX += delta.x;
    }
    for (NodeId childId : current.children) {
        shiftSubtree(childId, delta, true);
    }
}

void LayoutEngine::applyAnchorPositioning(const Vec2& viewportSize) {
    if (!_hasAnchorCandidates) {
        return;
    }

    _scratchAnchors.clear();
    bool hasTargets = false;
    for (size_t i = 0; i < _nodeCount; i++) {
        const LayoutNode& n = _nodes[i];
        if (!n.computed.rare->anchorName.empty()) {
            _scratchAnchors.emplace_back(n.computed.rare->anchorName, n.borderBox);
        }
        if (!n.computed.rare->positionAnchor.empty()) {
            hasTargets = true;
        }
    }
    if (!hasTargets || _scratchAnchors.empty()) {
        return;
    }

    for (size_t i = 0; i < _nodeCount; i++) {
        const LayoutNode& target = _nodes[i];
        if (target.computed.rare->positionAnchor.empty()) {
            continue;
        }

        const Rect* anchorRect = nullptr;
        for (const auto& entry : _scratchAnchors) {
            if (entry.first == target.computed.rare->positionAnchor) {
                anchorRect = &entry.second;
                break;
            }
        }
        if (anchorRect == nullptr) {
            continue;
        }

        const float w = target.borderBox.width;
        const float h = target.borderBox.height;
        float desiredX = anchorRect->x + (anchorRect->width - w) * 0.5f;
        if (target.computed.rare->positionAreaX == AlignMode::Start) {
            desiredX = anchorRect->x - w - target.computed.margin.right;
        } else if (target.computed.rare->positionAreaX == AlignMode::End) {
            desiredX = anchorRect->right() + target.computed.margin.left;
        }

        float desiredY = anchorRect->bottom() + target.computed.margin.top;
        if (target.computed.rare->positionAreaY == AlignMode::Start) {
            desiredY = anchorRect->y - h - target.computed.margin.bottom;
            if (desiredY < 0.0f && anchorRect->bottom() + h <= viewportSize.y) {
                desiredY = anchorRect->bottom() + target.computed.margin.top;
            }
        } else if (target.computed.rare->positionAreaY == AlignMode::Center) {
            desiredY = anchorRect->y + (anchorRect->height - h) * 0.5f;
        } else {
            if (desiredY + h > viewportSize.y && anchorRect->y - h >= 0.0f) {
                desiredY = anchorRect->y - h - target.computed.margin.bottom;
            }
        }

        desiredX = std::clamp(desiredX, 0.0f, std::max(0.0f, viewportSize.x - w));
        desiredY = std::clamp(desiredY, 0.0f, std::max(0.0f, viewportSize.y - h));
        const Vec2 delta(desiredX - target.borderBox.x, desiredY - target.borderBox.y);
        if (delta.x != 0.0f || delta.y != 0.0f) {
            shiftSubtree(static_cast<NodeId>(i), delta);
        }
    }
}
}
