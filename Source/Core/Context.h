#pragma once

#include "Drawing/DrawList.h"
#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Input/InputState.h"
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

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
inline constexpr float kDefaultFrameDeltaSeconds = 1.0f / 60.0f;
inline constexpr float kDefaultRootFontSize = 16.0f;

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
    int highlightedIndex = -1;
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

    bool loadFontFromFile(std::string_view familyName, std::string_view filePath);
    bool loadFontFromMemory(std::string_view familyName, std::span<const uint8_t> ttfBytes);

    void setTheme(Theme themeValue);
    Theme theme() const;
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

    void setClipboardCallbacks(ClipboardCallbacks callbacks);
    std::string readClipboard() const;
    void writeClipboard(std::string_view utf8Text);

    void pushId(uint64_t id);
    void pushId(std::string_view id);
    void popId();

    bool shortcut(
        Key key,
        bool ctrl = false,
        bool shift = false,
        bool alt = false,
        bool allowWhileTyping = false) const;

    void registerWindowChromeRect(WindowHitZone zone, const Rect& bounds);
    WindowHitZone hitTestWindowChrome(float x, float y) const;
    bool wantsWindowDrag(float x, float y) const;

    const FrameMetrics& metrics() const;
    void markTextInputFocused();
    std::string_view visibleLabel(std::string_view rawLabel) const;

    void pushOverlay();
    void popOverlay();
    void pushFocusScope(bool trapFocus = true);
    void popFocusScope();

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
    Vec2 drawText(
        std::string_view utf8Text,
        const Vec2& position,
        const TextStyle& style = TextStyle(),
        float maxWidth = 0.0f);

    uint64_t nextWidgetId(std::string_view label);
    NodeId currentParentNode() const;
    void pushContainerNode(NodeId containerId, uint64_t scopeHash);
    void popContainerNode();

    WidgetInteraction interactWidget(uint64_t widgetId, bool focusable, bool enabled);
    void setFocusedWidget(uint64_t widgetId, bool keyboardTriggered = false);
    uint64_t focusedWidget() const;
    TextEditState& textEditState(uint64_t widgetId);

    bool isInsideFrame() const;
    uint64_t frameIndex() const;
    float deltaTime() const;
    Vec2 viewportSize() const;
    CursorKind activeCursor() const;

    const InputState& input() const;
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

    struct WindowChromeRegion {
        Rect bounds;
        WindowHitZone zone = WindowHitZone::Client;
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
    std::vector<std::vector<ContainerStackEntry>> _overlaySavedStacks;
    std::vector<uint64_t> _idScopeStack;
    std::vector<uint64_t> _focusOrder;
    std::vector<uint64_t> _previousFocusOrder;
    std::vector<uint64_t> _focusTrapOrder;
    std::vector<uint64_t> _previousFocusTrapOrder;
    int _focusTrapDepth = 0;
    NodeId _overlayRootNode = kInvalidNode;
    FlatMap<uint64_t, PopupRuntimeState> _popupStates;
    TextLayoutCache _textLayoutCache;
    FrameArena _frameArena;
    DragDropState _dragDrop;
    std::vector<ToastItem> _toasts;
    ToastPosition _toastPosition = ToastPosition::BottomRight;
    uint64_t _nextToastId = 1;
    std::vector<WindowChromeRegion> _windowChromeRegions;
    std::vector<WindowChromeRegion> _previousWindowChromeRegions;
    std::vector<NodeId> _scratchRoots;
    std::vector<NodeId> _scratchPaintOrder;
    mutable std::vector<NodeId> _scratchOrderedChildren;
    std::vector<uint64_t> _previousLiveHoveredKeys;
    std::vector<uint64_t> _currentLiveHoveredKeys;
    ClipboardCallbacks _clipboard;
    std::string _fallbackClipboard;
    FrameMetrics _metrics;
    bool _textInputFocusedThisFrame = false;
    bool _previousTextInputFocused = false;
    bool _uiDevMode = false;

    uint64_t _hoveredId = 0;
    uint64_t _activeId = 0;
    uint64_t _focusedId = 0;
    uint64_t _draggingScrollbarId = 0;
    float _scrollbarDragOffset = 0.0f;
    uint64_t _lastWidgetId = 0;
    Rect _lastWidgetBounds;
    bool _lastWidgetHovered = false;
    uint32_t _paintOrderCounter = 0;
    uint32_t _topmostOccluderAtMouse = 0;
    bool _focusVisible = false;
    bool _clickedFocusThisFrame = false;
    uint32_t _rootChildCounter = 0;
    CursorKind _activeCursor = CursorKind::Default;

    Vec2 _viewportSize;
    float _rootFontSize = kDefaultRootFontSize;
    float _deltaTime = kDefaultFrameDeltaSeconds;
    uint64_t _frameIndex = 0;
    bool _isInsideFrame = false;
    bool _reducedMotion = false;
};

Context* currentContext();
void setCurrentContext(Context* context);

void setTheme(Theme themeValue);
Theme theme();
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
