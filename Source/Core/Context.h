#pragma once

#include "Core/Accessibility.h"
#include "DevTools/LiveDebugBridge.h"
#include "DevTools/UiDebugJson.h"
#include "Drawing/DrawList.h"
#include "Drawing/ImageLoader.h"
#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Icons/SvgDocument.h"
#include "Input/InputState.h"
#include "Input/InputView.h"
#include "Layout/LayoutEngine.h"
#include "Memory/EpochCache.h"
#include "Memory/FlatMap.h"
#include "Memory/FrameArena.h"
#include "Motion/MotionEngine.h"
#include "Style/ComputedStyle.h"
#include "Style/Style.h"
#include "Style/StyleStore.h"
#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"
#include "Text/TextStyle.h"
#include "Win32/Win32Platform.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
inline constexpr float kDefaultFrameDeltaSeconds = 1.0f / 60.0f;
inline constexpr float kDefaultRootFontSize = 16.0f;

enum class ScaleMode : uint8_t {
    FixedLogical = 0,
    DpiAware = 1,
    ReferenceHeight = 2,
    ReferenceFit = 3
};

struct ToastItem {
    uint64_t uid = 0;
    std::string title;
    std::string message;
    ToastVariant variant = ToastVariant::Info;
    float remainingSeconds = 4.0f;
    float totalSeconds = 4.0f;
};

struct PopupRuntimeState {
    bool open = false;
    Vec2 anchorPos;
    float hoverSeconds = 0.0f;
    float scrollBounceY = 0.0f;
    int highlightedIndex = -1;
    uint64_t activeChildId = 0;
    std::string filterText;
    uint64_t lastSeenFrame = 0;
};

struct DragDropState {
    bool active = false;
    bool pendingPress = false;
    uint64_t sourceId = 0;
    Vec2 pressPos;
    std::string type;
    std::string data;
    std::string label;
};

struct ClipboardCallbacks {
    std::function<std::string()> getText;
    std::function<void(std::string_view)> setText;
};

struct TextureCallbacks {
    std::function<TextureId(int width, int height, const uint8_t* rgba8Pixels)> createTextureRgba8;
    std::function<void(TextureId textureId)> destroyTexture;
};

struct WindowAppearance {
    bool titleBarVisible = true;
    WindowBackdrop backdrop = WindowBackdrop::None;
    bool darkTitleBar = true;
    bool roundedCorners = true;
};

struct WindowCallbacks {
    std::function<void()> onMinimize;
    std::function<void()> onToggleMaximize;
    std::function<void()> onClose;
    std::function<void()> onStartDrag;
    std::function<void(bool visible)> onSetTitleBarVisible;
    std::function<void(const WindowAppearance& appearance)> onApplyAppearance;
};

enum class MessageDialogButtons : uint8_t {
    Ok = 0,
    OkCancel = 1,
    YesNo = 2
};

struct PlatformCallbacks {
    std::function<Theme()> detectSystemTheme;
    std::function<bool()> detectReducedMotion;
    std::function<float()> getDpiScale;
    std::function<void(const Rect& caretRect)> setImeCursorRect;
    std::function<std::string(std::string_view title, std::string_view filter, std::string_view defaultPath)>
        openFileDialog;
    std::function<std::string(std::string_view title, std::string_view filter, std::string_view defaultPath)>
        saveFileDialog;
    std::function<std::string(std::string_view title, std::string_view defaultPath)> pickFolderDialog;
    std::function<bool(std::string_view title, std::string_view message, MessageDialogButtons buttons)>
        showMessageDialog;
};

struct PopupWindowCallbacks {
    std::function<uint64_t(const Rect& bounds)> createPopupWindow;
    std::function<void(uint64_t popupHandle, const Rect& bounds)> updatePopupWindow;
    std::function<void(uint64_t popupHandle)> destroyPopupWindow;
};

