#include "Core/Context.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace holo {
namespace {
thread_local Context* gCurrentContext = nullptr;
constexpr float kScrollStepPixels = 40.0f;
constexpr float kSmoothScrollSpeed = 14.0f;
constexpr float kScrollSnapEpsilon = 0.25f;
constexpr float kMinBackdropBlurRadius = 0.01f;
constexpr float kShadowExtentFactor = 2.0f;
constexpr float kCheckmarkThickness = 2.2f;
constexpr float kMinSegmentLength = 0.001f;
constexpr float kCaretRightMargin = 1.5f;
constexpr float kMinCaretHeight = 14.0f;
constexpr float kCaretHeightScale = 1.15f;
constexpr float kCaretWidth = 2.0f;
constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
constexpr uint64_t kGoldenRatioMix = 0x9e3779b97f4a7c15ULL;

uint64_t hashCombine(uint64_t seed, std::string_view text, uint32_t index) {
    uint64_t hash = seed != 0 ? seed : kFnvOffset;
    for (char ch : text) {
        hash ^= static_cast<uint8_t>(ch);
        hash *= kFnvPrime;
    }
    hash ^= static_cast<uint64_t>(index) + kGoldenRatioMix;
    hash *= kFnvPrime;
    return hash == 0 ? 1 : hash;
}

Rect unionRect(const Rect& a, const Rect& b) {
    if (a.isEmpty()) {
        return b;
    }
    if (b.isEmpty()) {
        return a;
    }
    const float left = std::min(a.x, b.x);
    const float top = std::min(a.y, b.y);
    const float right = std::max(a.right(), b.right());
    const float bottom = std::max(a.bottom(), b.bottom());
    return Rect(left, top, right - left, bottom - top);
}

Transform2D computeNodeLocalTransform(const LayoutNode& node) {
    Vec2 pivot(
        node.borderBox.x + node.borderBox.width * 0.5f,
        node.borderBox.y + node.borderBox.height * 0.5f);
    if (node.computed.transformOrigin == AlignMode::Start) {
        pivot = Vec2(node.borderBox.x, node.borderBox.y);
    } else if (node.computed.transformOrigin == AlignMode::End) {
        pivot = Vec2(node.borderBox.right(), node.borderBox.bottom());
    }
    return Transform2D::fromTRS(
        pivot,
        node.computed.translate,
        node.computed.scale,
        node.computed.rotateDegrees);
}

bool isHitOccluderNode(const LayoutNode& node) {
    if (node.flags.disabled || !node.computed.visible || node.computed.display == DisplayMode::None) {
        return false;
    }
    switch (node.widgetType) {
    case WidgetType::Window:
    case WidgetType::Button:
    case WidgetType::Checkbox:
    case WidgetType::Toggle:
    case WidgetType::Slider:
    case WidgetType::TextInput:
    case WidgetType::ScrollArea:
        return true;
    default:
        return node.computed.background.isVisible();
    }
}

bool hasVaryingZIndex(std::span<const LayoutNode> allNodes, const std::vector<NodeId>& ids) {
    if (ids.size() <= 1) {
        return false;
    }
    const int firstZ = allNodes[static_cast<size_t>(ids[0])].computed.zIndex;
    for (size_t i = 1; i < ids.size(); i++) {
        if (allNodes[static_cast<size_t>(ids[i])].computed.zIndex != firstZ) {
            return true;
        }
    }
    return false;
}
}

Context::Context() {
    if (gCurrentContext == nullptr) {
        gCurrentContext = this;
    }
}

Context::~Context() {
    if (gCurrentContext == this) {
        gCurrentContext = nullptr;
    }
}

void Context::makeCurrent() {
    gCurrentContext = this;
}

