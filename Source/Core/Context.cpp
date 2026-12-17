#include "Core/Context.h"
#include "Icons/SvgPath.h"
#include "Win32/Win32Platform.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace holo {
namespace {
constexpr uint64_t kTextLayoutCacheTtlFrames = 120;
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
    const ComputedStyle::RareData* rare = node.computed.rare;
    Vec2 pivot(
        node.borderBox.x + node.borderBox.width * 0.5f,
        node.borderBox.y + node.borderBox.height * 0.5f);
    if (rare->transformOrigin == AlignMode::Start) {
        pivot = Vec2(node.borderBox.x, node.borderBox.y);
    } else if (rare->transformOrigin == AlignMode::End) {
        pivot = Vec2(node.borderBox.right(), node.borderBox.bottom());
    }

    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    Vec2 effectiveScale = node.computed.scale;
    if (rare->rotateYDegrees != 0.0f) {
        effectiveScale.x *= std::cos(rare->rotateYDegrees * kDegToRad);
    }
    if (rare->rotateXDegrees != 0.0f) {
        effectiveScale.y *= std::cos(rare->rotateXDegrees * kDegToRad);
    }

    Transform2D xform = Transform2D::fromTRS(
        pivot,
        node.computed.translate,
        effectiveScale,
        node.computed.rotateDegrees);

    if (rare->skewDegrees.x != 0.0f || rare->skewDegrees.y != 0.0f) {
        const float skewX = std::tan(rare->skewDegrees.x * kDegToRad);
        const float skewY = std::tan(rare->skewDegrees.y * kDegToRad);
        Transform2D toOrigin;
        toOrigin.tx = -pivot.x;
        toOrigin.ty = -pivot.y;
        Transform2D shear;
        shear.m01 = skewX;
        shear.m10 = skewY;
        Transform2D fromOrigin;
        fromOrigin.tx = pivot.x;
        fromOrigin.ty = pivot.y;
        xform = xform.then(fromOrigin.then(shear.then(toOrigin)));
    }
    return xform;
}