struct FrameMetrics {
    float frameMs = 0.0f;
    float layoutMs = 0.0f;
    uint32_t nodeCount = 0;
    uint32_t drawCommandCount = 0;
    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;
    uint32_t layerCount = 0;
    int atlasWidth = 0;
    int atlasHeight = 0;
};

struct WidgetInteraction {
    uint64_t id = 0;
    Rect previousBounds;
    bool hasBounds = false;
    bool hovered = false;
    bool held = false;
    bool pressed = false;
    bool clicked = false;
    bool focused = false;
    bool focusVisible = false;
    bool enabled = true;
};

struct TextEditState {
    size_t caretByte = 0;
    size_t selectionAnchorByte = 0;
    float scrollX = 0.0f;
    float scrollY = 0.0f;
    bool selectAll = false;
    bool revealPassword = false;
    bool wasFocused = false;
    uint64_t lastSeenFrame = 0;
    std::vector<std::string> undoStack;
    std::vector<std::string> redoStack;
};

class Context {
public:
    Context();
    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    void makeCurrent();

    void beginFrame(
        float width,
        float height,
        float mouseX,
        float mouseY,
        bool mouseDown,
        float deltaSeconds = kDefaultFrameDeltaSeconds);
    void endFrame();

    void setMouseButton(MouseButton button, bool isDown);
    void addScroll(float scrollX, float scrollY);
    void setKey(Key key, bool isDown);
    void setModifiers(bool shiftDown, bool ctrlDown, bool altDown);
    void addTextInput(std::string_view utf8Text);
    void setCompositionText(std::string_view utf8Preedit, int cursorOffset = -1);
    void setTouchPoint(uint64_t touchId, float x, float y, TouchPhase phase);
    void addPinchDelta(float deltaScale, float centerX, float centerY);
    void addDroppedFile(std::string_view filePath);
    void addDroppedFiles(std::span<const std::string> filePaths);
    std::span<const TouchPoint> activeTouches() const;
    const PinchGestureState& pinchGesture() const;
    std::span<const std::string> droppedFiles() const;
    bool hasDroppedFiles() const;

    bool loadFontFromFile(
        std::string_view familyName,
        std::string_view filePath,
        int weight = 400,
        bool italic = false);
    bool loadFontFromMemory(
        std::string_view familyName,
        std::span<const uint8_t> ttfBytes,
        int weight = 400,
        bool italic = false);
    bool setDefaultFont(std::string_view familyName);
    bool addFallbackFont(std::string_view familyName);
    bool loadSystemDefaultFont();

    void setViewportScale(float scale);
    float viewportScale() const;
    void setScaleMode(ScaleMode mode);
    ScaleMode scaleMode() const;
    void setReferenceResolution(float width, float height);
    Vec2 referenceResolution() const;
    float effectiveScale() const;

    void setTheme(Theme themeValue);
    bool setTheme(std::string_view themeName);
    Theme theme() const;
    void registerTheme(std::string_view name, const ThemePreset& preset);
    bool unregisterTheme(std::string_view name);
    bool hasTheme(std::string_view name) const;
    std::string_view activeCustomTheme() const;
    std::vector<std::string> customThemeNames() const;
    void setVar(std::string_view name, const Color& color);
    void setVar(std::string_view name, std::string_view hexColor);
    void setVar(std::string_view name, const char* hexColor);
    void setVar(std::string_view name, const Length& lengthValue);
    void setVar(std::string_view name, float pixels);
    void setVar(std::string_view name, int pixels);
    void setRootFontSize(float rootFontSize);
    float rootFontSize() const;
    void setReducedMotion(bool enabled);
    bool prefersReducedMotion() const;
    void setUiDevMode(bool enabled);
    bool uiDevMode() const;
    void syncWithSystemSettings();
    DevToolsState& devToolsState();
    const DevToolsState& devToolsState() const;
    bool enableLiveDebugger(uint16_t port = 9229, std::string_view jsonOutputDir = ".holo_debug");
    void disableLiveDebugger();
    LiveDebugBridge* liveDebugBridge();
    std::string exportDebugSnapshotJson(const UiDebugOptions& options = UiDebugOptions()) const;
    std::string exportDebugDiffJson(UiDebugSession& session) const;
    std::vector<UiLayoutAnomaly> detectDebugAnomalies() const;