void Context::beginFrame(
    float width,
    float height,
    float mouseX,
    float mouseY,
    bool mouseDown,
    float deltaSeconds) {
    makeCurrent();

    const float safeWidth = width > 0.0f ? width : 0.0f;
    const float safeHeight = height > 0.0f ? height : 0.0f;
    _viewportSize = Vec2(safeWidth, safeHeight);
    _deltaTime = deltaSeconds > 0.0f ? deltaSeconds : kDefaultFrameDeltaSeconds;
    _isInsideFrame = true;
    _frameIndex += 1;

    _input.beginFrame(mouseX, mouseY, mouseDown);
    _layout.clear();
    _drawList.clear();
    _drawList.setViewportBounds(Rect(0.0f, 0.0f, safeWidth, safeHeight));

    _containerStack.clear();
    _previousFocusOrder.swap(_focusOrder);
    _focusOrder.clear();
    _hoveredId = 0;
    _clickedFocusThisFrame = false;
    _rootChildCounter = 0;
    _activeCursor = CursorKind::Default;

    _topmostOccluderAtMouse = 0;
    const Vec2 mouse = _input.mousePosition();
    for (const HitOccluder& occluder : _previousOccluders) {
        const bool insideClip = !occluder.hasClip || occluder.clipBox.contains(mouse);
        if (insideClip && occluder.borderBox.contains(mouse)) {
            _topmostOccluderAtMouse = std::max(_topmostOccluderAtMouse, occluder.enterOrder);
        }
    }

    if (_input.wasKeyPressed(Key::Tab) && !_previousFocusOrder.empty()) {
        const bool isReverse = _input.isShiftDown();
        const auto currentIt = std::find(
            _previousFocusOrder.begin(),
            _previousFocusOrder.end(),
            _focusedId);

        if (currentIt == _previousFocusOrder.end()) {
            _focusedId = isReverse ? _previousFocusOrder.back() : _previousFocusOrder.front();
        } else {
            const ptrdiff_t idx = std::distance(_previousFocusOrder.begin(), currentIt);
            const ptrdiff_t count = static_cast<ptrdiff_t>(_previousFocusOrder.size());
            const ptrdiff_t nextIdx = isReverse ? (idx - 1 + count) % count : (idx + 1) % count;
            _focusedId = _previousFocusOrder[static_cast<size_t>(nextIdx)];
        }
        _focusVisible = true;
    }
}

void Context::endFrame() {
    if (_input.wasMousePressed() && !_clickedFocusThisFrame) {
        _focusedId = 0;
        _focusVisible = false;
    }

    if (!_input.isMouseDown()) {
        _activeId = 0;
    }

    finalizeLayoutAndEmit();
    pruneRetainedStates();
    _isInsideFrame = false;
}

void Context::setMouseButton(MouseButton button, bool isDown) {
    _input.setMouseButton(button, isDown);
}

void Context::addScroll(float scrollX, float scrollY) {
    _input.addScrollDelta(scrollX, scrollY);
}

void Context::setKey(Key key, bool isDown) {
    _input.setKeyDown(key, isDown);
}

void Context::setModifiers(bool shiftDown, bool ctrlDown, bool altDown) {
    _input.setModifiers(shiftDown, ctrlDown, altDown);
}

void Context::addTextInput(std::string_view utf8Text) {
    _input.addTextInput(utf8Text);
}

bool Context::loadFontFromFile(std::string_view familyName, std::string_view filePath) {
    return _fontAtlas.addFontFromFile(familyName, filePath);
}

bool Context::loadFontFromMemory(std::string_view familyName, std::span<const uint8_t> ttfBytes) {
    return _fontAtlas.addFontFromMemory(familyName, ttfBytes);
}

void Context::setTheme(Theme themeValue) {
    _styleStore.setTheme(themeValue);
}

Theme Context::theme() const {
    return _styleStore.theme();
}

void Context::setVar(std::string_view name, const Color& color) {
    _styleStore.setColorVar(name, color);
}

void Context::setVar(std::string_view name, std::string_view hexColor) {
    _styleStore.setColorVar(name, hexColor);
}

void Context::setVar(std::string_view name, const char* hexColor) {
    _styleStore.setColorVar(name, hexColor != nullptr ? hexColor : "");
}

void Context::setVar(std::string_view name, const Length& lengthValue) {
    _styleStore.setLengthVar(name, lengthValue);
}

void Context::setVar(std::string_view name, float pixels) {
    _styleStore.setLengthVar(name, Length::px(pixels));
}

void Context::setVar(std::string_view name, int pixels) {
    _styleStore.setLengthVar(name, Length::px(static_cast<float>(pixels)));
}

