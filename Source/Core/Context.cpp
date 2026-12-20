#include "Core/Context.h"
#include "Drawing/ImageLoader.h"
#include "Icons/SvgDocument.h"
#include "Icons/SvgPath.h"
#include "Linux/LinuxPlatform.h"
#include "MacOS/MacOSPlatform.h"
#include "Win32/Win32Accessibility.h"
#include "Win32/Win32Platform.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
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
    if (rare->perspective > 1.0f && (rare->rotateXDegrees != 0.0f || rare->rotateYDegrees != 0.0f)) {
        const float depthOffset =
            std::fabs(std::sin(rare->rotateYDegrees * kDegToRad)) * node.borderBox.width * 0.5f +
            std::fabs(std::sin(rare->rotateXDegrees * kDegToRad)) * node.borderBox.height * 0.5f;
        const float perspScale = rare->perspective / (rare->perspective + depthOffset);
        effectiveScale.x *= perspScale;
        effectiveScale.y *= perspScale;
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

float computeTextOffsetY(const LayoutNode& node, float measuredHeight) {
    if (node.computed.alignItems == AlignMode::Center) {
        return std::max(0.0f, (node.contentBox.height - measuredHeight) * 0.5f);
    }
    if (node.computed.alignItems == AlignMode::End) {
        return std::max(0.0f, node.contentBox.height - measuredHeight);
    }
    if (node.widgetType == WidgetType::TextInput &&
        !node.a11y.multiLine &&
        node.computed.alignItems == AlignMode::Stretch) {
        return std::max(0.0f, (node.contentBox.height - measuredHeight) * 0.5f);
    }
    return 0.0f;
}

bool isHitOccluderNode(const LayoutNode& node) {
    if (node.flags.disabled ||
        !node.computed.visible ||
        !node.computed.pointerEvents ||
        node.computed.display == DisplayMode::None ||
        node.computed.rare->visibilityMode == VisibilityMode::Hidden) {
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

struct ScrollBarMetrics {
    bool hasY = false;
    bool hasX = false;
    float barWidth = 0.0f;
    Rect yTrack;
    Rect yThumb;
    float yAvailTrack = 1.0f;
    Rect xTrack;
    Rect xThumb;
    float xAvailTrack = 1.0f;
};

ScrollBarMetrics computeScrollBarMetrics(
    const LayoutNode& node,
    const Vec2& scrollOffset,
    bool forHitTest) {
    ScrollBarMetrics out;
    const ComputedStyle::RareData* rare = node.computed.rare;
    if (rare == nullptr || rare->scrollbarWidth <= 0.0f) {
        return out;
    }
    const OverflowMode effOvX = rare->overflowX.value_or(rare->overflow);
    const OverflowMode effOvY = rare->overflowY.value_or(rare->overflow);
    if (effOvX != OverflowMode::Scroll && effOvY != OverflowMode::Scroll) {
        return out;
    }

    out.hasY = effOvY == OverflowMode::Scroll && node.maxScroll.y > 0.0f && node.contentExtent.y > 0.0f;
    out.hasX = effOvX == OverflowMode::Scroll && node.maxScroll.x > 0.0f && node.contentExtent.x > 0.0f;
    if (!out.hasY && !out.hasX) {
        return out;
    }

    const float barW = forHitTest ? std::max(rare->scrollbarWidth, 10.0f) : rare->scrollbarWidth;
    out.barWidth = barW;

    const float bLeft = node.computed.effectiveBorderLeft();
    const float bTop = node.computed.effectiveBorderTop();
    const float bRight = node.computed.effectiveBorderRight();
    const float bBottom = node.computed.effectiveBorderBottom();
    const float vpLeft = node.borderBox.x + bLeft;
    const float vpTop = node.borderBox.y + bTop;
    const float vpRight = std::max(vpLeft, node.borderBox.right() - bRight);
    const float vpBottom = std::max(vpTop, node.borderBox.bottom() - bBottom);
    const float vpW = vpRight - vpLeft;
    const float vpH = vpBottom - vpTop;

    const bool hasPadding = node.computed.padding.right > 0.0f ||
        node.computed.padding.bottom > 0.0f ||
        node.computed.padding.top > 0.0f;
    const float edgeInset = hasPadding ? 3.0f : 0.0f;
    const float endGap = hasPadding ? 4.0f : 0.0f;
    const float cornerReserve = (out.hasX && out.hasY) ? (barW + endGap) : endGap;

    if (out.hasY) {
        const float trackX = std::max(vpLeft, vpRight - edgeInset - barW);
        const float trackY = vpTop + endGap;
        const float trackH = std::max(16.0f, vpH - endGap - cornerReserve);
        const float thumbH = std::min(
            trackH,
            std::max(28.0f, trackH * (vpH / std::max(vpH, node.contentExtent.y))));
        const float ratioY = std::clamp(scrollOffset.y / node.maxScroll.y, 0.0f, 1.0f);
        out.yAvailTrack = std::max(1.0f, trackH - thumbH);
        const float thumbY = trackY + (trackH - thumbH) * ratioY;
        out.yTrack = Rect(trackX, trackY, barW, trackH);
        out.yThumb = Rect(trackX, thumbY, barW, thumbH);
    }

    if (out.hasX) {
        const float trackX = vpLeft + endGap;
        const float trackY = std::max(vpTop, vpBottom - edgeInset - barW);
        const float trackW = std::max(16.0f, vpW - endGap - cornerReserve);
        const float thumbW = std::min(
            trackW,
            std::max(28.0f, trackW * (vpW / std::max(vpW, node.contentExtent.x))));
        const float ratioX = std::clamp(scrollOffset.x / node.maxScroll.x, 0.0f, 1.0f);
        out.xAvailTrack = std::max(1.0f, trackW - thumbW);
        const float thumbX = trackX + (trackW - thumbW) * ratioX;
        out.xTrack = Rect(trackX, trackY, trackW, barW);
        out.xThumb = Rect(thumbX, trackY, thumbW, barW);
    }

    return out;
}
}

Context::Context() {
    if (gCurrentContext == nullptr) {
        gCurrentContext = this;
    }
}

Context::~Context() {
    _externalPopups.eraseIf([this](uint64_t, const ExternalPopupWindow& popup) {
        if (popup.hostHandle != 0 && _popupWindowCallbacks.destroyPopupWindow) {
            _popupWindowCallbacks.destroyPopupWindow(popup.hostHandle);
        }
        return true;
    });
    if (_nativeHookAttached && _nativeWindowHandle != nullptr) {
        Win32Platform::detachWindowHook(_nativeWindowHandle);
        _nativeHookAttached = false;
    }
    clearImageTextureCache();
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
    _framebufferSize = Vec2(safeWidth, safeHeight);

    float computedScale = _viewportScale;
    if (_scaleMode == ScaleMode::DpiAware) {
        computedScale = platformDpiScale() * _viewportScale;
    } else if (_scaleMode == ScaleMode::ReferenceHeight) {
        if (safeHeight > 0.0f && _referenceResolution.y > 0.0f) {
            computedScale = (safeHeight / _referenceResolution.y) * _viewportScale;
        }
    } else if (_scaleMode == ScaleMode::ReferenceFit) {
        if (safeWidth > 0.0f && safeHeight > 0.0f &&
            _referenceResolution.x > 0.0f && _referenceResolution.y > 0.0f) {
            const float scaleX = safeWidth / _referenceResolution.x;
            const float scaleY = safeHeight / _referenceResolution.y;
            computedScale = std::min(scaleX, scaleY) * _viewportScale;
        }
    }
    _effectiveScale = std::clamp(computedScale, 0.5f, 4.0f);

    const float logicalWidth = safeWidth / _effectiveScale;
    const float logicalHeight = safeHeight / _effectiveScale;
    const float logicalMouseX = mouseX / _effectiveScale;
    const float logicalMouseY = mouseY / _effectiveScale;

    _viewportSize = Vec2(logicalWidth, logicalHeight);
    _fontAtlas.setRasterScale(_effectiveScale);
    _drawList.setPixelScale(_effectiveScale);
    _deltaTime = deltaSeconds > 0.0f ? deltaSeconds : kDefaultFrameDeltaSeconds;
    _isInsideFrame = true;
    _frameIndex += 1;

    _activeAccessibleActions.clear();
    {
        std::lock_guard<std::mutex> lock(_accessibleActionMutex);
        _activeAccessibleActions.swap(_pendingAccessibleActions);
    }
    if (_accessibilityCallbacks.onActionRequested) {
        for (const AccessibleActionRequest& req : _activeAccessibleActions) {
            _accessibilityCallbacks.onActionRequested(req.nodeId, req.action, req.textValue);
        }
    }

    _input.beginFrame(logicalMouseX, logicalMouseY, mouseDown);
    _frameArena.reset();
    _layout.clear();
    _drawList.clear();
    _drawList.setViewportBounds(Rect(0.0f, 0.0f, logicalWidth, logicalHeight));

    _containerStack.clear();
    _richTextStack.clear();
    _overlaySavedStacks.clear();
    _overlayRootNode = kInvalidNode;
    _idScopeStack.clear();
    _previousFocusOrder.swap(_focusOrder);
    _focusOrder.clear();
    _previousFocusTrapOrder.swap(_focusTrapOrder);
    _focusTrapOrder.clear();
    _focusTrapDepth = 0;
    _previousHadFocusTrap = _hadFocusTrapThisFrame;
    _hadFocusTrapThisFrame = false;
    _disabledStack.clear();
    _disabledDepth = 0;
    _previousWindowFrameRegions.swap(_windowFrameRegions);
    _windowFrameRegions.clear();
    _previousTextInputFocused = _textInputFocusedThisFrame;
    _textInputFocusedThisFrame = false;
    _hoveredId = 0;
    _clickedFocusThisFrame = false;
    _rootChildCounter = 0;
    _activeCursor = CursorKind::Default;
    _hasExplicitCursor = false;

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
        _draggingScrollbarId = 0;
        _draggingScrollbarHorizontal = false;
        _dragDrop.active = false;
        _dragDrop.pendingPress = false;
    }

    if (_hadFocusTrapThisFrame && _focusedId != 0 &&
        std::find(_focusTrapOrder.begin(), _focusTrapOrder.end(), _focusedId) == _focusTrapOrder.end()) {
        _focusedId = 0;
        _focusVisible = false;
        for (LayoutNode& node : _layout.nodesMutable()) {
            if (node.flags.focused || node.flags.focusVisible) {
                node.flags.focused = false;
                node.flags.focusVisible = false;
            }
        }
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

    if (_accessibilityCallbacks.onTreeUpdated ||
        _accessibilityCallbacks.onFocusChanged ||
        _accessibilityEnabled ||
        (_nativeHookAttached && _nativeWindowHandle != nullptr)) {
        rebuildAccessibleTree();
    }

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

void Context::setCompositionText(std::string_view utf8Preedit, int cursorOffset) {
    _input.setCompositionText(utf8Preedit, cursorOffset);
}

void Context::setTouchPoint(uint64_t touchId, float x, float y, TouchPhase phase) {
    const float invScale = _effectiveScale > 0.0f ? (1.0f / _effectiveScale) : 1.0f;
    _input.setTouchPoint(touchId, x * invScale, y * invScale, phase);
}

void Context::addPinchDelta(float deltaScale, float centerX, float centerY) {
    const float invScale = _effectiveScale > 0.0f ? (1.0f / _effectiveScale) : 1.0f;
    _input.addPinchDelta(deltaScale, centerX * invScale, centerY * invScale);
}

void Context::addDroppedFile(std::string_view filePath) {
    _input.addDroppedFile(filePath);
}

void Context::addDroppedFiles(std::span<const std::string> filePaths) {
    _input.addDroppedFiles(filePaths);
}

std::span<const TouchPoint> Context::activeTouches() const {
    return _input.activeTouches();
}

const PinchGestureState& Context::pinchGesture() const {
    return _input.pinchGesture();
}

std::span<const std::string> Context::droppedFiles() const {
    return _input.droppedFiles();
}

bool Context::hasDroppedFiles() const {
    return _input.hasDroppedFiles();
}

bool Context::loadFontFromFile(
    std::string_view familyName,
    std::string_view filePath,
    int weight,
    bool italic) {
    _textLayoutCache.clear();
    return _fontAtlas.addFontFromFile(familyName, filePath, weight, italic);
}

bool Context::loadFontFromMemory(
    std::string_view familyName,
    std::span<const uint8_t> ttfBytes,
    int weight,
    bool italic) {
    _textLayoutCache.clear();
    return _fontAtlas.addFontFromMemory(familyName, ttfBytes, weight, italic);
}

bool Context::setDefaultFont(std::string_view familyName) {
    _textLayoutCache.clear();
    return _fontAtlas.setDefaultFont(familyName);
}

bool Context::addFallbackFont(std::string_view familyName) {
    _textLayoutCache.clear();
    return _fontAtlas.addFallbackFont(familyName);
}

bool Context::loadSystemDefaultFont() {
    auto fileExists = [](const char* path) {
        std::ifstream f(path, std::ios::binary);
        return f.good();
    };

    bool loadedPrimary = false;
#if defined(_WIN32)
    struct WinFontCandidate {
        const char* path;
        int weight;
        bool italic;
    };
    constexpr std::array<WinFontCandidate, 3> kWinFonts = {{
        {"C:/Windows/Fonts/segoeui.ttf", 400, false},
        {"C:/Windows/Fonts/segoeuib.ttf", 700, false},
        {"C:/Windows/Fonts/segoeuii.ttf", 400, true}
    }};
    for (const WinFontCandidate& cand : kWinFonts) {
        if (fileExists(cand.path) &&
            loadFontFromFile("SystemUI", cand.path, cand.weight, cand.italic)) {
            loadedPrimary = true;
        }
    }
    if (loadedPrimary) {
        setDefaultFont("SystemUI");
        if (fileExists("C:/Windows/Fonts/seguisym.ttf") &&
            loadFontFromFile("SystemSymbol", "C:/Windows/Fonts/seguisym.ttf", 400, false)) {
            addFallbackFont("SystemSymbol");
        }
        return true;
    }
#elif defined(__APPLE__)
    constexpr std::array<const char*, 3> kMacFonts = {
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf"
    };
    for (const char* path : kMacFonts) {
        if (fileExists(path) && loadFontFromFile("SystemUI", path, 400, false)) {
            setDefaultFont("SystemUI");
            loadedPrimary = true;
            break;
        }
    }
#elif defined(__linux__)
    constexpr std::array<const char*, 4> kLinuxFonts = {
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf"
    };
    for (const char* path : kLinuxFonts) {
        if (fileExists(path) && loadFontFromFile("SystemUI", path, 400, false)) {
            setDefaultFont("SystemUI");
            loadedPrimary = true;
            break;
        }
    }
#endif
    return loadedPrimary;
}

void Context::setViewportScale(float scale) {
    if (scale >= 0.5f && scale <= 4.0f) {
        _viewportScale = scale;
    }
}

float Context::viewportScale() const {
    return _viewportScale;
}

void Context::setScaleMode(ScaleMode mode) {
    _scaleMode = mode;
}

ScaleMode Context::scaleMode() const {
    return _scaleMode;
}

void Context::setReferenceResolution(float width, float height) {
    if (width > 0.0f && height > 0.0f) {
        _referenceResolution = Vec2(width, height);
    }
}

Vec2 Context::referenceResolution() const {
    return _referenceResolution;
}

float Context::effectiveScale() const {
    return _effectiveScale;
}

void Context::setTheme(Theme themeValue) {
    _styleStore.setTheme(themeValue);
}

bool Context::setTheme(std::string_view themeName) {
    return _styleStore.setTheme(themeName);
}

Theme Context::theme() const {
    return _styleStore.theme();
}

void Context::registerTheme(std::string_view name, const ThemePreset& preset) {
    _styleStore.registerTheme(name, preset);
}

bool Context::unregisterTheme(std::string_view name) {
    return _styleStore.unregisterTheme(name);
}

bool Context::hasTheme(std::string_view name) const {
    return _styleStore.hasTheme(name);
}

std::string_view Context::activeCustomTheme() const {
    return _styleStore.activeCustomTheme();
}

std::vector<std::string> Context::customThemeNames() const {
    return _styleStore.customThemeNames();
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
    if (!enabled && _liveDebugBridge != nullptr) {
        _liveDebugBridge->stopHttpServer();
    }
}

bool Context::uiDevMode() const {
    return _uiDevMode;
}

DevToolsState& Context::devToolsState() {
    return _devToolsState;
}

const DevToolsState& Context::devToolsState() const {
    return _devToolsState;
}

bool Context::enableLiveDebugger(uint16_t port, std::string_view jsonOutputDir) {
    if (!_uiDevMode) {
        return false;
    }
    if (_liveDebugBridge == nullptr) {
        _liveDebugBridge = std::make_unique<LiveDebugBridge>();
    }
    if (!jsonOutputDir.empty()) {
        _liveDebugBridge->setLiveJsonDirectory(jsonOutputDir);
    }
    if (port > 0) {
        return _liveDebugBridge->startHttpServer(port);
    }
    return true;
}

void Context::disableLiveDebugger() {
    if (_liveDebugBridge != nullptr) {
        _liveDebugBridge->stopHttpServer();
        _liveDebugBridge.reset();
    }
}

LiveDebugBridge* Context::liveDebugBridge() {
    return _liveDebugBridge.get();
}

std::string Context::exportDebugSnapshotJson(const UiDebugOptions& options) const {
    return UiDebugJson::exportSnapshot(*this, options);
}

std::string Context::exportDebugDiffJson(UiDebugSession& session) const {
    return UiDebugJson::exportDiff(*this, session);
}

std::vector<UiLayoutAnomaly> Context::detectDebugAnomalies() const {
    return UiDebugJson::detectAnomalies(*this);
}

void Context::syncWithSystemSettings() {
    Theme detectedTheme = Theme::Dark;
    bool isReducedMotion = false;
#if defined(_WIN32)
    detectedTheme = Win32Platform::detectSystemTheme();
    isReducedMotion = Win32Platform::detectReducedMotion();
#elif defined(__APPLE__)
    detectedTheme = MacOSPlatform::detectSystemTheme();
    isReducedMotion = MacOSPlatform::detectReducedMotion();
#elif defined(__linux__)
    detectedTheme = LinuxPlatform::detectSystemTheme();
    isReducedMotion = LinuxPlatform::detectReducedMotion();
#endif
    if (_platformCallbacks.detectSystemTheme) {
        detectedTheme = _platformCallbacks.detectSystemTheme();
    }
    if (_platformCallbacks.detectReducedMotion) {
        isReducedMotion = _platformCallbacks.detectReducedMotion();
    }
    _styleStore.setTheme(detectedTheme);
    _reducedMotion = isReducedMotion;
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
#elif defined(__APPLE__)
    std::string osText = MacOSPlatform::readClipboardText();
#elif defined(__linux__)
    std::string osText = LinuxPlatform::readClipboardText();
#else
    std::string osText;
#endif
    if (!osText.empty()) {
        return osText;
    }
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
#elif defined(__APPLE__)
    MacOSPlatform::writeClipboardText(utf8Text);
#elif defined(__linux__)
    LinuxPlatform::writeClipboardText(utf8Text);
#endif
}

void Context::setTextureCallbacks(TextureCallbacks callbacks) {
    _textureCallbacks = std::move(callbacks);
}

CachedImageTexture Context::loadImageTexture(std::string_view filePath) {
    if (filePath.empty()) {
        return {};
    }
    const uint64_t key = hashCombine(kFnvOffset, filePath, 0u);
    if (const CachedImageTexture* cached = _imageTextureCache.find(key)) {
        return *cached;
    }
    if (!_textureCallbacks.createTextureRgba8) {
        return {};
    }
    const DecodedImage decoded = ImageLoader::loadFromFile(filePath);
    if (!decoded.isValid()) {
        return {};
    }
    const TextureId texId = _textureCallbacks.createTextureRgba8(
        decoded.width,
        decoded.height,
        decoded.pixelsRgba8.data());
    if (texId == kNoTexture) {
        return {};
    }
    const CachedImageTexture entry{
        texId,
        Vec2(static_cast<float>(decoded.width), static_cast<float>(decoded.height))
    };
    _imageTextureCache[key] = entry;
    return entry;
}

CachedImageTexture Context::loadImageTextureFromMemory(
    std::string_view cacheKey,
    std::span<const uint8_t> encodedBytes) {
    const uint64_t key = !cacheKey.empty()
        ? hashCombine(kFnvOffset, cacheKey, 0u)
        : hashCombine(
            kFnvOffset,
            std::string_view(
                reinterpret_cast<const char*>(encodedBytes.data()),
                std::min<size_t>(encodedBytes.size(), 64u)),
            static_cast<uint32_t>(encodedBytes.size()));
    if (const CachedImageTexture* cached = _imageTextureCache.find(key)) {
        return *cached;
    }
    if (!_textureCallbacks.createTextureRgba8) {
        return {};
    }
    const DecodedImage decoded = ImageLoader::loadFromMemory(encodedBytes);
    if (!decoded.isValid()) {
        return {};
    }
    const TextureId texId = _textureCallbacks.createTextureRgba8(
        decoded.width,
        decoded.height,
        decoded.pixelsRgba8.data());
    if (texId == kNoTexture) {
        return {};
    }
    const CachedImageTexture entry{
        texId,
        Vec2(static_cast<float>(decoded.width), static_cast<float>(decoded.height))
    };
    _imageTextureCache[key] = entry;
    return entry;
}

void Context::clearImageTextureCache() {
    if (_textureCallbacks.destroyTexture) {
        _imageTextureCache.eraseIf([&](uint64_t, const CachedImageTexture& entry) {
            if (entry.textureId != kNoTexture) {
                _textureCallbacks.destroyTexture(entry.textureId);
            }
            return true;
        });
    } else {
        _imageTextureCache.clear();
    }
}

uint64_t Context::loadSvgDocument(std::string_view filePath) {
    if (filePath.empty()) {
        return 0;
    }
    const uint64_t key = hashCombine(kFnvOffset, filePath, 1u);
    if (_svgCache.find(key) != nullptr) {
        return key;
    }
    SvgDocumentData parsed = SvgDocument::parseFile(filePath);
    if (!parsed.isValid()) {
        return 0;
    }
    _svgCache[key] = std::move(parsed);
    return key;
}

uint64_t Context::loadSvgDocumentFromMemory(std::string_view svgXml) {
    if (svgXml.empty()) {
        return 0;
    }
    const uint64_t key = hashCombine(kFnvOffset, svgXml, 2u);
    if (_svgCache.find(key) != nullptr) {
        return key;
    }
    SvgDocumentData parsed = SvgDocument::parse(svgXml);
    if (!parsed.isValid()) {
        return 0;
    }
    _svgCache[key] = std::move(parsed);
    return key;
}

const SvgDocumentData* Context::findSvgDocument(uint64_t docKey) const {
    return docKey != 0 ? _svgCache.find(docKey) : nullptr;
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

void Context::registerWindowFrameRect(WindowHitZone zone, const Rect& bounds) {
    if (!bounds.isEmpty()) {
        _windowFrameRegions.push_back(WindowFrameRegion{bounds, Rect(), false, zone});
    }
}

WindowHitZone Context::hitTestWindowFrame(float x, float y) const {
    const Vec2 point(x, y);
    const auto& regions = (!_isInsideFrame && !_windowFrameRegions.empty())
        ? _windowFrameRegions
        : _previousWindowFrameRegions;
    for (size_t i = regions.size(); i > 0; i--) {
        const WindowFrameRegion& reg = regions[i - 1];
        const bool insideClip = !reg.hasClip || reg.clipBox.contains(point);
        if (insideClip && reg.bounds.contains(point)) {
            return reg.zone;
        }
    }
    return WindowHitZone::Client;
}

bool Context::wantsWindowDrag(float x, float y) const {
    return hitTestWindowFrame(x, y) == WindowHitZone::TitleBarDrag;
}

void Context::bindNativeWindow(void* nativeWindowHandle, bool attachPlatformHook) {
    if (_nativeHookAttached && _nativeWindowHandle != nullptr &&
        _nativeWindowHandle != nativeWindowHandle) {
        Win32Platform::detachWindowHook(_nativeWindowHandle);
        _nativeHookAttached = false;
    }
    _nativeWindowHandle = nativeWindowHandle;
    if (nativeWindowHandle == nullptr) {
        _nativeHookAttached = false;
        return;
    }
    if (attachPlatformHook) {
        _nativeHookAttached = Win32Platform::attachWindowHook(nativeWindowHandle, this);
    }
    Win32Platform::setTitleBarVisible(nativeWindowHandle, _windowAppearance.titleBarVisible);
    Win32Platform::applyWindowAppearance(
        nativeWindowHandle,
        _windowAppearance.backdrop,
        _windowAppearance.darkTitleBar,
        _windowAppearance.roundedCorners);
}

void* Context::nativeWindowHandle() const {
    return _nativeWindowHandle;
}

void Context::setTitleBarVisible(bool visible) {
    _windowAppearance.titleBarVisible = visible;
    if (_windowCallbacks.onSetTitleBarVisible) {
        _windowCallbacks.onSetTitleBarVisible(visible);
    } else if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        Win32Platform::setTitleBarVisible(_nativeWindowHandle, visible);
#elif defined(__APPLE__)
        MacOSPlatform::setTitleBarVisible(_nativeWindowHandle, visible);
#elif defined(__linux__)
        LinuxPlatform::setTitleBarVisible(_nativeWindowHandle, visible);
#endif
    }
}

bool Context::isTitleBarVisible() const {
    return _windowAppearance.titleBarVisible;
}

void Context::setWindowAppearance(
    WindowBackdrop backdrop,
    bool darkTitleBar,
    bool roundedCorners) {
    _windowAppearance.backdrop = backdrop;
    _windowAppearance.darkTitleBar = darkTitleBar;
    _windowAppearance.roundedCorners = roundedCorners;
    if (_windowCallbacks.onApplyAppearance) {
        _windowCallbacks.onApplyAppearance(_windowAppearance);
    } else if (_nativeWindowHandle != nullptr) {
        Win32Platform::applyWindowAppearance(
            _nativeWindowHandle,
            backdrop,
            darkTitleBar,
            roundedCorners);
    }
}

void Context::setWindowAppearance(const WindowAppearance& appearance) {
    const bool titleChanged = _windowAppearance.titleBarVisible != appearance.titleBarVisible;
    _windowAppearance = appearance;
    if (titleChanged) {
        setTitleBarVisible(appearance.titleBarVisible);
    }
    setWindowAppearance(appearance.backdrop, appearance.darkTitleBar, appearance.roundedCorners);
}

const WindowAppearance& Context::windowAppearance() const {
    return _windowAppearance;
}

void Context::setWindowCallbacks(WindowCallbacks callbacks) {
    _windowCallbacks = std::move(callbacks);
}

void Context::setPlatformCallbacks(PlatformCallbacks callbacks) {
    _platformCallbacks = std::move(callbacks);
}

void Context::setPopupWindowCallbacks(PopupWindowCallbacks callbacks) {
    _popupWindowCallbacks = std::move(callbacks);
}

void Context::setAccessibilityCallbacks(AccessibilityCallbacks callbacks) {
    _accessibilityCallbacks = std::move(callbacks);
}

void Context::setAccessibilityEnabled(bool enabled) {
    _accessibilityEnabled = enabled;
}

bool Context::accessibilityEnabled() const {
    return _accessibilityEnabled;
}

void Context::queueAccessibleAction(
    uint64_t nodeId,
    AccessibleAction action,
    std::string_view textValue,
    double numericValue) {
    if (nodeId == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(_accessibleActionMutex);
    _pendingAccessibleActions.push_back(AccessibleActionRequest{
        nodeId,
        action,
        std::string(textValue),
        numericValue
    });
}

bool Context::consumeAccessibleAction(
    uint64_t nodeId,
    AccessibleAction action,
    std::string* outText,
    double* outNumeric) {
    if (nodeId == 0 || _activeAccessibleActions.empty()) {
        return false;
    }
    for (size_t i = 0; i < _activeAccessibleActions.size(); i++) {
        const AccessibleActionRequest& req = _activeAccessibleActions[i];
        if (req.nodeId == nodeId && req.action == action) {
            if (outText != nullptr) {
                *outText = req.textValue;
            }
            if (outNumeric != nullptr) {
                *outNumeric = req.numericValue;
            }
            _activeAccessibleActions.erase(
                _activeAccessibleActions.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

void Context::rebuildAccessibleTree() {
    AccessibilityTree::build(_layout.nodes(), _accessibleNodes);
    if (_accessibilityCallbacks.onTreeUpdated) {
        _accessibilityCallbacks.onTreeUpdated(_accessibleNodes);
    }
    if (_accessibilityCallbacks.onFocusChanged) {
        for (const AccessibleNode& node : _accessibleNodes) {
            if (node.focused && node.id != _lastAccessibleFocusId) {
                _lastAccessibleFocusId = node.id;
                _accessibilityCallbacks.onFocusChanged(node);
                break;
            }
        }
        if (_focusedId == 0) {
            _lastAccessibleFocusId = 0;
        }
    }
    if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        Win32Accessibility::syncTree(_nativeWindowHandle, *this, _accessibleNodes, _effectiveScale);
#elif defined(__linux__)
        LinuxPlatform::syncAccessibility(_nativeWindowHandle, _accessibleNodes, _effectiveScale);
#elif defined(__APPLE__)
        MacOSPlatform::syncAccessibility(_nativeWindowHandle, _accessibleNodes, _effectiveScale);
#endif
    }
}

std::span<const AccessibleNode> Context::accessibleNodes() const {
    return _accessibleNodes;
}

std::string Context::dumpLayoutSummary() const {
    std::string out;
    const auto nodes = _layout.nodes();
    char line[160]{};
    for (size_t i = 0; i < nodes.size(); i++) {
        const LayoutNode& n = nodes[i];
        if (!n.computed.visible || n.computed.display == DisplayMode::None) {
            continue;
        }
        std::snprintf(
            line,
            sizeof(line),
            "#%zu type=%u parent=%d rect=(%.0f,%.0f,%.0f,%.0f) text=\"%s\"\n",
            i,
            static_cast<unsigned>(n.widgetType),
            n.parent,
            static_cast<double>(n.borderBox.x),
            static_cast<double>(n.borderBox.y),
            static_cast<double>(n.borderBox.width),
            static_cast<double>(n.borderBox.height),
            n.textContent.c_str());
        out.append(line);
    }
    return out;
}

void Context::minimizeWindow() {
    if (_windowCallbacks.onMinimize) {
        _windowCallbacks.onMinimize();
    } else if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        Win32Platform::minimizeWindow(_nativeWindowHandle);
#elif defined(__APPLE__)
        MacOSPlatform::minimizeWindow(_nativeWindowHandle);
#elif defined(__linux__)
        LinuxPlatform::minimizeWindow(_nativeWindowHandle);
#endif
    }
}

void Context::toggleMaximizeWindow() {
    if (_windowCallbacks.onToggleMaximize) {
        _windowCallbacks.onToggleMaximize();
    } else if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        Win32Platform::toggleMaximizeWindow(_nativeWindowHandle);
#elif defined(__APPLE__)
        MacOSPlatform::toggleMaximizeWindow(_nativeWindowHandle);
#elif defined(__linux__)
        LinuxPlatform::toggleMaximizeWindow(_nativeWindowHandle);
#endif
    }
}

void Context::closeWindow() {
    if (_windowCallbacks.onClose) {
        _windowCallbacks.onClose();
    } else if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        Win32Platform::closeWindow(_nativeWindowHandle);
#elif defined(__APPLE__)
        MacOSPlatform::closeWindow(_nativeWindowHandle);
#elif defined(__linux__)
        LinuxPlatform::closeWindow(_nativeWindowHandle);
#endif
    }
}

void Context::startWindowDrag() {
    if (_windowCallbacks.onStartDrag) {
        _windowCallbacks.onStartDrag();
    } else if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        Win32Platform::startWindowDrag(_nativeWindowHandle);
#elif defined(__APPLE__)
        MacOSPlatform::startWindowDrag(_nativeWindowHandle);
#elif defined(__linux__)
        LinuxPlatform::startWindowDrag(_nativeWindowHandle);
#endif
    }
}

float Context::platformDpiScale() const {
    if (_platformCallbacks.getDpiScale) {
        return std::max(0.5f, _platformCallbacks.getDpiScale());
    }
    if (_nativeWindowHandle != nullptr) {
#if defined(_WIN32)
        return Win32Platform::getDpiScale(_nativeWindowHandle);
#elif defined(__APPLE__)
        return MacOSPlatform::getDpiScale(_nativeWindowHandle);
#elif defined(__linux__)
        return LinuxPlatform::getDpiScale(_nativeWindowHandle);
#endif
    }
    return 1.0f;
}

void Context::setImeCursorRect(const Rect& caretRect) {
    if (_platformCallbacks.setImeCursorRect) {
        _platformCallbacks.setImeCursorRect(caretRect);
    } else if (_nativeWindowHandle != nullptr) {
        const float dpi = std::max(1.0f, platformDpiScale());
        const float ratio = _effectiveScale / dpi;
        const Rect scaledRect(
            caretRect.x * ratio,
            caretRect.y * ratio,
            caretRect.width * ratio,
            caretRect.height * ratio);
        Win32Platform::setImeCursorRect(_nativeWindowHandle, scaledRect);
    }
}

std::string Context::openFileDialog(
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) const {
    if (_platformCallbacks.openFileDialog) {
        return _platformCallbacks.openFileDialog(title, filter, defaultPath);
    }
#if defined(_WIN32)
    return Win32Platform::openFileDialog(_nativeWindowHandle, title, filter, defaultPath);
#elif defined(__APPLE__)
    return MacOSPlatform::openFileDialog(_nativeWindowHandle, title, filter, defaultPath);
#elif defined(__linux__)
    return LinuxPlatform::openFileDialog(_nativeWindowHandle, title, filter, defaultPath);
#else
    return std::string();
#endif
}

std::string Context::saveFileDialog(
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) const {
    if (_platformCallbacks.saveFileDialog) {
        return _platformCallbacks.saveFileDialog(title, filter, defaultPath);
    }
#if defined(_WIN32)
    return Win32Platform::saveFileDialog(_nativeWindowHandle, title, filter, defaultPath);
#elif defined(__APPLE__)
    return MacOSPlatform::saveFileDialog(_nativeWindowHandle, title, filter, defaultPath);
#elif defined(__linux__)
    return LinuxPlatform::saveFileDialog(_nativeWindowHandle, title, filter, defaultPath);
#else
    return std::string();
#endif
}

std::string Context::pickFolderDialog(
    std::string_view title,
    std::string_view defaultPath) const {
    if (_platformCallbacks.pickFolderDialog) {
        return _platformCallbacks.pickFolderDialog(title, defaultPath);
    }
#if defined(_WIN32)
    return Win32Platform::pickFolderDialog(_nativeWindowHandle, title, defaultPath);
#elif defined(__APPLE__)
    return MacOSPlatform::pickFolderDialog(_nativeWindowHandle, title, defaultPath);
#elif defined(__linux__)
    return LinuxPlatform::pickFolderDialog(_nativeWindowHandle, title, defaultPath);
#else
    return std::string();
#endif
}

bool Context::showMessageDialog(
    std::string_view title,
    std::string_view message,
    MessageDialogButtons buttons) const {
    if (_platformCallbacks.showMessageDialog) {
        return _platformCallbacks.showMessageDialog(title, message, buttons);
    }
#if defined(_WIN32)
    return Win32Platform::showMessageDialog(_nativeWindowHandle, title, message, static_cast<int>(buttons));
#elif defined(__APPLE__)
    return MacOSPlatform::showMessageDialog(_nativeWindowHandle, title, message, static_cast<int>(buttons));
#elif defined(__linux__)
    return LinuxPlatform::showMessageDialog(_nativeWindowHandle, title, message, static_cast<int>(buttons));
#else
    return false;
#endif
}

uint64_t Context::syncExternalPopupWindow(uint64_t popupId, const Rect& bounds) {
    if (!_popupWindowCallbacks.createPopupWindow || popupId == 0) {
        return 0;
    }
    if (ExternalPopupWindow* existing = _externalPopups.find(popupId)) {
        existing->lastSeenFrame = _frameIndex;
        if (_popupWindowCallbacks.updatePopupWindow) {
            _popupWindowCallbacks.updatePopupWindow(existing->hostHandle, bounds);
        }
        return existing->hostHandle;
    }
    const uint64_t hostHandle = _popupWindowCallbacks.createPopupWindow(bounds);
    if (hostHandle != 0) {
        _externalPopups[popupId] = ExternalPopupWindow{hostHandle, _frameIndex};
    }
    return hostHandle;
}

void Context::closeExternalPopupWindow(uint64_t popupId) {
    const ExternalPopupWindow* found = _externalPopups.find(popupId);
    if (found == nullptr) {
        return;
    }
    const uint64_t hostHandle = found->hostHandle;
    _externalPopups.eraseIf([popupId](uint64_t key, const ExternalPopupWindow&) {
        return key == popupId;
    });
    if (hostHandle != 0 && _popupWindowCallbacks.destroyPopupWindow) {
        _popupWindowCallbacks.destroyPopupWindow(hostHandle);
    }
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

Vec2 Context::previousMaxScrollFor(uint64_t stableKey) const {
    const CachedNodeBounds* found = _previousBounds.find(stableKey);
    return found != nullptr ? found->maxScroll : Vec2();
}

bool Context::isOccludedByOverlayAbove(uint64_t stableKey) const {
    if (stableKey == 0) {
        return false;
    }
    const CachedNodeBounds* found = _previousBounds.find(stableKey);
    if (found == nullptr) {
        return false;
    }
    return _topmostOccluderAtMouse > found->exitOrder;
}

bool Context::isWidgetUnobstructedAtMouse(uint64_t widgetId) const {
    if (widgetId == 0) {
        return true;
    }
    const CachedNodeBounds* found = _previousBounds.find(widgetId);
    if (found == nullptr) {
        return true;
    }
    const Vec2 mouse = _input.mousePosition();
    const bool insideClip = !found->hasClip || found->clipBox.contains(mouse);
    return insideClip &&
        (_topmostOccluderAtMouse <= found->exitOrder) &&
        found->borderBox.contains(mouse);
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
                .zIndex(10000),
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
        _hadFocusTrapThisFrame = true;
    }
}

void Context::popFocusScope() {
    if (_focusTrapDepth > 0) {
        _focusTrapDepth -= 1;
    }
}

void Context::pushDisabled(bool disabled) {
    _disabledStack.push_back(disabled ? 1u : 0u);
    if (disabled) {
        _disabledDepth += 1;
    }
}

void Context::popDisabled() {
    if (!_disabledStack.empty()) {
        if (_disabledStack.back() != 0u && _disabledDepth > 0) {
            _disabledDepth -= 1;
        }
        _disabledStack.pop_back();
    }
}

bool Context::isDisabled() const {
    return _disabledDepth > 0;
}

void Context::setActiveCursor(CursorKind cursor) {
    _activeCursor = cursor;
    _hasExplicitCursor = true;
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
        const uint64_t closeKey = toastKey ^ 0x434C4F53ULL;
        const WidgetInteraction closeInt = interactWidget(closeKey, false, true);
        if (closeInt.clicked) {
            _toasts.erase(_toasts.begin() + static_cast<ptrdiff_t>(i));
            continue;
        }

        bool cardHovered = closeInt.hovered;
        if (!cardHovered) {
            if (const CachedNodeBounds* prevCard = _previousBounds.find(toastKey)) {
                const Vec2 mouse = _input.mousePosition();
                const bool insideClip = !prevCard->hasClip || prevCard->clipBox.contains(mouse);
                const bool isUnobstructed = _topmostOccluderAtMouse <= prevCard->exitOrder;
                cardHovered = insideClip && isUnobstructed && prevCard->borderBox.contains(mouse);
            }
        }
        if (!cardHovered) {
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
            .align(Start)
            .pointerEvents(true);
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

        const NodeId closeNodeId = _layout.addNode(
            cardNode,
            WidgetType::Button,
            style()
                .width(22)
                .height(22)
                .padding(4)
                .radius(6)
                .shrink(0.0f)
                .cursor(Pointer)
                .color(var("text-muted"))
                .hover(style().background(rgba(255, 255, 255, 0.12f)).color(var("text"))),
            closeKey);
        LayoutNode& closeRef = _layout.node(closeNodeId);
        closeRef.overlay = NodeVisualOverlay::Icon;
        closeRef.iconKind = IconKind::Close;
        closeRef.flags.hovered = closeInt.hovered;
        closeRef.flags.active = closeInt.held;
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
    eval.arena = &_frameArena;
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

float Context::caretOffsetForByte(
    std::string_view utf8Line,
    const TextStyle& style,
    size_t byteIndex) {
    return TextLayout::caretOffsetForByte(_fontAtlas, utf8Line, style, byteIndex);
}

size_t Context::hitTestTextByte(
    std::string_view utf8Line,
    const TextStyle& style,
    float localX) {
    return TextLayout::hitTestByteIndex(_fontAtlas, utf8Line, style, localX);
}

std::vector<std::pair<float, float>> Context::selectionSpansForBytes(
    std::string_view utf8Line,
    const TextStyle& style,
    size_t startByte,
    size_t endByte) {
    return TextLayout::selectionRangesForBytes(_fontAtlas, utf8Line, style, startByte, endByte);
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

void Context::beginRichTextNode(const Style& baseStyle) {
    const uint64_t id = nextWidgetId("richText");
    const NodeId nodeId = _layout.addNode(currentParentNode(), WidgetType::Text, baseStyle, id);
    _richTextStack.push_back(RichTextBuilder{nodeId, baseStyle, {}});
}

void Context::addRichTextSpan(
    std::string_view utf8Text,
    const Style& spanStyle,
    uint64_t spanId) {
    if (_richTextStack.empty() || utf8Text.empty()) {
        return;
    }
    _richTextStack.back().spans.push_back(RichTextBuilder::SpanEntry{
        std::string(visibleLabel(utf8Text)),
        spanStyle,
        spanId
    });
}

bool Context::isInsideRichText() const {
    return !_richTextStack.empty();
}

void Context::endRichTextNode() {
    if (_richTextStack.empty()) {
        return;
    }
    RichTextBuilder builder = std::move(_richTextStack.back());
    _richTextStack.pop_back();

    if (builder.nodeId == kInvalidNode || static_cast<size_t>(builder.nodeId) >= _layout.nodes().size()) {
        return;
    }
    LayoutNode& node = _layout.node(builder.nodeId);
    ComputedStyle parentResolved;
    const ComputedStyle* parentComputed = nullptr;
    if (node.parent != kInvalidNode) {
        parentResolved = resolveStyle(_layout.effectiveStyle(node.parent), nullptr, _viewportSize);
        parentComputed = &parentResolved;
    }
    node.richSpans.reserve(builder.spans.size());
    for (RichTextBuilder::SpanEntry& entry : builder.spans) {
        const Style merged = builder.baseStyle.mergedWith(entry.style);
        const ComputedStyle resolved = resolveStyle(merged, parentComputed, _viewportSize);
        TextStyle ts = resolved.toTextStyle();
        node.richSpans.push_back(RichTextSpan{std::move(entry.text), std::move(ts), entry.spanId});
    }
}

WidgetInteraction Context::interactWidget(uint64_t widgetId, bool focusable, bool enabled) {
    const bool effectiveEnabled = enabled && !isDisabled();
    WidgetInteraction result;
    result.id = widgetId;
    result.enabled = effectiveEnabled;

    if (effectiveEnabled && focusable) {
        _focusOrder.push_back(widgetId);
        if (_focusTrapDepth > 0) {
            _focusTrapOrder.push_back(widgetId);
        }
    } else if (!effectiveEnabled && _focusedId == widgetId) {
        _focusedId = 0;
        _focusVisible = false;
    }

    const CachedNodeBounds* cachedBounds = _previousBounds.find(widgetId);
    if (cachedBounds != nullptr) {
        result.hasBounds = true;
        result.previousBounds = cachedBounds->borderBox;
    }

    if (effectiveEnabled && cachedBounds != nullptr) {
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

    if (effectiveEnabled && focusable && consumeAccessibleAction(widgetId, AccessibleAction::Focus)) {
        _focusedId = widgetId;
        _focusVisible = true;
    }
    if (effectiveEnabled && (consumeAccessibleAction(widgetId, AccessibleAction::Invoke) ||
        consumeAccessibleAction(widgetId, AccessibleAction::Toggle) ||
        consumeAccessibleAction(widgetId, AccessibleAction::Select))) {
        result.clicked = true;
        if (focusable) {
            _focusedId = widgetId;
            _focusVisible = true;
        }
    }

    result.focused = effectiveEnabled && focusable && (_focusedId == widgetId) &&
        (!_previousHadFocusTrap || _focusTrapDepth > 0);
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

Vec2 Context::framebufferSize() const {
    return _framebufferSize;
}

CursorKind Context::activeCursor() const {
    return _activeCursor;
}

bool Context::needsRedraw() const {
    return _motion.hasActiveAnimations() ||
        !_toasts.empty() ||
        _hasActiveSmoothScroll ||
        _dragDrop.active ||
        !_pendingAccessibleActions.empty();
}

InputView Context::input() const {
    return InputView(_input);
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
            node.computed.display == DisplayMode::None ||
            node.computed.rare->visibilityMode == VisibilityMode::Hidden) {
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
        if (!cursorResolved && !_hasExplicitCursor &&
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
    _hasActiveSmoothScroll = false;

    if (_layout.hasScrollNodes() || !_scrollStates.empty()) {
        bool scrollOccludedAbove = false;
        NodeId scrollOccludedAncestor = kInvalidNode;
        for (int idx = static_cast<int>(_scratchPaintOrder.size()) - 1; idx >= 0; idx--) {
            const NodeId nodeId = _scratchPaintOrder[static_cast<size_t>(idx)];
            LayoutNode& node = nodes[static_cast<size_t>(nodeId)];
            const bool insideNodeClip = !node.hasClip || node.clipBox.contains(mousePos);
            const bool mouseInNode = !node.flags.disabled &&
                node.computed.visible &&
                node.computed.pointerEvents &&
                node.computed.display != DisplayMode::None &&
                insideNodeClip &&
                node.borderBox.contains(mousePos);
            const bool nodeIsOccluded = mouseInNode &&
                scrollOccludedAbove &&
                !isDescendantOrSelf(scrollOccludedAncestor, nodeId);

            if (node.computed.rare->overflow == OverflowMode::Scroll && node.stableKey != 0) {
                ScrollRuntimeState& state = _scrollStates[node.stableKey];
                state.lastSeenFrame = _frameIndex;
                state.target.x = std::clamp(state.target.x, 0.0f, node.maxScroll.x);
                state.target.y = std::clamp(state.target.y, 0.0f, node.maxScroll.y);

                bool draggedScrollbar = false;
                const ScrollBarMetrics barMetrics = computeScrollBarMetrics(node, state.current, true);
                if ((barMetrics.hasY || barMetrics.hasX) &&
                    !node.flags.disabled &&
                    node.computed.pointerEvents) {
                    if (!nodeIsOccluded) {
                        if (barMetrics.hasY && _input.wasMousePressed() && barMetrics.yTrack.contains(mousePos)) {
                            _draggingScrollbarId = node.stableKey;
                            _draggingScrollbarHorizontal = false;
                            _scrollbarDragOffset = barMetrics.yThumb.contains(mousePos)
                                ? (mousePos.y - barMetrics.yThumb.y)
                                : (barMetrics.yThumb.height * 0.5f);
                        }
                        if (barMetrics.hasX && _input.wasMousePressed() && barMetrics.xTrack.contains(mousePos)) {
                            _draggingScrollbarId = node.stableKey;
                            _draggingScrollbarHorizontal = true;
                            _scrollbarDragOffset = barMetrics.xThumb.contains(mousePos)
                                ? (mousePos.x - barMetrics.xThumb.x)
                                : (barMetrics.xThumb.width * 0.5f);
                        }

                        if (!_hasExplicitCursor &&
                            ((barMetrics.hasY && barMetrics.yTrack.contains(mousePos)) ||
                                (barMetrics.hasX && barMetrics.xTrack.contains(mousePos)) ||
                                _draggingScrollbarId == node.stableKey)) {
                            _activeCursor = CursorKind::Pointer;
                        }
                    }

                    if (_draggingScrollbarId == node.stableKey) {
                        if (_input.isMouseDown()) {
                            if (_draggingScrollbarHorizontal && barMetrics.hasX) {
                                const float targetThumbX = std::clamp(
                                    mousePos.x - _scrollbarDragOffset,
                                    barMetrics.xTrack.x,
                                    barMetrics.xTrack.x + barMetrics.xAvailTrack);
                                const float ratioX = (targetThumbX - barMetrics.xTrack.x) / barMetrics.xAvailTrack;
                                state.target.x = ratioX * node.maxScroll.x;
                                state.current.x = state.target.x;
                                draggedScrollbar = true;
                            } else if (!_draggingScrollbarHorizontal && barMetrics.hasY) {
                                const float targetThumbY = std::clamp(
                                    mousePos.y - _scrollbarDragOffset,
                                    barMetrics.yTrack.y,
                                    barMetrics.yTrack.y + barMetrics.yAvailTrack);
                                const float ratioY = (targetThumbY - barMetrics.yTrack.y) / barMetrics.yAvailTrack;
                                state.target.y = ratioY * node.maxScroll.y;
                                state.current.y = state.target.y;
                                draggedScrollbar = true;
                            }
                        } else {
                            _draggingScrollbarId = 0;
                            _draggingScrollbarHorizontal = false;
                        }
                    }
                }

                if (!scrollHandled &&
                    !nodeIsOccluded &&
                    !node.flags.disabled &&
                    node.computed.pointerEvents &&
                    (scrollDelta.x != 0.0f || scrollDelta.y != 0.0f) &&
                    insideNodeClip &&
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
                        const float scrollPad = node.computed.rare->scrollPadding;
                        if (node.computed.rare->scrollSnap == ScrollSnapType::Y ||
                            node.computed.rare->scrollSnap == ScrollSnapType::Both) {
                            float bestTargetY = state.target.y;
                            float bestDist = 1e9f;
                            const float baseTop = node.contentBox.y - node.scrollOffset.y;
                            for (NodeId childId : node.children) {
                                const LayoutNode& ch = nodes[static_cast<size_t>(childId)];
                                const float snapY = std::clamp(
                                    ch.borderBox.y - ch.computed.rare->scrollMargin - baseTop - scrollPad,
                                    0.0f,
                                    node.maxScroll.y);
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
                                const float snapX = std::clamp(
                                    ch.borderBox.x - ch.computed.rare->scrollMargin - baseLeft - scrollPad,
                                    0.0f,
                                    node.maxScroll.x);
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
                    if (state.current != state.target) {
                        _hasActiveSmoothScroll = true;
                    }
                } else {
                    state.current = state.target;
                }

                if (state.current != node.scrollOffset) {
                    node.scrollOffset = state.current;
                    needsRecompute = true;
                }
            }

            if (mouseInNode && !scrollOccludedAbove && isHitOccluderNode(node)) {
                scrollOccludedAbove = true;
                scrollOccludedAncestor = nodeId;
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
    if (_motion.applyActiveSizeOverrides(_layout.nodesMutable())) {
        _layout.compute(_viewportSize, _rootFontSize, _styleStore, _fontAtlas, &_textLayoutCache, _frameIndex);
        _motion.reapplyVisualValues(_layout.nodesMutable());
    }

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

    if (_uiDevMode) {
        UiDebugJson::captureNodeCache(*this, _devToolsState.lastNodes);
        _devToolsState.lastAnomalies = UiDebugJson::detectAnomalies(*this);
        if (_liveDebugBridge != nullptr) {
            _liveDebugBridge->tick(*this, _devToolsState);
        }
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
            _windowFrameRegions.push_back(WindowFrameRegion{
                worldBorderBox,
                worldClipBox,
                current.hasClip,
                current.windowHitZone
            });
        } else if (rare->windowDragRegion) {
            _windowFrameRegions.push_back(WindowFrameRegion{
                worldBorderBox,
                worldClipBox,
                current.hasClip,
                WindowHitZone::TitleBarDrag
            });
        } else {
            _windowFrameRegions.push_back(WindowFrameRegion{
                worldBorderBox,
                worldClipBox,
                current.hasClip,
                WindowHitZone::Client
            });
        }
    } else if (rare->windowDragRegion) {
        _windowFrameRegions.push_back(WindowFrameRegion{
            worldBorderBox,
            worldClipBox,
            current.hasClip,
            WindowHitZone::TitleBarDrag
        });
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
    const bool selfVisible = rare->visibilityMode != VisibilityMode::Hidden;
    if (!isSelfClippedOut && selfVisible) {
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
                (current.computed.hasAnyBorder() && current.computed.borderColor.a > 0.0f) ||
                (rare->outlineWidth > 0.0f && rare->outlineColor.a > 0.0f) ||
                rare->outerShadow.isVisible() ||
                rare->secondaryShadow.isVisible() ||
                rare->insetShadow.isVisible());
        if (hasBoxVisual) {
            ShapeStyle boxShape = current.computed.toShapeStyle();
            boxShape.opacity = localOpacity;
            _drawList.addStyledBox(current.borderBox, boxShape);
        }

        if (!current.borderBox.isEmpty() &&
            localOpacity > 0.0f &&
            rare->insetRingWidth > 0.0f &&
            rare->insetRingColor.a > 0.0f) {
            const float padL = current.computed.effectiveBorderLeft();
            const float padT = current.computed.effectiveBorderTop();
            const float padR = current.computed.effectiveBorderRight();
            const float padB = current.computed.effectiveBorderBottom();
            const Rect ringBox(
                current.borderBox.x + padL,
                current.borderBox.y + padT,
                std::max(0.0f, current.borderBox.width - padL - padR),
                std::max(0.0f, current.borderBox.height - padT - padB));
            if (!ringBox.isEmpty()) {
                ShapeStyle ringShape;
                ringShape.borderWidth = rare->insetRingWidth;
                ringShape.borderColor = rare->insetRingColor.withOpacity(localOpacity);
                ringShape.radii = CornerRadii(
                    std::max(0.0f, current.computed.radii.topLeft - std::max(padL, padT)),
                    std::max(0.0f, current.computed.radii.topRight - std::max(padR, padT)),
                    std::max(0.0f, current.computed.radii.bottomRight - std::max(padR, padB)),
                    std::max(0.0f, current.computed.radii.bottomLeft - std::max(padL, padB)));
                ringShape.squircle = rare->squircle;
                _drawList.addStyledBox(ringBox, ringShape);
            }
        }

        auto emitFittedTexture = [&](
            TextureId texId,
            const Rect& dstBox,
            const Vec2& intrinsicSize,
            ObjectFit fitMode,
            const Color& tint,
            const CornerRadii& radii) {
            Vec2 uvMin(0.0f, 0.0f);
            Vec2 uvMax(1.0f, 1.0f);
            Rect imgRect = dstBox;
            if (fitMode != ObjectFit::Fill &&
                intrinsicSize.x > 0.0f &&
                intrinsicSize.y > 0.0f &&
                !dstBox.isEmpty()) {
                const float srcRatio = intrinsicSize.x / intrinsicSize.y;
                const float dstRatio = dstBox.width / dstBox.height;
                if (fitMode == ObjectFit::Contain) {
                    if (srcRatio > dstRatio) {
                        const float h = dstBox.width / srcRatio;
                        imgRect.y += (dstBox.height - h) * 0.5f;
                        imgRect.height = h;
                    } else {
                        const float w = dstBox.height * srcRatio;
                        imgRect.x += (dstBox.width - w) * 0.5f;
                        imgRect.width = w;
                    }
                } else if (fitMode == ObjectFit::Cover) {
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
            _drawList.addTexturedRect(imgRect, uvMin, uvMax, tint, texId, radii);
        };

        TextureId bgTexId = rare->backgroundImageTexture;
        Vec2 bgTexSize = current.intrinsicContentSize;
        if (bgTexId == kNoTexture && !rare->backgroundImagePath.empty()) {
            const CachedImageTexture cached = loadImageTexture(rare->backgroundImagePath);
            bgTexId = cached.textureId;
            if (cached.size.x > 0.0f && cached.size.y > 0.0f) {
                bgTexSize = cached.size;
            }
        }
        if (bgTexId != kNoTexture && !current.borderBox.isEmpty() && localOpacity > 0.0f) {
            emitFittedTexture(
                bgTexId,
                current.borderBox,
                bgTexSize,
                rare->backgroundImageFit,
                rare->backgroundImageTint.withOpacity(localOpacity),
                current.computed.radii);
        }

        if (rare->nineSliceTexture != kNoTexture && !current.borderBox.isEmpty() && localOpacity > 0.0f) {
            const Vec2 texSize = rare->nineSliceTextureSize.x > 0.0f && rare->nineSliceTextureSize.y > 0.0f
                ? rare->nineSliceTextureSize
                : current.intrinsicContentSize;
            _drawList.addNineSlice(
                current.borderBox,
                rare->nineSliceTexture,
                rare->nineSliceInsets.top,
                rare->nineSliceInsets.right,
                rare->nineSliceInsets.bottom,
                rare->nineSliceInsets.left,
                texSize,
                rare->nineSliceTint.withOpacity(localOpacity));
        }

        if (current.imageTexture != kNoTexture) {
            emitFittedTexture(
                current.imageTexture,
                current.contentBox,
                current.intrinsicContentSize,
                rare->objectFit,
                Color(1.0f, 1.0f, 1.0f, localOpacity),
                current.computed.radii);
        }

        const OverflowMode effOvX = rare->overflowX.value_or(rare->overflow);
        const OverflowMode effOvY = rare->overflowY.value_or(rare->overflow);
        const bool clipContentText = (effOvX != OverflowMode::Visible || effOvY != OverflowMode::Visible) &&
            (!current.richSpans.empty() || !current.textContent.empty() || current.hasTextSelection ||
                current.overlay == NodeVisualOverlay::Caret);
        if (clipContentText) {
            Rect contentClip = worldTransform.transformBoundingBox(current.contentBox);
            if (current.hasClip) {
                contentClip = worldClipBox.intersect(contentClip);
            }
            _drawList.pushClipRect(contentClip, false);
        }

        if (current.hasTextSelection && !current.textContent.empty()) {
            const float selH = std::max(kMinCaretHeight, current.computed.fontSize * kCaretHeightScale);
            const float selY = current.contentBox.y +
                std::max(0.0f, (current.contentBox.height - selH) * 0.5f);
            const Color selCol = rare->selectionColor.value_or(
                Color(0.29f, 0.55f, 1.0f, 0.35f));
            if (current.hasByteSelection && current.selectionEndByte > current.selectionStartByte) {
                const TextStyle selStyle = current.computed.toTextStyle();
                const TextLayoutResult& selLayout = resolveTextLayout(
                    current.textContent,
                    selStyle,
                    current.contentBox.width);
                const std::vector<Rect> rects = TextLayout::selectionRectsInLayout(
                    selLayout,
                    selStyle,
                    current.selectionStartByte,
                    current.selectionEndByte);
                const float originX = current.contentBox.x - current.scrollOffset.x;
                const float selOffsetY = computeTextOffsetY(current, selLayout.measuredSize.y);
                const float originY = current.contentBox.y + selOffsetY - current.scrollOffset.y;
                for (const Rect& r : rects) {
                    const Rect worldRect(originX + r.x, originY + r.y, r.width, r.height);
                    const Rect clipped = current.contentBox.intersect(worldRect);
                    if (!clipped.isEmpty()) {
                        _drawList.addFilledRect(
                            clipped,
                            selCol.withOpacity(localOpacity),
                            CornerRadii(2.0f));
                    }
                }
            } else if (!current.textSelectionSpans.empty()) {
                for (const auto& [spanStart, spanEnd] : current.textSelectionSpans) {
                    const float selLeft = std::max(
                        current.contentBox.x,
                        current.contentBox.x + std::min(spanStart, spanEnd) - current.scrollOffset.x);
                    const float selRight = std::min(
                        current.contentBox.right(),
                        current.contentBox.x + std::max(spanStart, spanEnd) - current.scrollOffset.x);
                    if (selRight > selLeft) {
                        _drawList.addFilledRect(
                            Rect(selLeft, selY, selRight - selLeft, selH),
                            selCol.withOpacity(localOpacity),
                            CornerRadii(2.0f));
                    }
                }
            } else {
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
                    _drawList.addFilledRect(
                        Rect(selLeft, selY, selRight - selLeft, selH),
                        selCol.withOpacity(localOpacity),
                        CornerRadii(2.0f));
                }
            }
        }

        if (!current.richSpans.empty()) {
            const RichTextLayoutResult rich = TextLayout::buildRich(
                _fontAtlas,
                current.richSpans,
                current.contentBox.width);
            const float richOffsetY = computeTextOffsetY(current, rich.measuredSize.y);
            const Vec2 origin(
                current.contentBox.x - current.scrollOffset.x,
                current.contentBox.y + richOffsetY - current.scrollOffset.y);
            for (const RichTextRun& run : rich.runs) {
                TextStyle runStyle = run.style;
                runStyle.color = runStyle.color.withOpacity(localOpacity);
                runStyle.textShadow.color = runStyle.textShadow.color.withOpacity(localOpacity);
                _drawList.addTextLayout(run.layout, origin, runStyle);
                if (run.spanId != 0 && !run.bounds.isEmpty()) {
                    const Rect localRunRect(
                        origin.x + run.bounds.x,
                        origin.y + run.bounds.y,
                        run.bounds.width,
                        run.bounds.height);
                    _previousBounds[run.spanId] = CachedNodeBounds{
                        worldTransform.transformBoundingBox(localRunRect),
                        worldClipBox,
                        Vec2(),
                        current.hasClip,
                        enterOrder,
                        enterOrder
                    };
                }
            }
        } else if (!current.textContent.empty()) {
            TextStyle textStyle = current.computed.toTextStyle();
            textStyle.color = current.computed.textColor.withOpacity(localOpacity);
            textStyle.textShadow.color = rare->textShadow.color.withOpacity(localOpacity);
            const TextLayoutResult& textLayout = resolveTextLayout(
                current.textContent,
                textStyle,
                current.contentBox.width);
            const float textOffsetY = computeTextOffsetY(current, textLayout.measuredSize.y);
            _drawList.addTextLayout(
                textLayout,
                Vec2(
                    current.contentBox.x - current.scrollOffset.x,
                    current.contentBox.y + textOffsetY - current.scrollOffset.y),
                textStyle);
        }

        if (current.overlay == NodeVisualOverlay::Caret) {
            const float caretX = std::clamp(
                current.contentBox.x + current.caretOffsetX - current.scrollOffset.x,
                current.contentBox.x,
                std::max(current.contentBox.x, current.contentBox.right() - kCaretRightMargin));
            const float caretH = std::max(kMinCaretHeight, current.computed.fontSize * kCaretHeightScale);
            const float caretY = current.hasExplicitCaretY
                ? (current.contentBox.y + current.caretOffsetY - current.scrollOffset.y)
                : (current.contentBox.y + std::max(0.0f, (current.contentBox.height - caretH) * 0.5f));
            const Color caretTint = rare->caretColor.value_or(current.computed.textColor);
            if (current.hasImeComposition && current.imeEndX > current.imeStartX) {
                const float imeLeft = std::max(
                    current.contentBox.x,
                    current.contentBox.x + current.imeStartX - current.scrollOffset.x);
                const float imeRight = std::min(
                    current.contentBox.right(),
                    current.contentBox.x + current.imeEndX - current.scrollOffset.x);
                if (imeRight > imeLeft) {
                    _drawList.addFilledRect(
                        Rect(imeLeft, caretY + caretH - 1.5f, imeRight - imeLeft, 1.5f),
                        caretTint.withOpacity(0.85f * localOpacity));
                }
            }
            _drawList.addFilledRect(
                Rect(caretX, caretY, kCaretWidth, caretH),
                caretTint.withOpacity(localOpacity));
        }

        if (clipContentText) {
            _drawList.popClipRect();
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
            } else if (current.svgDocKey != 0) {
                if (const SvgDocumentData* svgDoc = findSvgDocument(current.svgDocKey)) {
                    const Color svgTint = current.computed.rare->backgroundImageTint.a > 0.0f
                        ? current.computed.rare->backgroundImageTint
                        : Color(1.0f, 1.0f, 1.0f, 1.0f);
                    SvgDocument::draw(_drawList, *svgDoc, current.contentBox, svgTint, localOpacity);
                }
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

    if (!isSelfClippedOut && localOpacity > 0.0f) {
        const ScrollBarMetrics barMetrics = computeScrollBarMetrics(current, current.scrollOffset, false);
        if (barMetrics.hasY || barMetrics.hasX) {
            if (current.hasClip) {
                _drawList.pushClipRect(worldClipBox, false);
            }
            const float barW = barMetrics.barWidth;
            const Color trackBg = rare->scrollbarColor.withOpacity(0.22f * localOpacity);
            const Color accentCol = rare->accentColor.value_or(
                _styleStore.resolveColorVar("accent", Color(0.95f, 0.45f, 0.10f, 1.0f)));
            const Vec2 mousePos = _input.mousePosition();
            if (barMetrics.hasY) {
                const bool draggingY = _draggingScrollbarId == current.stableKey && !_draggingScrollbarHorizontal;
                const bool hoveredY = !current.flags.disabled &&
                    current.computed.pointerEvents &&
                    worldTransform.transformBoundingBox(barMetrics.yTrack).contains(mousePos);
                const Color thumbCol = draggingY
                    ? accentCol.withOpacity(0.95f * localOpacity)
                    : (hoveredY
                        ? rare->scrollbarColor.withOpacity(0.88f * localOpacity)
                        : rare->scrollbarColor.withOpacity(0.62f * localOpacity));
                _drawList.addFilledRect(barMetrics.yTrack, trackBg, CornerRadii(barW * 0.5f));
                _drawList.addFilledRect(barMetrics.yThumb, thumbCol, CornerRadii(barW * 0.5f));
            }
            if (barMetrics.hasX) {
                const bool draggingX = _draggingScrollbarId == current.stableKey && _draggingScrollbarHorizontal;
                const bool hoveredX = !current.flags.disabled &&
                    current.computed.pointerEvents &&
                    worldTransform.transformBoundingBox(barMetrics.xTrack).contains(mousePos);
                const Color thumbColX = draggingX
                    ? accentCol.withOpacity(0.95f * localOpacity)
                    : (hoveredX
                        ? rare->scrollbarColor.withOpacity(0.88f * localOpacity)
                        : rare->scrollbarColor.withOpacity(0.62f * localOpacity));
                _drawList.addFilledRect(barMetrics.xTrack, trackBg, CornerRadii(barW * 0.5f));
                _drawList.addFilledRect(barMetrics.xThumb, thumbColX, CornerRadii(barW * 0.5f));
            }
            if (current.hasClip) {
                _drawList.popClipRect();
            }
        }
    }

    if (current.stableKey != 0 && selfVisible) {
        _previousBounds[current.stableKey] = CachedNodeBounds{
            worldBorderBox,
            worldClipBox,
            current.maxScroll,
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
    _externalPopups.eraseIf([this](uint64_t, const ExternalPopupWindow& popup) {
        if (popup.lastSeenFrame != _frameIndex) {
            if (popup.hostHandle != 0 && _popupWindowCallbacks.destroyPopupWindow) {
                _popupWindowCallbacks.destroyPopupWindow(popup.hostHandle);
            }
            return true;
        }
        return false;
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

bool setTheme(std::string_view themeName) {
    return gCurrentContext != nullptr && gCurrentContext->setTheme(themeName);
}

Theme theme() {
    return gCurrentContext != nullptr ? gCurrentContext->theme() : Theme::Dark;
}

void registerTheme(std::string_view name, const ThemePreset& preset) {
    if (gCurrentContext != nullptr) {
        gCurrentContext->registerTheme(name, preset);
    }
}

bool unregisterTheme(std::string_view name) {
    return gCurrentContext != nullptr && gCurrentContext->unregisterTheme(name);
}

bool hasTheme(std::string_view name) {
    return gCurrentContext != nullptr && gCurrentContext->hasTheme(name);
}

std::string_view activeCustomTheme() {
    return gCurrentContext != nullptr ? gCurrentContext->activeCustomTheme() : std::string_view();
}

std::vector<std::string> customThemeNames() {
    return gCurrentContext != nullptr ? gCurrentContext->customThemeNames() : std::vector<std::string>();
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
#if defined(_WIN32)
    return Win32Platform::detectSystemTheme();
#elif defined(__APPLE__)
    return MacOSPlatform::detectSystemTheme();
#elif defined(__linux__)
    return LinuxPlatform::detectSystemTheme();
#else
    return Theme::Dark;
#endif
}

bool detectSystemReducedMotion() {
#if defined(_WIN32)
    return Win32Platform::detectReducedMotion();
#elif defined(__APPLE__)
    return MacOSPlatform::detectReducedMotion();
#elif defined(__linux__)
    return LinuxPlatform::detectReducedMotion();
#else
    return false;
#endif
}
}