    void setClipboardCallbacks(ClipboardCallbacks callbacks);
    std::string readClipboard() const;
    void writeClipboard(std::string_view utf8Text);

    void setTextureCallbacks(TextureCallbacks callbacks);
    CachedImageTexture loadImageTexture(std::string_view filePath);
    CachedImageTexture loadImageTextureFromMemory(
        std::string_view cacheKey,
        std::span<const uint8_t> encodedBytes);
    void clearImageTextureCache();
    uint64_t loadSvgDocument(std::string_view filePath);
    uint64_t loadSvgDocumentFromMemory(std::string_view svgXml);
    const SvgDocumentData* findSvgDocument(uint64_t docKey) const;

    void pushId(uint64_t id);
    void pushId(std::string_view id);
    void popId();

    bool shortcut(
        Key key,
        bool ctrl = false,
        bool shift = false,
        bool alt = false,
        bool allowWhileTyping = false) const;

    void registerWindowFrameRect(WindowHitZone zone, const Rect& bounds);
    WindowHitZone hitTestWindowFrame(float x, float y) const;
    bool wantsWindowDrag(float x, float y) const;

    void bindNativeWindow(void* nativeWindowHandle, bool attachPlatformHook = true);
    void* nativeWindowHandle() const;
    void setTitleBarVisible(bool visible);
    bool isTitleBarVisible() const;
    void setWindowAppearance(
        WindowBackdrop backdrop = WindowBackdrop::Mica,
        bool darkTitleBar = true,
        bool roundedCorners = true);
    void setWindowAppearance(const WindowAppearance& appearance);
    const WindowAppearance& windowAppearance() const;
    void setWindowCallbacks(WindowCallbacks callbacks);
    void setPlatformCallbacks(PlatformCallbacks callbacks);
    void setPopupWindowCallbacks(PopupWindowCallbacks callbacks);
    void setAccessibilityCallbacks(AccessibilityCallbacks callbacks);
    void setAccessibilityEnabled(bool enabled);
    bool accessibilityEnabled() const;
    void queueAccessibleAction(
        uint64_t nodeId,
        AccessibleAction action,
        std::string_view textValue = std::string_view(),
        double numericValue = 0.0);
    bool consumeAccessibleAction(
        uint64_t nodeId,
        AccessibleAction action,
        std::string* outText = nullptr,
        double* outNumeric = nullptr);
    void rebuildAccessibleTree();
    std::span<const AccessibleNode> accessibleNodes() const;
    std::string dumpLayoutSummary() const;
    void minimizeWindow();
    void toggleMaximizeWindow();
    void closeWindow();
    void startWindowDrag();
    float platformDpiScale() const;
    void setImeCursorRect(const Rect& caretRect);
    std::string openFileDialog(
        std::string_view title = "Open File",
        std::string_view filter = std::string_view(),
        std::string_view defaultPath = std::string_view()) const;
    std::string saveFileDialog(
        std::string_view title = "Save File",
        std::string_view filter = std::string_view(),
        std::string_view defaultPath = std::string_view()) const;
    std::string pickFolderDialog(
        std::string_view title = "Select Folder",
        std::string_view defaultPath = std::string_view()) const;
    bool showMessageDialog(
        std::string_view title,
        std::string_view message,
        MessageDialogButtons buttons = MessageDialogButtons::Ok) const;
    uint64_t syncExternalPopupWindow(uint64_t popupId, const Rect& bounds);
    void closeExternalPopupWindow(uint64_t popupId);