void Context::setRootFontSize(float rootFontSize) {
    if (rootFontSize > 0.0f) {
        _rootFontSize = rootFontSize;
    }
}

float Context::rootFontSize() const {
    return _rootFontSize;
}

ComputedStyle Context::resolveStyle(
    const Style& declared,
    const ComputedStyle* parentComputed,
    const Vec2& parentSize) const {
    StyleResolveContext eval;
    eval.parentSize = parentSize.x > 0.0f || parentSize.y > 0.0f ? parentSize : _viewportSize;
    eval.viewportSize = _viewportSize;
    eval.rootFontSize = _rootFontSize;
    eval.store = &_styleStore;
    return ComputedStyle::resolve(declared, parentComputed, eval);
}

Vec2 Context::measureText(std::string_view utf8Text, const TextStyle& style, float maxWidth) {
    const int oldW = _fontAtlas.atlasWidth();
    const int oldH = _fontAtlas.atlasHeight();
    const Vec2 measured = TextLayout::build(_fontAtlas, utf8Text, style, maxWidth).measuredSize;
    const int newW = _fontAtlas.atlasWidth();
    const int newH = _fontAtlas.atlasHeight();
    if (newW != oldW || newH != oldH) {
        _drawList.rescaleTextureUvs(
            kFontAtlasTexture,
            static_cast<float>(oldW) / static_cast<float>(newW),
            static_cast<float>(oldH) / static_cast<float>(newH));
    }
    return measured;
}

Vec2 Context::drawText(
    std::string_view utf8Text,
    const Vec2& position,
    const TextStyle& style,
    float maxWidth) {
    const int oldW = _fontAtlas.atlasWidth();
    const int oldH = _fontAtlas.atlasHeight();
    const TextLayoutResult layout = TextLayout::build(_fontAtlas, utf8Text, style, maxWidth);
    const int newW = _fontAtlas.atlasWidth();
    const int newH = _fontAtlas.atlasHeight();
    if (newW != oldW || newH != oldH) {
        _drawList.rescaleTextureUvs(
            kFontAtlasTexture,
            static_cast<float>(oldW) / static_cast<float>(newW),
            static_cast<float>(oldH) / static_cast<float>(newH));
    }
    _drawList.addTextLayout(layout, position, style.color, style.textShadow);
    return layout.measuredSize;
}

uint64_t Context::nextWidgetId(std::string_view label) {
    if (_containerStack.empty()) {
        const uint32_t idx = _rootChildCounter++;
        return hashCombine(kFnvOffset, label, idx);
    }
    ContainerStackEntry& top = _containerStack.back();
    const uint32_t idx = top.childCounter++;
    return hashCombine(top.scopeHash, label, idx);
}

NodeId Context::currentParentNode() const {
    return _containerStack.empty() ? kInvalidNode : _containerStack.back().contentNode;
}

void Context::pushContainerNode(NodeId containerId, uint64_t scopeHash) {
    _containerStack.push_back(ContainerStackEntry{containerId, scopeHash, 0});
}

void Context::popContainerNode() {
    if (!_containerStack.empty()) {
        _containerStack.pop_back();
    }
}

WidgetInteraction Context::interactWidget(uint64_t widgetId, bool focusable, bool enabled) {
    WidgetInteraction result;
    result.id = widgetId;

    if (enabled && focusable) {
        _focusOrder.push_back(widgetId);
    } else if (!enabled && _focusedId == widgetId) {
        _focusedId = 0;
        _focusVisible = false;
    }

    const auto boundsIt = _previousBounds.find(widgetId);
    if (boundsIt != _previousBounds.end()) {
        result.hasBounds = true;
        result.previousBounds = boundsIt->second.borderBox;
    }

    if (enabled && result.hasBounds) {
        const Vec2 mouse = _input.mousePosition();
        const CachedNodeBounds& cached = boundsIt->second;
        const bool insideClip = !cached.hasClip || cached.clipBox.contains(mouse);
        const bool isUnobstructed = _topmostOccluderAtMouse <= cached.exitOrder;
        const bool insideBox = insideClip && isUnobstructed && cached.borderBox.contains(mouse);

        if (insideBox && (_activeId == 0 || _activeId == widgetId)) {
            result.hovered = true;
            _hoveredId = widgetId;
        }

        if (result.hovered && _input.wasMousePressed()) {
            _activeId = widgetId;
            result.pressed = true;
            if (focusable) {
                _focusedId = widgetId;
                _focusVisible = false;
                _clickedFocusThisFrame = true;
            }
        }

        if (_activeId == widgetId) {
            if (_input.isMouseDown()) {
                result.held = true;
            } else if (_input.wasMouseReleased()) {
                if (result.hovered) {
                    result.clicked = true;
                }
                _activeId = 0;
            }
        }
    }

    result.focused = enabled && focusable && (_focusedId == widgetId);
    result.focusVisible = result.focused && _focusVisible;
    return result;
}

