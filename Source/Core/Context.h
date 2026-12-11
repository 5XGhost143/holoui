#pragma once

#include "Drawing/DrawList.h"
#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Input/InputState.h"
#include "Layout/LayoutEngine.h"
#include "Motion/MotionEngine.h"
#include "Style/ComputedStyle.h"
#include "Style/Style.h"
#include "Style/StyleStore.h"
#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"
#include "Text/TextStyle.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace holo {
inline constexpr float kDefaultFrameDeltaSeconds = 1.0f / 60.0f;
inline constexpr float kDefaultRootFontSize = 16.0f;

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
    float scrollX = 0.0f;
    bool selectAll = false;
    bool wasFocused = false;
    uint64_t lastSeenFrame = 0;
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

    void finalizeLayoutAndEmit();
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

    std::unordered_map<uint64_t, ScrollRuntimeState> _scrollStates;
    std::unordered_map<uint64_t, CachedNodeBounds> _previousBounds;
    std::unordered_map<uint64_t, TextEditState> _textEditStates;
    std::vector<HitOccluder> _previousOccluders;
    std::vector<ContainerStackEntry> _containerStack;
    std::vector<uint64_t> _focusOrder;
    std::vector<uint64_t> _previousFocusOrder;

    uint64_t _hoveredId = 0;
    uint64_t _activeId = 0;
    uint64_t _focusedId = 0;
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
}