    const FrameMetrics& metrics() const;
    void markTextInputFocused();
    std::string_view visibleLabel(std::string_view rawLabel) const;

    void pushOverlay();
    void popOverlay();
    void pushFocusScope(bool trapFocus = true);
    void popFocusScope();
    void pushDisabled(bool disabled = true);
    void popDisabled();
    bool isDisabled() const;
    void setActiveCursor(CursorKind cursor);

    PopupRuntimeState& popupState(uint64_t id);
    DragDropState& dragDropState();
    void pushToast(
        std::string_view title,
        std::string_view message = std::string_view(),
        ToastVariant variant = ToastVariant::Info,
        float durationSeconds = 4.0f);
    void setToastPosition(ToastPosition position);
    ToastPosition toastPosition() const;
    std::span<const ToastItem> activeToasts() const;
    FrameArena& frameArena();
    Vec2 scrollOffsetFor(uint64_t stableKey) const;
    void setScrollTargetY(uint64_t stableKey, float y);
    Rect previousBoundsFor(uint64_t stableKey) const;
    Vec2 previousMaxScrollFor(uint64_t stableKey) const;
    bool isOccludedByOverlayAbove(uint64_t stableKey) const;
    bool isWidgetUnobstructedAtMouse(uint64_t widgetId) const;
    uint64_t peekWidgetId(std::string_view label) const;
    void recordLastWidget(uint64_t widgetId, const Rect& bounds, bool hovered);
    uint64_t lastWidgetId() const;
    bool wasLastWidgetHovered() const;
    Rect lastWidgetBounds() const;

    ComputedStyle resolveStyle(
        const Style& declared,
        const ComputedStyle* parentComputed = nullptr,
        const Vec2& parentSize = Vec2(0.0f, 0.0f)) const;

    Vec2 measureText(
        std::string_view utf8Text,
        const TextStyle& style = TextStyle(),
        float maxWidth = 0.0f);
    float caretOffsetForByte(
        std::string_view utf8Line,
        const TextStyle& style,
        size_t byteIndex);
    size_t hitTestTextByte(
        std::string_view utf8Line,
        const TextStyle& style,
        float localX);
    std::vector<std::pair<float, float>> selectionSpansForBytes(
        std::string_view utf8Line,
        const TextStyle& style,
        size_t startByte,
        size_t endByte);
    Vec2 drawText(
        std::string_view utf8Text,
        const Vec2& position,
        const TextStyle& style = TextStyle(),
        float maxWidth = 0.0f);

    uint64_t nextWidgetId(std::string_view label);
    NodeId currentParentNode() const;
    void pushContainerNode(NodeId containerId, uint64_t scopeHash);
    void popContainerNode();
    void beginRichTextNode(const Style& baseStyle);
    void addRichTextSpan(
        std::string_view utf8Text,
        const Style& spanStyle,
        uint64_t spanId = 0);
    void endRichTextNode();
    bool isInsideRichText() const;

    WidgetInteraction interactWidget(uint64_t widgetId, bool focusable, bool enabled);
    void setFocusedWidget(uint64_t widgetId, bool keyboardTriggered = false);
    uint64_t focusedWidget() const;
    TextEditState& textEditState(uint64_t widgetId);

    bool isInsideFrame() const;
    uint64_t frameIndex() const;
    float deltaTime() const;
    Vec2 viewportSize() const;
    Vec2 framebufferSize() const;
    CursorKind activeCursor() const;
    bool needsRedraw() const;

    InputView input() const;
    DrawList& drawList();
    const DrawList& drawList() const;
    FontAtlas& fontAtlas();
    const FontAtlas& fontAtlas() const;
    StyleStore& styleStore();
    const StyleStore& styleStore() const;
    LayoutEngine& layout();
    const LayoutEngine& layout() const;

private:
    struct ScrollRuntimeState {
        Vec2 current;
        Vec2 target;
        uint64_t lastSeenFrame = 0;
    };