void Context::setFocusedWidget(uint64_t widgetId, bool keyboardTriggered) {
    _focusedId = widgetId;
    _focusVisible = keyboardTriggered;
    if (widgetId != 0) {
        _clickedFocusThisFrame = true;
    }
}

uint64_t Context::focusedWidget() const {
    return _focusedId;
}

TextEditState& Context::textEditState(uint64_t widgetId) {
    TextEditState& state = _textEditStates[widgetId];
    state.lastSeenFrame = _frameIndex;
    return state;
}

bool Context::isInsideFrame() const {
    return _isInsideFrame;
}

uint64_t Context::frameIndex() const {
    return _frameIndex;
}

float Context::deltaTime() const {
    return _deltaTime;
}

Vec2 Context::viewportSize() const {
    return _viewportSize;
}

CursorKind Context::activeCursor() const {
    return _activeCursor;
}

const InputState& Context::input() const {
    return _input;
}

DrawList& Context::drawList() {
    return _drawList;
}

const DrawList& Context::drawList() const {
    return _drawList;
}

FontAtlas& Context::fontAtlas() {
    return _fontAtlas;
}

const FontAtlas& Context::fontAtlas() const {
    return _fontAtlas;
}

StyleStore& Context::styleStore() {
    return _styleStore;
}

const StyleStore& Context::styleStore() const {
    return _styleStore;
}

LayoutEngine& Context::layout() {
    return _layout;
}

const LayoutEngine& Context::layout() const {
    return _layout;
}

void Context::propagateParentInteractionStates() {
    auto nodes = _layout.nodesMutable();
    for (LayoutNode& node : nodes) {
        node.flags.hasFocusedChild = false;
        node.flags.hasHoveredChild = false;
        node.flags.hasActiveChild = false;
    }

    for (int idx = static_cast<int>(nodes.size()) - 1; idx >= 0; idx--) {
        const LayoutNode& child = nodes[static_cast<size_t>(idx)];
        if (child.parent < 0 || static_cast<size_t>(child.parent) >= nodes.size()) {
            continue;
        }
        LayoutNode& parent = nodes[static_cast<size_t>(child.parent)];
        if (child.flags.focused || child.flags.hasFocusedChild) {
            parent.flags.hasFocusedChild = true;
        }
        if (child.flags.hovered || child.flags.hasHoveredChild) {
            parent.flags.hasHoveredChild = true;
        }
        if (child.flags.active || child.flags.hasActiveChild) {
            parent.flags.hasActiveChild = true;
        }
    }
}

void Context::collectPaintOrder(NodeId id, std::vector<NodeId>& outOrder) const {
    const LayoutNode& current = _layout.node(id);
    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return;
    }
    outOrder.push_back(id);
    if (current.children.empty()) {
        return;
    }
    const auto allNodes = _layout.nodes();
    if (!hasVaryingZIndex(allNodes, current.children)) {
        for (NodeId childId : current.children) {
            collectPaintOrder(childId, outOrder);
        }
        return;
    }
    std::vector<NodeId> sortedChildren = current.children;
    std::stable_sort(
        sortedChildren.begin(),
        sortedChildren.end(),
        [&allNodes](NodeId a, NodeId b) {
            return allNodes[static_cast<size_t>(a)].computed.zIndex <
                allNodes[static_cast<size_t>(b)].computed.zIndex;
        });
    for (NodeId childId : sortedChildren) {
        collectPaintOrder(childId, outOrder);
    }
}