bool isHitOccluderNode(const LayoutNode& node) {
    if (node.flags.disabled ||
        !node.computed.visible ||
        !node.computed.pointerEvents ||
        node.computed.display == DisplayMode::None) {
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
    _frameArena.reset();
    _layout.clear();
    _drawList.clear();
    _drawList.setViewportBounds(Rect(0.0f, 0.0f, safeWidth, safeHeight));

    _containerStack.clear();
    _overlaySavedStacks.clear();
    _overlayRootNode = kInvalidNode;
    _idScopeStack.clear();
    _previousFocusOrder.swap(_focusOrder);
    _focusOrder.clear();
    _previousFocusTrapOrder.swap(_focusTrapOrder);
    _focusTrapOrder.clear();
    _focusTrapDepth = 0;
    _previousWindowChromeRegions.swap(_windowChromeRegions);
    _windowChromeRegions.clear();
    _previousTextInputFocused = _textInputFocusedThisFrame;
    _textInputFocusedThisFrame = false;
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

    const std::vector<uint64_t>& tabPool = _previousFocusTrapOrder.empty()
        ? _previousFocusOrder
        : _previousFocusTrapOrder;
    if (_input.wasKeyPressed(Key::Tab) && !tabPool.empty()) {
        const bool isReverse = _input.isShiftDown();
        const auto currentIt = std::find(tabPool.begin(), tabPool.end(), _focusedId);

        if (currentIt == tabPool.end()) {
            _focusedId = isReverse ? tabPool.back() : tabPool.front();
        } else {
            const ptrdiff_t idx = std::distance(tabPool.begin(), currentIt);
            const ptrdiff_t count = static_cast<ptrdiff_t>(tabPool.size());
            const ptrdiff_t nextIdx = isReverse ? (idx - 1 + count) % count : (idx + 1) % count;
            _focusedId = tabPool[static_cast<size_t>(nextIdx)];
        }
        _focusVisible = true;
    }
}

void Context::endFrame() {
    const auto frameStart = std::chrono::steady_clock::now();
    emitToasts();
    emitDragGhost();
    if (_input.wasMousePressed() && !_clickedFocusThisFrame) {
        _focusedId = 0;
        _focusVisible = false;
    }

    if (!_input.isMouseDown()) {
        _activeId = 0;
        _dragDrop.active = false;
        _dragDrop.pendingPress = false;
    }

    const auto layoutStart = std::chrono::steady_clock::now();
    finalizeLayoutAndEmit();
    const auto layoutEnd = std::chrono::steady_clock::now();

    pruneRetainedStates();
    const auto frameEnd = std::chrono::steady_clock::now();

    _metrics.layoutMs = std::chrono::duration<float, std::milli>(layoutEnd - layoutStart).count();
    _metrics.frameMs = std::chrono::duration<float, std::milli>(frameEnd - frameStart).count();
    _metrics.nodeCount = static_cast<uint32_t>(_layout.nodes().size());
    _metrics.drawCommandCount = static_cast<uint32_t>(_drawList.commands().size());
    _metrics.vertexCount = static_cast<uint32_t>(_drawList.vertices().size());
    _metrics.indexCount = static_cast<uint32_t>(_drawList.indices().size());
    uint32_t layers = 0;
    for (const DrawCommand& cmd : _drawList.commands()) {
        if (cmd.kind == DrawCommandKind::PushLayer) {
            layers += 1;
        }
    }
    _metrics.layerCount = layers;
    _metrics.atlasWidth = _fontAtlas.atlasWidth();
    _metrics.atlasHeight = _fontAtlas.atlasHeight();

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

void Context::setReducedMotion(bool enabled) {
    _reducedMotion = enabled;
}

bool Context::prefersReducedMotion() const {
    return _reducedMotion;
}

void Context::setUiDevMode(bool enabled) {
    _uiDevMode = enabled;
}

bool Context::uiDevMode() const {
    return _uiDevMode;
}

void Context::syncWithSystemSettings() {
    _styleStore.setTheme(Win32Platform::detectSystemTheme());
    _reducedMotion = Win32Platform::detectReducedMotion();
}

void Context::setClipboardCallbacks(ClipboardCallbacks callbacks) {
    _clipboard = std::move(callbacks);
}

std::string Context::readClipboard() const {
    if (_clipboard.getText) {
        return _clipboard.getText();
    }
#if defined(_WIN32)
    std::string osText = Win32Platform::readClipboardText();
    if (!osText.empty()) {
        return osText;
    }
#endif
    return _fallbackClipboard;
}

void Context::writeClipboard(std::string_view utf8Text) {
    _fallbackClipboard = std::string(utf8Text);
    if (_clipboard.setText) {
        _clipboard.setText(utf8Text);
        return;
    }
#if defined(_WIN32)
    Win32Platform::writeClipboardText(utf8Text);
#endif
}

void Context::pushId(uint64_t id) {
    const uint64_t base = _idScopeStack.empty() ? kFnvOffset : _idScopeStack.back();
    const uint64_t mixed = (base ^ (id + kGoldenRatioMix)) * kFnvPrime;
    _idScopeStack.push_back(mixed == 0 ? 1 : mixed);
}

void Context::pushId(std::string_view id) {
    const uint64_t base = _idScopeStack.empty() ? kFnvOffset : _idScopeStack.back();
    _idScopeStack.push_back(hashCombine(base, id, static_cast<uint32_t>(_idScopeStack.size())));
}

void Context::popId() {
    if (!_idScopeStack.empty()) {
        _idScopeStack.pop_back();
    }
}

bool Context::shortcut(Key key, bool ctrl, bool shift, bool alt, bool allowWhileTyping) const {
    if (!_isInsideFrame || !_input.wasKeyPressed(key)) {
        return false;
    }
    if (_input.isCtrlDown() != ctrl || _input.isShiftDown() != shift || _input.isAltDown() != alt) {
        return false;
    }
    if (!allowWhileTyping && (_textInputFocusedThisFrame || _previousTextInputFocused) &&
        !ctrl && !alt && key != Key::Escape) {
        return false;
    }
    return true;
}

void Context::registerWindowChromeRect(WindowHitZone zone, const Rect& bounds) {
    if (!bounds.isEmpty()) {
        _windowChromeRegions.push_back(WindowChromeRegion{bounds, zone});
    }
}

WindowHitZone Context::hitTestWindowChrome(float x, float y) const {
    const Vec2 point(x, y);
    const auto& regions = (!_isInsideFrame && !_windowChromeRegions.empty())
        ? _windowChromeRegions
        : _previousWindowChromeRegions;
    for (size_t i = regions.size(); i > 0; i--) {
        const WindowChromeRegion& reg = regions[i - 1];
        if (reg.bounds.contains(point)) {
            return reg.zone;
        }
    }
    return WindowHitZone::Client;
}

bool Context::wantsWindowDrag(float x, float y) const {
    return hitTestWindowChrome(x, y) == WindowHitZone::TitleBarDrag;
}

const FrameMetrics& Context::metrics() const {
    return _metrics;
}

void Context::markTextInputFocused() {
    _textInputFocusedThisFrame = true;
}

std::string_view Context::visibleLabel(std::string_view rawLabel) const {
    const size_t sep = rawLabel.find("##");
    return sep == std::string_view::npos ? rawLabel : rawLabel.substr(0, sep);
}

Vec2 Context::scrollOffsetFor(uint64_t stableKey) const {
    const ScrollRuntimeState* found = _scrollStates.find(stableKey);
    return found != nullptr ? found->current : Vec2();
}

void Context::setScrollTargetY(uint64_t stableKey, float y) {
    ScrollRuntimeState& state = _scrollStates[stableKey];
    state.target.y = std::max(0.0f, y);
    state.lastSeenFrame = _frameIndex;
}

Rect Context::previousBoundsFor(uint64_t stableKey) const {
    const CachedNodeBounds* found = _previousBounds.find(stableKey);
    return found != nullptr ? found->borderBox : Rect();
}

uint64_t Context::peekWidgetId(std::string_view label) const {
    const uint64_t scopeMix = _idScopeStack.empty() ? 0 : _idScopeStack.back();
    if (_containerStack.empty()) {
        return hashCombine(scopeMix != 0 ? scopeMix : kFnvOffset, label, _rootChildCounter);
    }
    const ContainerStackEntry& top = _containerStack.back();
    const uint64_t seed = scopeMix != 0 ? (top.scopeHash ^ scopeMix) : top.scopeHash;
    return hashCombine(seed, label, top.childCounter);
}

void Context::recordLastWidget(uint64_t widgetId, const Rect& bounds, bool hovered) {
    _lastWidgetId = widgetId;
    _lastWidgetBounds = bounds;
    _lastWidgetHovered = hovered;
}

uint64_t Context::lastWidgetId() const {
    return _lastWidgetId;
}

bool Context::wasLastWidgetHovered() const {
    return _lastWidgetHovered;
}

Rect Context::lastWidgetBounds() const {
    return _lastWidgetBounds;
}

NodeId Context::ensureOverlayRootNode() {
    if (_overlayRootNode == kInvalidNode) {
        _overlayRootNode = _layout.addNode(
            kInvalidNode,
            WidgetType::Box,
            style()
                .position(Absolute)
                .left(0)
                .top(0)
                .width(_viewportSize.x)
                .height(_viewportSize.y)
                .zIndex(10000)
                .pointerEvents(false),
            hashCombine(kFnvOffset, "overlayRoot", 0));
    }
    return _overlayRootNode;
}

void Context::pushOverlay() {
    _overlaySavedStacks.push_back(_containerStack);
    const NodeId rootId = ensureOverlayRootNode();
    _containerStack.clear();
    const uint64_t overlayHash = hashCombine(
        kFnvOffset,
        "overlay",
        static_cast<uint32_t>(_layout.node(rootId).children.size()));
    _containerStack.push_back(ContainerStackEntry{rootId, overlayHash, 0});
}

void Context::popOverlay() {
    if (!_overlaySavedStacks.empty()) {
        _containerStack = std::move(_overlaySavedStacks.back());
        _overlaySavedStacks.pop_back();
    } else if (!_containerStack.empty()) {
        _containerStack.pop_back();
    }
}

void Context::pushFocusScope(bool trapFocus) {
    if (trapFocus) {
        _focusTrapDepth += 1;
    }
}

void Context::popFocusScope() {
    if (_focusTrapDepth > 0) {
        _focusTrapDepth -= 1;
    }
}

PopupRuntimeState& Context::popupState(uint64_t id) {
    PopupRuntimeState& state = _popupStates[id];
    state.lastSeenFrame = _frameIndex;
    return state;
}

DragDropState& Context::dragDropState() {
    return _dragDrop;
}

void Context::pushToast(
    std::string_view title,
    std::string_view message,
    ToastVariant variant,
    float durationSeconds) {
    ToastItem item;
    item.uid = _nextToastId++;
    item.title = std::string(title);
    item.message = std::string(message);
    item.variant = variant;
    const float safeDur = std::max(0.25f, durationSeconds);
    item.remainingSeconds = safeDur;
    item.totalSeconds = safeDur;
    _toasts.push_back(std::move(item));
    if (_toasts.size() > 8) {
        _toasts.erase(_toasts.begin());
    }
}

void Context::setToastPosition(ToastPosition position) {
    _toastPosition = position;
}

ToastPosition Context::toastPosition() const {
    return _toastPosition;
}

std::span<const ToastItem> Context::activeToasts() const {
    return _toasts;
}

void Context::emitToasts() {
    if (_toasts.empty()) {
        return;
    }

    Style anchorStyle = style()
        .position(Absolute)
        .flex(Column)
        .gap(8)
        .width(clamp(240, percent(40), 360))
        .pointerEvents(false);
    if (_toastPosition == ToastPosition::TopRight) {
        anchorStyle = anchorStyle.top(16).right(16);
    } else if (_toastPosition == ToastPosition::TopLeft) {
        anchorStyle = anchorStyle.top(16).left(16);
    } else if (_toastPosition == ToastPosition::BottomLeft) {
        anchorStyle = anchorStyle.bottom(16).left(16);
    } else if (_toastPosition == ToastPosition::TopCenter) {
        anchorStyle = anchorStyle.top(16).left(calc(percent(50) - 180));
    } else if (_toastPosition == ToastPosition::BottomCenter) {
        anchorStyle = anchorStyle.bottom(16).left(calc(percent(50) - 180));
    } else {
        anchorStyle = anchorStyle.bottom(16).right(16);
    }

    pushOverlay();
    const uint64_t stackKey = nextWidgetId("toastContainer");
    const NodeId stackNode = _layout.addNode(currentParentNode(), WidgetType::Box, anchorStyle, stackKey);
    pushContainerNode(stackNode, stackKey);

    for (size_t i = _toasts.size(); i > 0;) {
        i -= 1;
        ToastItem& item = _toasts[i];
        const uint64_t toastKey = hashCombine(kFnvOffset, "toast", static_cast<uint32_t>(item.uid));
        const WidgetInteraction cardInt = interactWidget(toastKey, false, true);
        if (!cardInt.hovered) {
            item.remainingSeconds -= _deltaTime;
        }
        if (item.remainingSeconds <= 0.0f) {
            _toasts.erase(_toasts.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }

        const char* accentVar = "info";
        IconKind iconKind = IconKind::Info;
        if (item.variant == ToastVariant::Success) {
            accentVar = "success";
            iconKind = IconKind::Success;
        } else if (item.variant == ToastVariant::Warning) {
            accentVar = "warning";
            iconKind = IconKind::Warning;
        } else if (item.variant == ToastVariant::Error) {
            accentVar = "danger";
            iconKind = IconKind::Error;
        }

        const Style cardStyle = style()
            .flex(Row)
            .gap(10)
            .padding(12, 14)
            .radius(var("radius"))
            .background(var("surface-elevated"))
            .border(1, var(accentVar))
            .shadow(0.0f, 8.0f, 24.0f, rgba(0, 0, 0, 0.45f))
            .align(Start);
        const NodeId cardNode = _layout.addNode(currentParentNode(), WidgetType::Box, cardStyle, toastKey);

        const NodeId iconNodeId = _layout.addNode(
            cardNode,
            WidgetType::Box,
            style().width(18).height(18).shrink(0.0f).color(var(accentVar)));
        LayoutNode& iconRef = _layout.node(iconNodeId);
        iconRef.overlay = NodeVisualOverlay::Icon;
        iconRef.iconKind = iconKind;

        const NodeId colNode = _layout.addNode(
            cardNode,
            WidgetType::Box,
            style().flex(Column).gap(2).grow(1.0f));
        const NodeId titleNode = _layout.addNode(
            colNode,
            WidgetType::Text,
            style().fontSize(14).fontWeight(600).color(var("text")));
        _layout.node(titleNode).textContent = item.title;
        if (!item.message.empty()) {
            const NodeId msgNode = _layout.addNode(
                colNode,
                WidgetType::Text,
                style().fontSize(13).color(var("text-muted")));
            _layout.node(msgNode).textContent = item.message;
        }

        const uint64_t closeKey = toastKey ^ 0x434C4F53ULL;
        const WidgetInteraction closeInt = interactWidget(closeKey, false, true);
        if (closeInt.clicked) {
            _toasts.erase(_toasts.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }
        const NodeId closeNodeId = _layout.addNode(
            cardNode,
            WidgetType::Button,
            style()
                .width(18)
                .height(18)
                .padding(2)
                .radius(4)
                .shrink(0.0f)
                .cursor(Pointer)
                .color(var("text-muted"))
                .hover(style().color(var("text"))),
            closeKey);
        LayoutNode& closeRef = _layout.node(closeNodeId);
        closeRef.overlay = NodeVisualOverlay::Icon;
        closeRef.iconKind = IconKind::Close;
        closeRef.flags.hovered = closeInt.hovered;
    }

    popContainerNode();
    popOverlay();
}

void Context::emitDragGhost() {
    if (!_dragDrop.active || !_input.isMouseDown()) {
        return;
    }
    const Vec2 mouse = _input.mousePosition();
    pushOverlay();
    const uint64_t ghostKey = nextWidgetId("dragGhost");
    const NodeId ghost = _layout.addNode(
        currentParentNode(),
        WidgetType::Box,
        style()
            .position(Absolute)
            .left(mouse.x + 12.0f)
            .top(mouse.y + 12.0f)
            .padding(6, 12)
            .radius(var("radius"))
            .background(var("surface-elevated"))
            .border(1, var("accent"))
            .opacity(0.9f)
            .pointerEvents(false)
            .shadow(0.0f, 8.0f, 20.0f, rgba(0, 0, 0, 0.45f)),
        ghostKey);
    const NodeId lbl = _layout.addNode(
        ghost,
        WidgetType::Text,
        style().fontSize(13).fontWeight(600).color(var("text")));
    _layout.node(lbl).textContent = _dragDrop.label.empty() ? _dragDrop.data : _dragDrop.label;
    popOverlay();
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
    eval.reducedMotion = _reducedMotion;
    return ComputedStyle::resolve(declared, parentComputed, eval);
}

FrameArena& Context::frameArena() {
    return _frameArena;
}

const TextLayoutResult& Context::resolveTextLayout(
    std::string_view utf8Text,
    const TextStyle& style,
    float maxWidth) {
    int oldW = 0;
    int oldH = 0;
    const TextLayoutResult& result = _textLayoutCache.resolve(
        _fontAtlas,
        utf8Text,
        style,
        maxWidth,
        _frameIndex,
        oldW,
        oldH);
    const int newW = _fontAtlas.atlasWidth();
    const int newH = _fontAtlas.atlasHeight();
    if (newW != oldW || newH != oldH) {
        _drawList.rescaleTextureUvs(
            kFontAtlasTexture,
            static_cast<float>(oldW) / static_cast<float>(newW),
            static_cast<float>(oldH) / static_cast<float>(newH));
    }
    return result;
}

Vec2 Context::measureText(std::string_view utf8Text, const TextStyle& style, float maxWidth) {
    return resolveTextLayout(utf8Text, style, maxWidth).measuredSize;
}

Vec2 Context::drawText(
    std::string_view utf8Text,
    const Vec2& position,
    const TextStyle& style,
    float maxWidth) {
    const TextLayoutResult& layout = resolveTextLayout(utf8Text, style, maxWidth);
    _drawList.addTextLayout(layout, position, style);
    return layout.measuredSize;
}

uint64_t Context::nextWidgetId(std::string_view label) {
    const uint64_t scopeMix = _idScopeStack.empty() ? 0 : _idScopeStack.back();
    if (_containerStack.empty()) {
        const uint32_t idx = _rootChildCounter++;
        return hashCombine(scopeMix != 0 ? scopeMix : kFnvOffset, label, idx);
    }
    ContainerStackEntry& top = _containerStack.back();
    const uint32_t idx = top.childCounter++;
    const uint64_t seed = scopeMix != 0 ? (top.scopeHash ^ scopeMix) : top.scopeHash;
    return hashCombine(seed, label, idx);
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
        if (_focusTrapDepth > 0) {
            _focusTrapOrder.push_back(widgetId);
        }
    } else if (!enabled && _focusedId == widgetId) {
        _focusedId = 0;
        _focusVisible = false;
    }

    const CachedNodeBounds* cachedBounds = _previousBounds.find(widgetId);
    if (cachedBounds != nullptr) {
        result.hasBounds = true;
        result.previousBounds = cachedBounds->borderBox;
    }

    if (enabled && cachedBounds != nullptr) {
        const Vec2 mouse = _input.mousePosition();
        const CachedNodeBounds& cached = *cachedBounds;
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
    recordLastWidget(widgetId, result.previousBounds, result.hovered);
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
    const size_t base = _scratchOrderedChildren.size();
    _scratchOrderedChildren.insert(
        _scratchOrderedChildren.end(),
        current.children.begin(),
        current.children.end());
    std::stable_sort(
        _scratchOrderedChildren.begin() + static_cast<ptrdiff_t>(base),
        _scratchOrderedChildren.end(),
        [&allNodes](NodeId a, NodeId b) {
            return allNodes[static_cast<size_t>(a)].computed.zIndex <
                allNodes[static_cast<size_t>(b)].computed.zIndex;
        });
    const size_t endIdx = _scratchOrderedChildren.size();
    for (size_t i = base; i < endIdx; i++) {
        collectPaintOrder(_scratchOrderedChildren[i], outOrder);
    }
    _scratchOrderedChildren.resize(base);
}

Rect Context::computeSubtreeBounds(NodeId id) const {
    const LayoutNode& current = _layout.node(id);
    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return Rect();
    }

    float expand = current.computed.rare->outlineWidth;
    if (current.computed.rare->outerShadow.isVisible()) {
        const float shadowReach = std::max(std::fabs(current.computed.rare->outerShadow.offset.x),
            std::fabs(current.computed.rare->outerShadow.offset.y)) +
            std::max(0.0f, current.computed.rare->outerShadow.spread) +
            std::max(0.0f, current.computed.rare->outerShadow.blur) * kShadowExtentFactor;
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

    if (!_scrollStates.empty()) {
        for (LayoutNode& node : nodes) {
            if (node.stableKey != 0) {
                if (const ScrollRuntimeState* found = _scrollStates.find(node.stableKey)) {
                    node.scrollOffset = found->current;
                }
            }
        }
    }

    const Vec2 mousePos = _input.mousePosition();
    if (_activeId == 0 && !_previousLiveHoveredKeys.empty()) {
        for (LayoutNode& node : nodes) {
            if (node.stableKey != 0 && !node.flags.hovered && !node.flags.disabled &&
                std::find(_previousLiveHoveredKeys.begin(), _previousLiveHoveredKeys.end(), node.stableKey) !=
                    _previousLiveHoveredKeys.end()) {
                if (const CachedNodeBounds* prev = _previousBounds.find(node.stableKey)) {
                    const bool inPrevClip = !prev->hasClip || prev->clipBox.contains(mousePos);
                    if (inPrevClip && prev->borderBox.contains(mousePos)) {
                        node.flags.hovered = true;
                    }
                }
            }
        }
    }

    propagateParentInteractionStates();
    _layout.compute(_viewportSize, _rootFontSize, _styleStore, _fontAtlas, &_textLayoutCache, _frameIndex);

    _scratchRoots.clear();
    for (NodeId i = 0; i < static_cast<NodeId>(nodes.size()); i++) {
        if (nodes[static_cast<size_t>(i)].parent == kInvalidNode) {
            _scratchRoots.push_back(i);
        }
    }
    if (hasVaryingZIndex(nodes, _scratchRoots)) {
        std::stable_sort(
            _scratchRoots.begin(),
            _scratchRoots.end(),
            [&nodes](NodeId a, NodeId b) {
                return nodes[static_cast<size_t>(a)].computed.zIndex <
                    nodes[static_cast<size_t>(b)].computed.zIndex;
            });
    }

    _scratchPaintOrder.clear();
    for (NodeId rootId : _scratchRoots) {
        collectPaintOrder(rootId, _scratchPaintOrder);
    }

    bool liveHoverChanged = false;
    bool cursorResolved = false;
    bool occludedAbove = false;
    NodeId occludedAncestor = kInvalidNode;
    _currentLiveHoveredKeys.clear();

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

    for (int idx = static_cast<int>(_scratchPaintOrder.size()) - 1; idx >= 0; idx--) {
        const NodeId nodeId = _scratchPaintOrder[static_cast<size_t>(idx)];
        LayoutNode& node = nodes[static_cast<size_t>(nodeId)];
        if (node.flags.disabled ||
            !node.computed.visible ||
            !node.computed.pointerEvents ||
            node.computed.display == DisplayMode::None) {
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

        if (_activeId == 0) {
            if (node.stableKey != 0) {
                _currentLiveHoveredKeys.push_back(node.stableKey);
            }
            if (!node.flags.hovered) {
                node.flags.hovered = true;
                if (_layout.nodeAffectedByHover(nodeId)) {
                    liveHoverChanged = true;
                }
            }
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
    _previousLiveHoveredKeys.swap(_currentLiveHoveredKeys);
    _currentLiveHoveredKeys.clear();

    const Vec2 scrollDelta = _input.scrollDelta();
    bool scrollHandled = false;
    bool needsRecompute = liveHoverChanged;

    if (_layout.hasScrollNodes() || !_scrollStates.empty()) {
        for (int idx = static_cast<int>(_scratchPaintOrder.size()) - 1; idx >= 0; idx--) {
            const NodeId nodeId = _scratchPaintOrder[static_cast<size_t>(idx)];
            LayoutNode& node = nodes[static_cast<size_t>(nodeId)];
            if (node.computed.rare->overflow != OverflowMode::Scroll || node.stableKey == 0) {
                continue;
            }

            ScrollRuntimeState& state = _scrollStates[node.stableKey];
            state.lastSeenFrame = _frameIndex;
            state.target.x = std::clamp(state.target.x, 0.0f, node.maxScroll.x);
            state.target.y = std::clamp(state.target.y, 0.0f, node.maxScroll.y);

            bool draggedScrollbar = false;
            if (node.computed.rare->scrollbarWidth > 0.0f &&
                node.maxScroll.y > 0.0f &&
                node.contentExtent.y > 0.0f &&
                !node.flags.disabled &&
                node.computed.pointerEvents) {
                const float barW = std::max(node.computed.rare->scrollbarWidth, 8.0f);
                const float trackH = node.contentBox.height;
                const float thumbH = std::max(16.0f, trackH * (trackH / node.contentExtent.y));
                const float scrollRatio = std::clamp(state.current.y / node.maxScroll.y, 0.0f, 1.0f);
                const float thumbY = node.contentBox.y + (trackH - thumbH) * scrollRatio;
                const Rect trackRect(node.contentBox.right() - barW, node.contentBox.y, barW, trackH);
                const Rect thumbRect(node.contentBox.right() - barW, thumbY, barW, thumbH);

                if (_input.wasMousePressed() && trackRect.contains(mousePos)) {
                    _draggingScrollbarId = node.stableKey;
                    if (thumbRect.contains(mousePos)) {
                        _scrollbarDragOffset = mousePos.y - thumbY;
                    } else {
                        _scrollbarDragOffset = thumbH * 0.5f;
                    }
                }
                if (_draggingScrollbarId == node.stableKey) {
                    if (_input.isMouseDown()) {
                        const float availTrack = std::max(1.0f, trackH - thumbH);
                        const float targetThumbY = std::clamp(
                            mousePos.y - _scrollbarDragOffset,
                            node.contentBox.y,
                            node.contentBox.y + availTrack);
                        const float ratio = (targetThumbY - node.contentBox.y) / availTrack;
                        state.target.y = ratio * node.maxScroll.y;
                        state.current.y = state.target.y;
                        draggedScrollbar = true;
                    } else {
                        _draggingScrollbarId = 0;
                    }
                }
            }

            const bool insideClip = !node.hasClip || node.clipBox.contains(mousePos);
            if (!scrollHandled &&
                !node.flags.disabled &&
                node.computed.pointerEvents &&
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

                if (node.computed.rare->scrollSnap != ScrollSnapType::None && !node.children.empty()) {
                    if (node.computed.rare->scrollSnap == ScrollSnapType::Y ||
                        node.computed.rare->scrollSnap == ScrollSnapType::Both) {
                        float bestTargetY = state.target.y;
                        float bestDist = 1e9f;
                        const float baseTop = node.contentBox.y - node.scrollOffset.y;
                        for (NodeId childId : node.children) {
                            const LayoutNode& ch = nodes[static_cast<size_t>(childId)];
                            const float snapY = std::clamp((ch.borderBox.y - baseTop), 0.0f, node.maxScroll.y);
                            const float dist = std::fabs(snapY - state.target.y);
                            if (dist < bestDist) {
                                bestDist = dist;
                                bestTargetY = snapY;
                            }
                        }
                        state.target.y = bestTargetY;
                    }
                    if (node.computed.rare->scrollSnap == ScrollSnapType::X ||
                        node.computed.rare->scrollSnap == ScrollSnapType::Both) {
                        float bestTargetX = state.target.x;
                        float bestDist = 1e9f;
                        const float baseLeft = node.contentBox.x - node.scrollOffset.x;
                        for (NodeId childId : node.children) {
                            const LayoutNode& ch = nodes[static_cast<size_t>(childId)];
                            const float snapX = std::clamp((ch.borderBox.x - baseLeft), 0.0f, node.maxScroll.x);
                            const float dist = std::fabs(snapX - state.target.x);
                            if (dist < bestDist) {
                                bestDist = dist;
                                bestTargetX = snapX;
                            }
                        }
                        state.target.x = bestTargetX;
                    }
                }

                if (node.computed.rare->overscrollContain ||
                    node.maxScroll.x > 0.0f ||
                    node.maxScroll.y > 0.0f) {
                    scrollHandled = true;
                }
            }

            if (node.computed.rare->smoothScroll && !draggedScrollbar) {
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
    }

    if (needsRecompute) {
        propagateParentInteractionStates();
        _layout.compute(_viewportSize, _rootFontSize, _styleStore, _fontAtlas, &_textLayoutCache, _frameIndex);
    }

    _motion.step(
        _layout,
        _deltaTime,
        _frameIndex,
        _viewportSize,
        _rootFontSize,
        _styleStore,
        _reducedMotion);

    _previousBounds.reset();
    _previousOccluders.clear();
    _paintOrderCounter = 0;

    _scratchRoots.clear();
    for (NodeId i = 0; i < static_cast<NodeId>(nodes.size()); i++) {
        if (nodes[static_cast<size_t>(i)].parent == kInvalidNode) {
            _scratchRoots.push_back(i);
        }
    }
    if (hasVaryingZIndex(nodes, _scratchRoots)) {
        std::stable_sort(
            _scratchRoots.begin(),
            _scratchRoots.end(),
            [&nodes](NodeId a, NodeId b) {
                return nodes[static_cast<size_t>(a)].computed.zIndex <
                    nodes[static_cast<size_t>(b)].computed.zIndex;
            });
    }

    for (NodeId rootId : _scratchRoots) {
        emitLayoutNode(rootId);
    }
}

void Context::emitLayoutNode(NodeId id) {
    const LayoutNode& current = _layout.node(id);
    if (!current.computed.visible || current.computed.display == DisplayMode::None) {
        return;
    }

    const ComputedStyle::RareData* rare = current.computed.rare;
    const bool mayHaveTransform = current.computed.translate.x != 0.0f ||
        current.computed.translate.y != 0.0f ||
        current.computed.scale.x != 1.0f ||
        current.computed.scale.y != 1.0f ||
        current.computed.rotateDegrees != 0.0f ||
        rare->rotateXDegrees != 0.0f ||
        rare->rotateYDegrees != 0.0f ||
        rare->skewDegrees.x != 0.0f ||
        rare->skewDegrees.y != 0.0f;
    bool hasLocalTransform = false;
    if (mayHaveTransform) {
        const Transform2D localTransform = computeNodeLocalTransform(current);
        hasLocalTransform = !localTransform.isIdentity();
        if (hasLocalTransform) {
            _drawList.pushTransform(localTransform);
        }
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
        if (current.windowHitZone != WindowHitZone::Client) {
            _windowChromeRegions.push_back(WindowChromeRegion{worldBorderBox, current.windowHitZone});
        } else if (!rare->windowDragRegion) {
            _windowChromeRegions.push_back(WindowChromeRegion{worldBorderBox, WindowHitZone::Client});
        }
    }
    if (rare->windowDragRegion) {
        _windowChromeRegions.push_back(WindowChromeRegion{worldBorderBox, WindowHitZone::TitleBarDrag});
    }

    if (current.hasClip) {
        _drawList.pushClipRect(worldClipBox, false);
    }

    bool isSelfClippedOut = false;
    if (current.hasClip) {
        if (worldClipBox.isEmpty()) {
            isSelfClippedOut = true;
        } else {
            float selfMargin = rare->outlineWidth;
            if (rare->outerShadow.isVisible()) {
                const float reach = std::max(
                    std::fabs(rare->outerShadow.offset.x),
                    std::fabs(rare->outerShadow.offset.y)) +
                    std::max(0.0f, rare->outerShadow.spread) +
                    std::max(0.0f, rare->outerShadow.blur) * kShadowExtentFactor;
                selfMargin = std::max(selfMargin, reach);
            }
            if (rare->secondaryShadow.isVisible()) {
                const float reach = std::max(
                    std::fabs(rare->secondaryShadow.offset.x),
                    std::fabs(rare->secondaryShadow.offset.y)) +
                    std::max(0.0f, rare->secondaryShadow.spread) +
                    std::max(0.0f, rare->secondaryShadow.blur) * kShadowExtentFactor;
                selfMargin = std::max(selfMargin, reach);
            }
            const Rect selfBounds(
                worldBorderBox.x - selfMargin,
                worldBorderBox.y - selfMargin,
                worldBorderBox.width + selfMargin * 2.0f,
                worldBorderBox.height + selfMargin * 2.0f);
            isSelfClippedOut = worldClipBox.intersect(selfBounds).isEmpty();
        }
    }

    bool isolateLayer = false;
    float localOpacity = current.computed.opacity;
    if (!isSelfClippedOut) {
        if (rare->backdropBlur > kMinBackdropBlurRadius) {
            _drawList.addBackdropBlur(
                current.borderBox,
                rare->backdropBlur,
                current.computed.radii);
        }

        LayerEffectParams layerEffect;
        layerEffect.opacity = current.computed.opacity;
        layerEffect.blurRadius = rare->blur;
        layerEffect.brightness = rare->brightness;
        layerEffect.grayscale = rare->grayscale;
        layerEffect.saturate = rare->saturate;
        layerEffect.contrast = rare->contrast;
        layerEffect.hueRotateDegrees = rare->hueRotateDegrees;
        layerEffect.sepia = rare->sepia;
        layerEffect.invert = rare->invert;
        layerEffect.maskFadeTop = rare->maskFadeTop;
        layerEffect.maskFadeBottom = rare->maskFadeBottom;
        layerEffect.clipShape = rare->clipShape;
        layerEffect.blendMode = rare->blendMode;
        layerEffect.radii = current.computed.radii;

        isolateLayer = layerEffect.requiresIsolation(!current.children.empty());
        if (isolateLayer) {
            localOpacity = 1.0f;
            Rect subtreeBounds(
                current.borderBox.x,
                current.borderBox.y,
                current.borderBox.width,
                current.borderBox.height);
            float selfExpand = rare->outlineWidth;
            if (rare->outerShadow.isVisible()) {
                const float shadowReach = std::max(
                    std::fabs(rare->outerShadow.offset.x),
                    std::fabs(rare->outerShadow.offset.y)) +
                    std::max(0.0f, rare->outerShadow.spread) +
                    std::max(0.0f, rare->outerShadow.blur) * kShadowExtentFactor;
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

        const bool hasBoxVisual = !current.borderBox.isEmpty() && localOpacity > 0.0f &&
            (current.computed.background.isVisible() ||
                (current.computed.borderWidth > 0.0f && current.computed.borderColor.a > 0.0f) ||
                (rare->outlineWidth > 0.0f && rare->outlineColor.a > 0.0f) ||
                rare->outerShadow.isVisible() ||
                rare->secondaryShadow.isVisible() ||
                rare->insetShadow.isVisible());
        if (hasBoxVisual) {
            ShapeStyle boxShape = current.computed.toShapeStyle();
            boxShape.opacity = localOpacity;
            _drawList.addStyledBox(current.borderBox, boxShape);
        }

        if (current.imageTexture != kNoTexture) {
            Vec2 uvMin(0.0f, 0.0f);
            Vec2 uvMax(1.0f, 1.0f);
            Rect imgRect = current.contentBox;
            if (rare->objectFit != ObjectFit::Fill &&
                current.intrinsicContentSize.x > 0.0f &&
                current.intrinsicContentSize.y > 0.0f &&
                !current.contentBox.isEmpty()) {
                const float srcRatio = current.intrinsicContentSize.x / current.intrinsicContentSize.y;
                const float dstRatio = current.contentBox.width / current.contentBox.height;
                if (rare->objectFit == ObjectFit::Contain) {
                    if (srcRatio > dstRatio) {
                        const float h = current.contentBox.width / srcRatio;
                        imgRect.y += (current.contentBox.height - h) * 0.5f;
                        imgRect.height = h;
                    } else {
                        const float w = current.contentBox.height * srcRatio;
                        imgRect.x += (current.contentBox.width - w) * 0.5f;
                        imgRect.width = w;
                    }
                } else if (rare->objectFit == ObjectFit::Cover) {
                    if (srcRatio > dstRatio) {
                        const float keepU = dstRatio / srcRatio;
                        uvMin.x = (1.0f - keepU) * 0.5f;
                        uvMax.x = 1.0f - uvMin.x;
                    } else {
                        const float keepV = srcRatio / dstRatio;
                        uvMin.y = (1.0f - keepV) * 0.5f;
                        uvMax.y = 1.0f - uvMin.y;
                    }
                }
            }
            _drawList.addTexturedRect(
                imgRect,
                uvMin,
                uvMax,
                Color(1.0f, 1.0f, 1.0f, localOpacity),
                current.imageTexture);
        }

        if (current.hasTextSelection && !current.textContent.empty()) {
            const float selLeft = std::max(
                current.contentBox.x,
                current.contentBox.x +
                    std::min(current.selectionStartX, current.selectionEndX) -
                    current.scrollOffset.x);
            const float selRight = std::min(
                current.contentBox.right(),
                current.contentBox.x +
                    std::max(current.selectionStartX, current.selectionEndX) -
                    current.scrollOffset.x);
            if (selRight > selLeft) {
                const float selH = std::max(kMinCaretHeight, current.computed.fontSize * kCaretHeightScale);
                const float selY = current.contentBox.y +
                    std::max(0.0f, (current.contentBox.height - selH) * 0.5f);
                const Color selCol = rare->selectionColor.value_or(
                    Color(0.29f, 0.55f, 1.0f, 0.35f));
                _drawList.addFilledRect(
                    Rect(selLeft, selY, selRight - selLeft, selH),
                    selCol.withOpacity(localOpacity),
                    CornerRadii(2.0f));
            }
        }

        if (!current.textContent.empty()) {
            TextStyle textStyle = current.computed.toTextStyle();
            textStyle.color = current.computed.textColor.withOpacity(localOpacity);
            textStyle.textShadow.color = rare->textShadow.color.withOpacity(localOpacity);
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
                v0.primaryColor = checkColor.toRgba8();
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
            const Color caretTint = rare->caretColor.value_or(current.computed.textColor);
            _drawList.addFilledRect(
                Rect(caretX, caretY, kCaretWidth, caretH),
                caretTint.withOpacity(localOpacity));
        } else if (current.overlay == NodeVisualOverlay::RadioDot) {
            const Rect b = current.borderBox;
            const float dotSize = std::min(b.width, b.height) * 0.45f;
            const Rect dotRect(
                b.x + (b.width - dotSize) * 0.5f,
                b.y + (b.height - dotSize) * 0.5f,
                dotSize,
                dotSize);
            const Color dotColor = Color(1.0f, 1.0f, 1.0f, localOpacity);
            _drawList.addFilledRect(dotRect, dotColor, CornerRadii(dotSize * 0.5f));
        } else if (current.overlay == NodeVisualOverlay::Icon) {
            const Color iconColor = current.computed.textColor.withOpacity(localOpacity);
            if (current.iconKind != IconKind::None) {
                drawIcon(_drawList, current.iconKind, current.contentBox, iconColor, current.iconStrokeWidth);
            } else if (!current.svgPath.empty()) {
                SvgPath::draw(
                    _drawList,
                    current.svgPath,
                    current.contentBox,
                    iconColor,
                    current.iconStrokeWidth,
                    current.svgFilled,
                    current.svgViewBox);
            }
        } else if (current.overlay == NodeVisualOverlay::Spinner) {
            const Rect box = current.contentBox;
            const float radius = std::max(2.0f, std::min(box.width, box.height) * 0.42f);
            const Vec2 center(box.x + box.width * 0.5f, box.y + box.height * 0.5f);
            const float thickness = std::max(2.0f, radius * 0.22f);
            const Color trackCol = current.computed.textColor.withOpacity(0.18f * localOpacity);
            const Color arcCol = rare->accentColor.value_or(
                current.computed.textColor).withOpacity(localOpacity);
            _drawList.addArcStroke(center, radius, 0.0f, 6.2831853f, thickness, trackCol, 28);
            _drawList.addArcStroke(center, radius, current.spinnerAngle, 4.2f, thickness, arcCol, 24);
        }

        if (rare->overflow == OverflowMode::Scroll &&
            rare->scrollbarWidth > 0.0f &&
            current.maxScroll.y > 0.0f &&
            current.contentExtent.y > 0.0f) {
            const float barW = rare->scrollbarWidth;
            const float trackH = current.contentBox.height;
            const float thumbH = std::max(16.0f, trackH * (trackH / current.contentExtent.y));
            const float scrollRatio = std::clamp(current.scrollOffset.y / current.maxScroll.y, 0.0f, 1.0f);
            const float thumbY = current.contentBox.y + (trackH - thumbH) * scrollRatio;
            const Color trackBg = rare->scrollbarColor.withOpacity(0.22f * localOpacity);
            const float thumbOpacity = _draggingScrollbarId == current.stableKey ? 1.0f : 0.8f;
            _drawList.addFilledRect(
                Rect(current.contentBox.right() - barW, current.contentBox.y, barW, trackH),
                trackBg,
                CornerRadii(barW * 0.5f));
            _drawList.addFilledRect(
                Rect(current.contentBox.right() - barW, thumbY, barW, thumbH),
                rare->scrollbarColor.withOpacity(thumbOpacity * localOpacity),
                CornerRadii(barW * 0.5f));
        }
    }

    if (current.hasClip) {
        _drawList.popClipRect();
    }

    if (!isSelfClippedOut &&
        rare->divideWidth > 0.0f &&
        rare->divideColor.a > 0.0f &&
        current.children.size() > 1) {
        const Color divCol = rare->divideColor.withOpacity(localOpacity);
        const float divW = rare->divideWidth;
        const bool isRow = current.computed.flexDirection == FlexDirection::Row;
        for (size_t c = 0; c + 1 < current.children.size(); c++) {
            const LayoutNode& curChild = _layout.node(current.children[c]);
            const LayoutNode& nextChild = _layout.node(current.children[c + 1]);
            if (curChild.computed.positionMode == PositionMode::Absolute ||
                nextChild.computed.positionMode == PositionMode::Absolute) {
                continue;
            }
            if (isRow) {
                const float midX = (curChild.borderBox.right() + nextChild.borderBox.x) * 0.5f;
                _drawList.addFilledRect(
                    Rect(midX - divW * 0.5f, current.contentBox.y, divW, current.contentBox.height),
                    divCol);
            } else {
                const float midY = (curChild.borderBox.bottom() + nextChild.borderBox.y) * 0.5f;
                _drawList.addFilledRect(
                    Rect(current.contentBox.x, midY - divW * 0.5f, current.contentBox.width, divW),
                    divCol);
            }
        }
    }

    if (!current.children.empty()) {
        const auto allNodes = _layout.nodes();
        if (!hasVaryingZIndex(allNodes, current.children)) {
            for (NodeId childId : current.children) {
                emitLayoutNode(childId);
            }
        } else {
            const size_t base = _scratchOrderedChildren.size();
            _scratchOrderedChildren.insert(
                _scratchOrderedChildren.end(),
                current.children.begin(),
                current.children.end());
            std::stable_sort(
                _scratchOrderedChildren.begin() + static_cast<ptrdiff_t>(base),
                _scratchOrderedChildren.end(),
                [this](NodeId a, NodeId b) {
                    return _layout.node(a).computed.zIndex < _layout.node(b).computed.zIndex;
                });
            const size_t endIdx = _scratchOrderedChildren.size();
            for (size_t i = base; i < endIdx; i++) {
                emitLayoutNode(_scratchOrderedChildren[i]);
            }
            _scratchOrderedChildren.resize(base);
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
    _scrollStates.eraseIf([this](uint64_t, const ScrollRuntimeState& state) {
        return state.lastSeenFrame != _frameIndex;
    });
    _textEditStates.eraseIf([this](uint64_t, const TextEditState& state) {
        return state.lastSeenFrame != _frameIndex;
    });
    _popupStates.eraseIf([this](uint64_t, const PopupRuntimeState& state) {
        return state.lastSeenFrame != _frameIndex && !state.open;
    });
    _textLayoutCache.sweep(_frameIndex, kTextLayoutCacheTtlFrames);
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

void setUiDevMode(bool enabled) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->setUiDevMode(enabled);
    }
}

bool uiDevMode() {
    return gCurrentContext != nullptr && gCurrentContext->uiDevMode();
}

void pushId(uint64_t id) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->pushId(id);
    }
}

void pushId(std::string_view id) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->pushId(id);
    }
}

void popId() {
    if (gCurrentContext != nullptr) {
        gCurrentContext->popId();
    }
}

bool shortcut(Key key, bool ctrl, bool shift, bool alt, bool allowWhileTyping) {
    return gCurrentContext != nullptr &&
        gCurrentContext->shortcut(key, ctrl, shift, alt, allowWhileTyping);
}

Theme detectSystemTheme() {
    return Win32Platform::detectSystemTheme();
}

bool detectSystemReducedMotion() {
    return Win32Platform::detectReducedMotion();
}
}