    struct CachedNodeBounds {
        Rect borderBox;
        Rect clipBox;
        Vec2 maxScroll;
        bool hasClip = false;
        uint32_t enterOrder = 0;
        uint32_t exitOrder = 0;
    };

    struct HitOccluder {
        Rect borderBox;
        Rect clipBox;
        bool hasClip = false;
        uint32_t enterOrder = 0;
    };

    struct ContainerStackEntry {
        NodeId contentNode = kInvalidNode;
        uint64_t scopeHash = 0;
        uint32_t childCounter = 0;
    };

    struct RichTextBuilder {
        struct SpanEntry {
            std::string text;
            Style style;
            uint64_t spanId = 0;
        };
        NodeId nodeId = kInvalidNode;
        Style baseStyle;
        std::vector<SpanEntry> spans;
    };

    struct WindowFrameRegion {
        Rect bounds;
        Rect clipBox;
        bool hasClip = false;
        WindowHitZone zone = WindowHitZone::Client;
    };

    struct ExternalPopupWindow {
        uint64_t hostHandle = 0;
        uint64_t lastSeenFrame = 0;
    };

    const TextLayoutResult& resolveTextLayout(
        std::string_view utf8Text,
        const TextStyle& style,
        float maxWidth);
    void finalizeLayoutAndEmit();
    void emitToasts();
    void emitDragGhost();
    NodeId ensureOverlayRootNode();
    void propagateParentInteractionStates();
    void collectPaintOrder(NodeId id, std::vector<NodeId>& outOrder) const;
    Rect computeSubtreeBounds(NodeId id) const;
    void emitLayoutNode(NodeId id);
    void pruneRetainedStates();

    InputState _input;
    DrawList _drawList;
    FontAtlas _fontAtlas;
    StyleStore _styleStore;
    LayoutEngine _layout;
    MotionEngine _motion;

    FlatMap<uint64_t, ScrollRuntimeState> _scrollStates;
    FlatMap<uint64_t, CachedNodeBounds> _previousBounds;
    FlatMap<uint64_t, TextEditState> _textEditStates;
    std::vector<HitOccluder> _previousOccluders;
    std::vector<ContainerStackEntry> _containerStack;
    std::vector<RichTextBuilder> _richTextStack;
    std::vector<std::vector<ContainerStackEntry>> _overlaySavedStacks;
    std::vector<uint64_t> _idScopeStack;
    std::vector<uint64_t> _focusOrder;
    std::vector<uint64_t> _previousFocusOrder;
    std::vector<uint64_t> _focusTrapOrder;
    std::vector<uint64_t> _previousFocusTrapOrder;
    int _focusTrapDepth = 0;
    bool _hadFocusTrapThisFrame = false;
    bool _previousHadFocusTrap = false;
    std::vector<uint8_t> _disabledStack;
    int _disabledDepth = 0;
    bool _hasExplicitCursor = false;
    NodeId _overlayRootNode = kInvalidNode;
    FlatMap<uint64_t, PopupRuntimeState> _popupStates;
    TextLayoutCache _textLayoutCache;
    mutable FrameArena _frameArena;
    DragDropState _dragDrop;
    std::vector<ToastItem> _toasts;
    ToastPosition _toastPosition = ToastPosition::BottomRight;
    uint64_t _nextToastId = 1;
    std::vector<WindowFrameRegion> _windowFrameRegions;
    std::vector<WindowFrameRegion> _previousWindowFrameRegions;
    std::vector<NodeId> _scratchRoots;
    std::vector<NodeId> _scratchPaintOrder;
    mutable std::vector<NodeId> _scratchOrderedChildren;
    std::vector<uint64_t> _previousLiveHoveredKeys;
    std::vector<uint64_t> _currentLiveHoveredKeys;
    ClipboardCallbacks _clipboard;
    TextureCallbacks _textureCallbacks;
    WindowCallbacks _windowCallbacks;
    PlatformCallbacks _platformCallbacks;
    PopupWindowCallbacks _popupWindowCallbacks;
    AccessibilityCallbacks _accessibilityCallbacks;
    std::vector<AccessibleNode> _accessibleNodes;
    uint64_t _lastAccessibleFocusId = 0;
    bool _accessibilityEnabled = false;
    struct AccessibleActionRequest {
        uint64_t nodeId = 0;
        AccessibleAction action = AccessibleAction::Invoke;
        std::string textValue;
        double numericValue = 0.0;
    };
    std::mutex _accessibleActionMutex;
    std::vector<AccessibleActionRequest> _pendingAccessibleActions;
    std::vector<AccessibleActionRequest> _activeAccessibleActions;
    FlatMap<uint64_t, ExternalPopupWindow> _externalPopups;
    FlatMap<uint64_t, CachedImageTexture> _imageTextureCache;
    FlatMap<uint64_t, SvgDocumentData> _svgCache;
    std::string _fallbackClipboard;
    void* _nativeWindowHandle = nullptr;
    bool _nativeHookAttached = false;
    WindowAppearance _windowAppearance;
    FrameMetrics _metrics;
    bool _textInputFocusedThisFrame = false;
    bool _previousTextInputFocused = false;
    bool _uiDevMode = false;
    DevToolsState _devToolsState;
    std::unique_ptr<LiveDebugBridge> _liveDebugBridge;