Rect Context::computeSubtreeBounds(NodeId id) const {
    const LayoutNode& current = _layout.node(id);
    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return Rect();
    }

    float expand = current.computed.outlineWidth;
    if (current.computed.outerShadow.isVisible()) {
        const float shadowReach = std::max(std::fabs(current.computed.outerShadow.offset.x),
            std::fabs(current.computed.outerShadow.offset.y)) +
            std::max(0.0f, current.computed.outerShadow.spread) +
            std::max(0.0f, current.computed.outerShadow.blur) * kShadowExtentFactor;
        expand = std::max(expand, shadowReach);
    }

    Rect localBounds(
        current.borderBox.x - expand,
        current.borderBox.y - expand,
        current.borderBox.width + expand * 2.0f,
        current.borderBox.height + expand * 2.0f);

    for (NodeId childId : current.children) {
        localBounds = unionRect(localBounds, computeSubtreeBounds(childId));
    }

    const Transform2D localTransform = computeNodeLocalTransform(current);
    if (!localTransform.isIdentity()) {
        localBounds = localTransform.transformBoundingBox(localBounds);
    }
    return localBounds;
}

void Context::finalizeLayoutAndEmit() {
    auto nodes = _layout.nodesMutable();
    if (nodes.empty()) {
        _previousBounds.clear();
        _previousOccluders.clear();
        return;
    }

    for (LayoutNode& node : nodes) {
        if (node.stableKey != 0) {
            const auto found = _scrollStates.find(node.stableKey);
            if (found != _scrollStates.end()) {
                node.scrollOffset = found->second.current;
            }
        }
    }

    propagateParentInteractionStates();
    _layout.compute(_viewportSize, _rootFontSize, _styleStore, _fontAtlas);

    std::vector<NodeId> roots;
    for (NodeId i = 0; i < static_cast<NodeId>(nodes.size()); i++) {
        if (nodes[static_cast<size_t>(i)].parent == kInvalidNode) {
            roots.push_back(i);
        }
    }
    if (hasVaryingZIndex(nodes, roots)) {
        std::stable_sort(
            roots.begin(),
            roots.end(),
            [&nodes](NodeId a, NodeId b) {
                return nodes[static_cast<size_t>(a)].computed.zIndex <
                    nodes[static_cast<size_t>(b)].computed.zIndex;
            });
    }

    std::vector<NodeId> paintOrder;
    paintOrder.reserve(nodes.size());
    for (NodeId rootId : roots) {
        collectPaintOrder(rootId, paintOrder);
    }

    const Vec2 mousePos = _input.mousePosition();
    bool liveHoverChanged = false;
    bool cursorResolved = false;
    bool occludedAbove = false;
    NodeId occludedAncestor = kInvalidNode;

    const auto isDescendantOrSelf = [&nodes](NodeId candidate, NodeId ancestor) {
        NodeId cur = candidate;
        while (cur != kInvalidNode) {
            if (cur == ancestor) {
                return true;
            }
            cur = nodes[static_cast<size_t>(cur)].parent;
        }
        return false;
    };

    for (int idx = static_cast<int>(paintOrder.size()) - 1; idx >= 0; idx--) {
        const NodeId nodeId = paintOrder[static_cast<size_t>(idx)];
        LayoutNode& node = nodes[static_cast<size_t>(nodeId)];
        if (node.flags.disabled || !node.computed.visible || node.computed.display == DisplayMode::None) {
            continue;
        }
        const bool insideClip = !node.hasClip || node.clipBox.contains(mousePos);
        const bool insideNow = insideClip && node.borderBox.contains(mousePos);
        if (!insideNow) {
            continue;
        }
        if (occludedAbove && !isDescendantOrSelf(occludedAncestor, nodeId)) {
            continue;
        }

        if (!node.flags.hovered && _activeId == 0) {
            node.flags.hovered = true;
            liveHoverChanged = true;
        }
        if (!cursorResolved &&
            (node.computed.cursor != CursorKind::Default || isHitOccluderNode(node))) {
            _activeCursor = node.computed.cursor;
            cursorResolved = true;
        }
        if (!occludedAbove && isHitOccluderNode(node)) {
            occludedAbove = true;
            occludedAncestor = nodeId;
        }
    }

    const Vec2 scrollDelta = _input.scrollDelta();
    bool scrollHandled = false;
    bool needsRecompute = liveHoverChanged;

    for (int idx = static_cast<int>(paintOrder.size()) - 1; idx >= 0; idx--) {
        const NodeId nodeId = paintOrder[static_cast<size_t>(idx)];
        LayoutNode& node = nodes[static_cast<size_t>(nodeId)];
        if (node.computed.overflow != OverflowMode::Scroll || node.stableKey == 0) {
            continue;
        }

        ScrollRuntimeState& state = _scrollStates[node.stableKey];
        state.lastSeenFrame = _frameIndex;
        state.target.x = std::clamp(state.target.x, 0.0f, node.maxScroll.x);
        state.target.y = std::clamp(state.target.y, 0.0f, node.maxScroll.y);

        const bool insideClip = !node.hasClip || node.clipBox.contains(mousePos);
        if (!scrollHandled &&
            !node.flags.disabled &&
            (scrollDelta.x != 0.0f || scrollDelta.y != 0.0f) &&
            insideClip &&
            node.borderBox.contains(mousePos)) {
            state.target.x = std::clamp(
                state.target.x - scrollDelta.x * kScrollStepPixels,
                0.0f,
                node.maxScroll.x);
            state.target.y = std::clamp(
                state.target.y - scrollDelta.y * kScrollStepPixels,
                0.0f,
                node.maxScroll.y);
            scrollHandled = true;
        }

        if (node.computed.smoothScroll) {
            const float alpha = 1.0f - std::exp(-kSmoothScrollSpeed * _deltaTime);
            state.current.x += (state.target.x - state.current.x) * alpha;
            state.current.y += (state.target.y - state.current.y) * alpha;
            if (std::fabs(state.target.x - state.current.x) < kScrollSnapEpsilon) {
                state.current.x = state.target.x;
            }
            if (std::fabs(state.target.y - state.current.y) < kScrollSnapEpsilon) {
                state.current.y = state.target.y;
            }
        } else {
            state.current = state.target;
        }

        if (state.current != node.scrollOffset) {
            node.scrollOffset = state.current;
            needsRecompute = true;
        }
    }

    if (needsRecompute) {
        propagateParentInteractionStates();
        _layout.compute(_viewportSize, _rootFontSize, _styleStore, _fontAtlas);
    }

    _motion.step(
        nodes,
        _deltaTime,
        _frameIndex,
        _viewportSize,
        _rootFontSize,
        _styleStore);

    _previousBounds.clear();
    _previousOccluders.clear();
    _paintOrderCounter = 0;

    roots.clear();
    for (NodeId i = 0; i < static_cast<NodeId>(nodes.size()); i++) {
        if (nodes[static_cast<size_t>(i)].parent == kInvalidNode) {
            roots.push_back(i);
        }
    }
    if (hasVaryingZIndex(nodes, roots)) {
        std::stable_sort(
            roots.begin(),
            roots.end(),
            [&nodes](NodeId a, NodeId b) {
                return nodes[static_cast<size_t>(a)].computed.zIndex <
                    nodes[static_cast<size_t>(b)].computed.zIndex;
            });
    }

    for (NodeId rootId : roots) {
        emitLayoutNode(rootId);
    }
}

void Context::emitLayoutNode(NodeId id) {
    const LayoutNode& current = _layout.node(id);
    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return;
    }

    const Transform2D localTransform = computeNodeLocalTransform(current);
    const bool hasLocalTransform = !localTransform.isIdentity();
    if (hasLocalTransform) {
        _drawList.pushTransform(localTransform);
    }

    const Transform2D worldTransform = _drawList.currentTransform();
    const Rect worldBorderBox = worldTransform.transformBoundingBox(current.borderBox);
    const Rect worldClipBox = current.hasClip
        ? worldTransform.transformBoundingBox(current.clipBox)
        : Rect();
    const uint32_t enterOrder = ++_paintOrderCounter;

    if (isHitOccluderNode(current)) {
        _previousOccluders.push_back(HitOccluder{
            worldBorderBox,
            worldClipBox,
            current.hasClip,
            enterOrder
        });
    }

    if (current.hasClip) {
        _drawList.pushClipRect(worldClipBox, false);
    }

    if (current.computed.backdropBlur > kMinBackdropBlurRadius) {
        _drawList.addBackdropBlur(
            current.borderBox,
            current.computed.backdropBlur,
            current.computed.radii);
    }

    LayerEffectParams layerEffect;
    layerEffect.opacity = current.computed.opacity;
    layerEffect.blurRadius = current.computed.blur;
    layerEffect.brightness = current.computed.brightness;
    layerEffect.grayscale = current.computed.grayscale;

    const bool isolateLayer = layerEffect.requiresIsolation(!current.children.empty());
    const float localOpacity = isolateLayer ? 1.0f : current.computed.opacity;

    if (isolateLayer) {
        Rect subtreeBounds(
            current.borderBox.x,
            current.borderBox.y,
            current.borderBox.width,
            current.borderBox.height);
        float selfExpand = current.computed.outlineWidth;
        if (current.computed.outerShadow.isVisible()) {
            const float shadowReach = std::max(
                std::fabs(current.computed.outerShadow.offset.x),
                std::fabs(current.computed.outerShadow.offset.y)) +
                std::max(0.0f, current.computed.outerShadow.spread) +
                std::max(0.0f, current.computed.outerShadow.blur) * kShadowExtentFactor;
            selfExpand = std::max(selfExpand, shadowReach);
        }
        subtreeBounds = Rect(
            subtreeBounds.x - selfExpand,
            subtreeBounds.y - selfExpand,
            subtreeBounds.width + selfExpand * 2.0f,
            subtreeBounds.height + selfExpand * 2.0f);
        for (NodeId childId : current.children) {
            subtreeBounds = unionRect(subtreeBounds, computeSubtreeBounds(childId));
        }
        layerEffect.bounds = subtreeBounds.isEmpty()
            ? Rect(0.0f, 0.0f, _viewportSize.x, _viewportSize.y)
            : subtreeBounds;
        _drawList.pushEffectLayer(layerEffect);
    }

    ShapeStyle boxShape = current.computed.toShapeStyle();
    boxShape.opacity = localOpacity;
    _drawList.addStyledBox(current.borderBox, boxShape);

    if (current.imageTexture != kNoTexture) {
        _drawList.addTexturedRect(
            current.contentBox,
            Vec2(0.0f, 0.0f),
            Vec2(1.0f, 1.0f),
            Color(1.0f, 1.0f, 1.0f, localOpacity),
            current.imageTexture);
    }

    if (current.computed.outlineWidth > 0.0f && current.computed.outlineColor.a > 0.0f) {
        const float w = current.computed.outlineWidth;
        const Rect outlineRect(
            current.borderBox.x - w,
            current.borderBox.y - w,
            current.borderBox.width + w * 2.0f,
            current.borderBox.height + w * 2.0f);
        const CornerRadii outlineRadii(
            current.computed.radii.topLeft > 0.0f ? current.computed.radii.topLeft + w : 0.0f,
            current.computed.radii.topRight > 0.0f ? current.computed.radii.topRight + w : 0.0f,
            current.computed.radii.bottomRight > 0.0f ? current.computed.radii.bottomRight + w : 0.0f,
            current.computed.radii.bottomLeft > 0.0f ? current.computed.radii.bottomLeft + w : 0.0f);
        _drawList.addBorderRect(
            outlineRect,
            w,
            current.computed.outlineColor.withOpacity(localOpacity),
            outlineRadii);
    }

    if (!current.textContent.empty()) {
        TextStyle textStyle = current.computed.toTextStyle();
        textStyle.color = current.computed.textColor.withOpacity(localOpacity);
        textStyle.textShadow.color = current.computed.textShadow.color.withOpacity(localOpacity);
        drawText(
            current.textContent,
            Vec2(current.contentBox.x - current.scrollOffset.x, current.contentBox.y),
            textStyle,
            current.contentBox.width);
    }

    if (current.overlay == NodeVisualOverlay::Checkmark) {
        const Rect b = current.borderBox;
        const Color checkColor = Color(1.0f, 1.0f, 1.0f, localOpacity);
        const Vec2 p0(b.x + b.width * 0.24f, b.y + b.height * 0.52f);
        const Vec2 p1(b.x + b.width * 0.44f, b.y + b.height * 0.72f);
        const Vec2 p2(b.x + b.width * 0.78f, b.y + b.height * 0.30f);

        auto addSegmentQuad = [this, &checkColor](const Vec2& a, const Vec2& c, float thickness) {
            const Vec2 dir = c - a;
            const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            if (len <= kMinSegmentLength) {
                return;
            }
            const Vec2 normal(-dir.y / len * thickness * 0.5f, dir.x / len * thickness * 0.5f);
            DrawVertex v0;
            v0.position = a + normal;
            v0.primaryColor = checkColor;
            DrawVertex v1 = v0;
            v1.position = c + normal;
            DrawVertex v2 = v0;
            v2.position = c - normal;
            DrawVertex v3 = v0;
            v3.position = a - normal;
            _drawList.addTriangle(v0, v1, v2);
            _drawList.addTriangle(v0, v2, v3);
        };

        addSegmentQuad(p0, p1, kCheckmarkThickness);
        addSegmentQuad(p1, p2, kCheckmarkThickness);
    } else if (current.overlay == NodeVisualOverlay::Caret) {
        const float caretX = std::clamp(
            current.contentBox.x + current.caretOffsetX - current.scrollOffset.x,
            current.contentBox.x,
            std::max(current.contentBox.x, current.contentBox.right() - kCaretRightMargin));
        const float caretH = std::max(kMinCaretHeight, current.computed.fontSize * kCaretHeightScale);
        const float caretY = current.contentBox.y +
            std::max(0.0f, (current.contentBox.height - caretH) * 0.5f);
        _drawList.addFilledRect(
            Rect(caretX, caretY, kCaretWidth, caretH),
            current.computed.textColor.withOpacity(localOpacity));
    }

    if (current.hasClip) {
        _drawList.popClipRect();
    }

    if (!current.children.empty()) {
        const auto allNodes = _layout.nodes();
        if (!hasVaryingZIndex(allNodes, current.children)) {
            for (NodeId childId : current.children) {
                emitLayoutNode(childId);
            }
        } else {
            std::vector<NodeId> orderedChildren = current.children;
            std::stable_sort(
                orderedChildren.begin(),
                orderedChildren.end(),
                [this](NodeId a, NodeId b) {
                    return _layout.node(a).computed.zIndex < _layout.node(b).computed.zIndex;
                });
            for (NodeId childId : orderedChildren) {
                emitLayoutNode(childId);
            }
        }
    }

    if (current.stableKey != 0) {
        _previousBounds[current.stableKey] = CachedNodeBounds{
            worldBorderBox,
            worldClipBox,
            current.hasClip,
            enterOrder,
            _paintOrderCounter
        };
    }

    if (isolateLayer) {
        _drawList.popEffectLayer();
    }

    if (hasLocalTransform) {
        _drawList.popTransform();
    }
}