    uint64_t _hoveredId = 0;
    uint64_t _activeId = 0;
    uint64_t _focusedId = 0;
    uint64_t _draggingScrollbarId = 0;
    float _scrollbarDragOffset = 0.0f;
    bool _draggingScrollbarHorizontal = false;
    uint64_t _lastWidgetId = 0;
    Rect _lastWidgetBounds;
    bool _lastWidgetHovered = false;
    uint32_t _paintOrderCounter = 0;
    uint32_t _topmostOccluderAtMouse = 0;
    bool _focusVisible = false;
    bool _clickedFocusThisFrame = false;
    bool _hasActiveSmoothScroll = false;
    uint32_t _rootChildCounter = 0;
    CursorKind _activeCursor = CursorKind::Default;

    Vec2 _viewportSize;
    Vec2 _framebufferSize;
    Vec2 _referenceResolution = Vec2(1280.0f, 720.0f);
    ScaleMode _scaleMode = ScaleMode::FixedLogical;
    float _viewportScale = 1.0f;
    float _effectiveScale = 1.0f;
    float _rootFontSize = kDefaultRootFontSize;
    float _deltaTime = kDefaultFrameDeltaSeconds;
    uint64_t _frameIndex = 0;
    bool _isInsideFrame = false;
    bool _reducedMotion = false;
};

Context* currentContext();
void setCurrentContext(Context* context);

void setTheme(Theme themeValue);
bool setTheme(std::string_view themeName);
Theme theme();
void registerTheme(std::string_view name, const ThemePreset& preset);
bool unregisterTheme(std::string_view name);
bool hasTheme(std::string_view name);
std::string_view activeCustomTheme();
std::vector<std::string> customThemeNames();
void setVar(std::string_view name, const Color& color);
void setVar(std::string_view name, std::string_view hexColor);
void setVar(std::string_view name, const char* hexColor);
void setVar(std::string_view name, const Length& lengthValue);
void setVar(std::string_view name, float pixels);
void setVar(std::string_view name, int pixels);
void setUiDevMode(bool enabled);
bool uiDevMode();
void pushId(uint64_t id);
void pushId(std::string_view id);
void popId();
bool shortcut(
    Key key,
    bool ctrl = false,
    bool shift = false,
    bool alt = false,
    bool allowWhileTyping = false);
Theme detectSystemTheme();
bool detectSystemReducedMotion();
}