void Context::pruneRetainedStates() {
    for (auto it = _scrollStates.begin(); it != _scrollStates.end();) {
        if (it->second.lastSeenFrame != _frameIndex) {
            it = _scrollStates.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = _textEditStates.begin(); it != _textEditStates.end();) {
        if (it->second.lastSeenFrame != _frameIndex) {
            it = _textEditStates.erase(it);
        } else {
            ++it;
        }
    }
}

Context* currentContext() {
    return gCurrentContext;
}

void setCurrentContext(Context* context) {
    gCurrentContext = context;
}

void setTheme(Theme themeValue) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setTheme(themeValue);
    }
}

Theme theme() {
    return gCurrentContext != nullptr ? gCurrentContext->theme() : Theme::Dark;
}

void setVar(std::string_view name, const Color& color) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setVar(name, color);
    }
}

void setVar(std::string_view name, std::string_view hexColor) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setVar(name, hexColor);
    }
}

void setVar(std::string_view name, const char* hexColor) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setVar(name, hexColor);
    }
}

void setVar(std::string_view name, const Length& lengthValue) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setVar(name, lengthValue);
    }
}

void setVar(std::string_view name, float pixels) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setVar(name, pixels);
    }
}

void setVar(std::string_view name, int pixels) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setVar(name, pixels);
    }
}
}
