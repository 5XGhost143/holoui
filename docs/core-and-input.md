# Core Context & Input API Reference

This page documents `Core/Context.h`, `Core/PlatformCapabilities.h`, `Input/Key.h`, and `Input/InputState.h`. All symbols reside in namespace `holo`.

---

## `holo::PlatformCapabilities`

Defined in `Core/PlatformCapabilities.h`. Provides `constexpr` compile-time queries indicating which graphics backends were compiled into `HoloUI` on the target platform.

```cpp
namespace holo {

struct PlatformCapabilities {
    static constexpr bool hasVulkan();
    static constexpr bool hasD3D11();
};

}
```

| Method | Preprocessor Macro | Linux | Windows |
| --- | --- | --- | --- |
| `hasVulkan()` | `HOLO_HAS_VULKAN` | `true` (when `HOLO_BUILD_ADAPTERS=ON`) | `true` (when `HOLO_BUILD_ADAPTERS=ON`) |
| `hasD3D11()` | `HOLO_HAS_D3D11` | `false` | `true` (when `HOLO_BUILD_ADAPTERS=ON`) |

Platform macros also defined publicly on `HoloUI`:
- `HOLO_PLATFORM_WINDOWS` on Windows (`WIN32`).
- `HOLO_PLATFORM_LINUX` on Linux (`UNIX AND NOT APPLE`).

---

## `holo::Context`

Defined in `Core/Context.h`. `Context` is the central, platform-independent UI state container. It owns the `InputState`, `DrawList`, `FontAtlas` (preloaded with an embedded clean sans-serif TrueType font), `StyleStore`, `LayoutEngine`, `MotionEngine`, widget focus state, smooth-scroll runtime state, and text-input caret state.

`Context` is non-copyable (`Context(const Context&) = delete`). Multiple independent `Context` instances may coexist (for example, one per OS window or offscreen render target).

### Construction and Thread-Local Context Activation

```cpp
Context();
~Context();

void makeCurrent();
```

- **`Context()`**: Initializes all subsystems, loads the embedded default TrueType font under family name `"default"`, populates built-in `Dark` and `Light` theme variables (defaulting to `Theme::Dark`), and sets this instance as the active thread-local context if none is currently active.
- **`~Context()`**: Destroys the context. If this instance is currently the thread-local context (`currentContext() == this`), resets the thread-local pointer to `nullptr`.
- **`makeCurrent()`**: Explicitly sets this `Context` as the thread-local active context used by free functions such as `holo::window(...)`, `holo::button(...)`, `holo::setTheme(...)`, and `holo::setVar(...)`.

#### Global Thread-Local Context Accessors

```cpp
Context* currentContext();
void setCurrentContext(Context* context);
```

- **`currentContext()`**: Returns the active `Context*` on the calling thread, or `nullptr` if none is bound.
- **`setCurrentContext(context)`**: Binds `context` (or `nullptr`) as the calling thread's active context.

---

### Frame Lifecycle Methods

```cpp
void beginFrame(
    float width,
    float height,
    float mouseX,
    float mouseY,
    bool mouseDown,
    float deltaSeconds = 1.0f / 60.0f);

void endFrame();
```

#### `beginFrame`
Starts a new UI frame and automatically calls `makeCurrent()`.

| Parameter | Type | Default | Description |
| --- | --- | --- | --- |
| `width` | `float` | *required* | Viewport width in logical pixels (clamped internally to `>= 0.0f`). Resolves `vw()` units and root layout bounds. |
| `height` | `float` | *required* | Viewport height in logical pixels (clamped internally to `>= 0.0f`). Resolves `vh()` units and root layout bounds. |
| `mouseX` | `float` | *required* | Cursor X coordinate in pixels relative to the top-left corner `(0, 0)` of the viewport. |
| `mouseY` | `float` | *required* | Cursor Y coordinate in pixels relative to the top-left corner `(0, 0)` of the viewport. |
| `mouseDown` | `bool` | *required* | Current state of `MouseButton::Left` (`true` while held down). If `setMouseButton(MouseButton::Left, ...)` was queued prior to `beginFrame`, the queued state is honored. |
| `deltaSeconds` | `float` | `1.0f / 60.0f` | Elapsed time in seconds since the previous frame. Drives CSS transitions, `@keyframes` animations, spring physics, and smooth scrolling. Negative values are clamped to `0.0f`. |

During `beginFrame`:
- `frameIndex()` increments by `1`.
- Pending keyboard, mouse-button, scroll-wheel, and UTF-8 text events queued since the previous frame are latched into `InputState` so `wasMousePressed`, `wasMouseReleased`, `wasKeyPressed`, and `wasKeyReleased` reflect exact single-frame transitions.
- `Tab` / `Shift+Tab` keyboard focus cycling is evaluated against the previous frame's focusable widget order (`_focusVisible` becomes `true` when focus moves via keyboard).
- `DrawList` and `LayoutEngine` clear their per-frame element counts while retaining allocated memory buffers.

#### `endFrame`
Finalizes the current UI frame. Must be called after all widgets have been declared and before calling `backend.render(...)`.

During `endFrame`:
1. Any unclosed container scopes on `_containerStack` are safely closed.
2. Clicking empty space outside all focusable widgets clears `_focusedId`.
3. Mouse-wheel scroll deltas are routed to the deepest hovered `OverflowMode::Scroll` container and interpolated smoothly when `smoothScroll` is enabled.
4. Ancestor interaction flags (`hasFocusedChild`, `hasHoveredChild`, `hasActiveChild`) propagate up the `LayoutNode` tree so `.when(holo::hasFocusedChild, ...)` rules take effect before layout solving.
5. `LayoutEngine::compute(...)` resolves all styles, intrinsic text/widget measurements, Flexbox lines, CSS Grid tracks, `Absolute` offsets, scroll offsets, and container queries (`widthBelow`, etc.).
6. `MotionEngine::step(...)` updates active property transitions and `@keyframes` animations across all nodes using `stableKey`.
7. Nodes are traversed in `zIndex`-ordered paint sequence to emit batched SDF shapes, text glyphs, `BackdropBlur` commands, and `PushLayer`/`PopLayer` filter/opacity groups into `drawList()`, while caching final transformed bounds and paint-order occlusion intervals for next-frame hit testing.

> **Hit-Testing & Occlusion**: When a higher `zIndex` panel or overlapping window covers a widget underneath, HoloUI records paint-order occlusion intervals during `endFrame()` so hover, clicks, cursor changes, and scroll events are automatically blocked on covered widgets.

---

### Input Forwarding Methods on `Context`

Call these methods from your windowing event loop (Win32 `WndProc`, X11 `XNextEvent`, GLFW, SDL, etc.) before `beginFrame`:

```cpp
void setMouseButton(MouseButton button, bool isDown);
void addScroll(float scrollX, float scrollY);
void setKey(Key key, bool isDown);
void setModifiers(bool shiftDown, bool ctrlDown, bool altDown);
void addTextInput(std::string_view utf8Text);
```

| Method | Description |
| --- | --- |
| `setMouseButton(button, isDown)` | Queues the pressed/released state of `MouseButton::Left`, `MouseButton::Right`, or `MouseButton::Middle` for the upcoming frame. |
| `addScroll(scrollX, scrollY)` | Accumulates horizontal and vertical scroll-wheel ticks for the upcoming frame. Positive `scrollY` scrolls upward (toward the top of content); negative `scrollY` scrolls downward (`1.0f` equals one standard mouse-wheel notch, `48.0f` pixels per notch). |
| `setKey(key, isDown)` | Queues key press (`true`) or release (`false`) for a `holo::Key`. |
| `setModifiers(shiftDown, ctrlDown, altDown)` | Updates active keyboard modifier flags (`Shift`, `Ctrl`, `Alt`). Used for `Shift+Tab` reverse focus navigation and `Ctrl+A` select-all in `textInput`. |
| `addTextInput(utf8Text)` | Appends UTF-8 encoded character input typed by the user during this frame. Delivered to the currently focused `holo::textInput` widget. Control characters `< 0x20` and `0x7F` are filtered automatically. |

---

### Font Management Methods

```cpp
bool loadFontFromFile(std::string_view familyName, std::string_view filePath);
bool loadFontFromMemory(std::string_view familyName, std::span<const uint8_t> ttfBytes);
```

- **`loadFontFromFile(familyName, filePath)`**: Reads a `.ttf` TrueType font file from disk and registers it in `fontAtlas()` under `familyName`. Returns `true` if parsing succeeded. Once registered, widgets can select it via `holo::style().font(familyName)` (inheritable by all descendant widgets).
- **`loadFontFromMemory(familyName, ttfBytes)`**: Parses a `.ttf` TrueType font directly from memory (`std::span<const uint8_t>`) and registers it under `familyName`. Copies the font buffer internally so the caller does not need to keep `ttfBytes` alive. Returns `true` on success.
- Replacing `"default"` overrides the built-in embedded font across the entire UI without changing any styles.

---

### Theme and Custom Property (Variable) Methods

Both member functions on `holo::Context` and free functions in namespace `holo` (operating on `currentContext()`) are provided:

```cpp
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
```

Global convenience free functions (forward to `currentContext()` if non-null):

```cpp
void setTheme(Theme themeValue);
Theme theme();
void setVar(std::string_view name, const Color& color);
void setVar(std::string_view name, std::string_view hexColor);
void setVar(std::string_view name, const char* hexColor);
void setVar(std::string_view name, const Length& lengthValue);
void setVar(std::string_view name, float pixels);
void setVar(std::string_view name, int pixels);
```

- **`setTheme(holo::Dark)` / `setTheme(holo::Light)`**: Switches the active theme immediately. Affects all `holo::lightDark(light, dark)` tokens and all built-in theme variables (`"bg"`, `"surface"`, `"text"`, `"accent"`, etc.) unless overridden by a user `setVar(...)` call.
- **`setVar(name, ...)`**: Defines or updates a named color variable or length variable referenced via `holo::var(name)`. Numeric `float` and `int` overloads store pixel lengths (`Length::px(pixels)`).
- **`setRootFontSize(rootFontSize)`**: Sets the root font size in pixels used to evaluate `holo::rem(...)` units and top-level inherited text size. Default is `16.0f` (values `<= 1.0f` are clamped to `1.0f`).

---

### Direct Style Resolution and Immediate Text Helpers

Useful when building custom widgets or drawing directly into `ui.drawList()`:

```cpp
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
```

- **`resolveStyle(declared, parentComputed, parentSize)`**: Resolves a `Style` against the context's current `viewportSize()`, `rootFontSize()`, and `styleStore()`, optionally inheriting typography and color from `parentComputed` and resolving percentage widths/heights against `parentSize`.
- **`measureText(utf8Text, style, maxWidth)`**: Runs `TextLayout::build` using `fontAtlas()` and returns the measured `(width, height)` in pixels. When `maxWidth > 0.0f` and `style.wrap == true`, wraps lines at word/character boundaries up to `maxWidth`.
- **`drawText(utf8Text, position, style, maxWidth)`**: Lays out `utf8Text` and immediately emits textured glyph quads (plus optional `style.textShadow`) into `drawList()` with top-left origin `position`. Returns the measured `Vec2` dimensions.

---

### Custom Widget Authoring & ID Scoping Methods

These methods power HoloUI's built-in widgets and allow applications to build custom first-class widgets that participate in layout, focus navigation, transitions, and `:has()` queries:

```cpp
uint64_t nextWidgetId(std::string_view label);
NodeId currentParentNode() const;
void pushContainerNode(NodeId containerId, uint64_t scopeHash);
void popContainerNode();

WidgetInteraction interactWidget(uint64_t widgetId, bool focusable, bool enabled);
void setFocusedWidget(uint64_t widgetId, bool keyboardTriggered = false);
uint64_t focusedWidget() const;
TextEditState& textEditState(uint64_t widgetId);
```

- **`nextWidgetId(label)`**: Generates a deterministic 64-bit FNV-1a widget ID combining the current container stack's `scopeHash`, the sequential child index within the current container, and `label`. Even two identical labels (e.g., two `"Delete"` buttons in the same row) receive distinct stable IDs because the per-container child ordinal is mixed into the hash.
- **`currentParentNode()`**: Returns the `NodeId` of the currently open container (`window`, `box`, or `scrollArea`), or `kInvalidNode` (`-1`) at the root level.
- **`pushContainerNode(containerId, scopeHash)` / `popContainerNode()`**: Pushes or pops a container scope onto `_containerStack`.
- **`interactWidget(widgetId, focusable, enabled)`**: Hit-tests `widgetId` against its cached bounds and clip rect from the previous frame, updates hover/active/focus state, registers `widgetId` in the `Tab` focus ring if `focusable && enabled`, and returns a `WidgetInteraction` snapshot.
- **`setFocusedWidget(widgetId, keyboardTriggered)`**: Programmatically assigns keyboard focus to `widgetId` (pass `0` to clear focus). When `keyboardTriggered == true`, `:focus-visible` rules also activate.
- **`focusedWidget()`**: Returns the `uint64_t` ID of the currently focused widget, or `0` if none is focused.
- **`textEditState(widgetId)`**: Returns persistent caret/selection state for editable text widgets.

#### `holo::WidgetInteraction`

```cpp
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
```

| Field | Meaning |
| --- | --- |
| `id` | The widget's 64-bit stable ID. |
| `previousBounds` | Resolved border-box `Rect` from the previous frame (used for hit testing and slider dragging). |
| `hasBounds` | `true` if the widget existed in the previous frame and has valid cached bounds. |
| `hovered` | `true` when the cursor is inside `previousBounds` (intersected with any active scroll clip) and no unrelated widget is currently captured as active. |
| `held` | `true` while `MouseButton::Left` was pressed on this widget and is still held down (`:active` state). |
| `pressed` | `true` on the exact frame `MouseButton::Left` transitioned down while hovering this widget. |
| `clicked` | `true` on the exact frame `MouseButton::Left` was released over this widget after being pressed on it, **or** when focused and activated via `Key::Enter` or `Key::Space`. |
| `focused` | `true` when this widget holds focus (`:focus` state). |
| `focusVisible` | `true` when focused via keyboard navigation (`Tab` / `Shift+Tab`), matching CSS `:focus-visible`. |

#### `holo::TextEditState`

```cpp
struct TextEditState {
    size_t caretByte = 0;
    bool selectAll = false;
    bool wasFocused = false;
};
```

---

### Frame & Subsystem Inspection Methods

```cpp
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
```

- **`isInsideFrame()`**: Returns `true` between `beginFrame(...)` and `endFrame()`.
- **`frameIndex()`**: Monotonically increasing 1-based counter incremented on each `beginFrame(...)`.
- **`deltaTime()`**: `deltaSeconds` passed to the most recent `beginFrame(...)`.
- **`viewportSize()`**: `(width, height)` passed to the most recent `beginFrame(...)`.
- **`activeCursor()`**: Resolved `CursorKind` (`Default`, `Pointer`, `Text`, `Grab`, `NotAllowed`) of the currently hovered widget after `endFrame()`. Map this to your OS cursor (`SetCursor` on Win32, `XDefineCursor` on X11) for native cursor feedback.

---

## `holo::MouseButton`, `holo::Key`, and `holo::InputState`

### `holo::MouseButton` (`Input/Key.h`)

```cpp
enum class MouseButton : uint8_t {
    Left = 0,
    Right = 1,
    Middle = 2
};
```

### `holo::Key` (`Input/Key.h`)

```cpp
enum class Key : uint16_t {
    None = 0,
    Tab,
    Enter,
    Escape,
    Space,
    Backspace,
    Delete,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    A,
    C,
    V,
    X,
    Z
};
```

### `holo::InputState` (`Input/InputState.h`)

Read-only access is available via `ui.input()`.

```cpp
class InputState {
public:
    void beginFrame(float mouseX, float mouseY, bool leftMouseDown);
    void setMouseButton(MouseButton button, bool isDown);
    void addScrollDelta(float scrollX, float scrollY);
    void setKeyDown(Key key, bool isDown);
    void setModifiers(bool shiftDown, bool ctrlDown, bool altDown);
    void addTextInput(std::string_view utf8Text);

    Vec2 mousePosition() const;
    Vec2 mouseDelta() const;
    Vec2 scrollDelta() const;

    bool isMouseDown(MouseButton button = MouseButton::Left) const;
    bool wasMousePressed(MouseButton button = MouseButton::Left) const;
    bool wasMouseReleased(MouseButton button = MouseButton::Left) const;

    bool isKeyDown(Key key) const;
    bool wasKeyPressed(Key key) const;
    bool wasKeyReleased(Key key) const;

    bool isShiftDown() const;
    bool isCtrlDown() const;
    bool isAltDown() const;

    std::string_view textInput() const;
};
```

| Query Method | Return Value |
| --- | --- |
| `mousePosition()` | Current cursor position `(x, y)` in viewport coordinates. |
| `mouseDelta()` | Cursor movement `(dx, dy)` since the previous frame (`(0, 0)` on the very first frame). |
| `scrollDelta()` | Latched `(scrollX, scrollY)` wheel delta for the current frame; automatically resets to `(0, 0)` on the next `beginFrame`. |
| `isMouseDown(button)` | `true` while `button` is held down during this frame. |
| `wasMousePressed(button)` | `true` only on the frame `button` transitioned from up to down. |
| `wasMouseReleased(button)` | `true` only on the frame `button` transitioned from down to up. |
| `isKeyDown(key)` | `true` while `key` is held down. |
| `wasKeyPressed(key)` | `true` only on the frame `key` transitioned from up to down. |
| `wasKeyReleased(key)` | `true` only on the frame `key` transitioned from down to up. |
| `isShiftDown()` / `isCtrlDown()` / `isAltDown()` | Current modifier states set via `setModifiers(...)`. |
| `textInput()` | UTF-8 characters typed since the previous frame; cleared automatically at the next `beginFrame`. |

---

## QoL Core APIs: ID Scopes, Shortcuts, Clipboard, Window Frame & `UiDevMode`

- **ID Scopes & `"##"` Labels**:
  - `holo::pushId(uint64_t | std::string_view)` / `holo::popId()` isolates widget IDs in loops.
  - Labels support Dear-ImGui-style `"VisibleText##uniqueSuffix"` syntax.
- **Global & Scoped Shortcuts**:
  - `holo::shortcut(Key::K, /*ctrl=*/true, /*shift=*/false, /*alt=*/false, /*allowWhileTyping=*/false)` automatically suppresses unmodified character shortcuts while a `textInput` is focused.
  - `Key` includes full ASCII `A`–`Z` letter bindings alongside navigation and editing keys.
- **Clipboard Integration**:
  - `ui.setClipboardCallbacks({getText, setText})`, `ui.readClipboard()`, `ui.writeClipboard(...)` (with built-in Win32 clipboard defaults via `Win32Platform`).
- **Custom Titlebar, System Sync & Win32 Frame (`Win32/Win32Platform.h`)**:
  - `ui.hitTestWindowFrame(x, y)` / `ui.wantsWindowDrag(x, y)` returns `WindowHitZone` (`Client`, `TitleBarDrag`, `MinimizeButton`, `MaximizeButton`, `CloseButton`) for host `WM_NCHITTEST` routing.
  - `holo::detectSystemTheme()`, `holo::detectSystemReducedMotion()`, `ui.syncWithSystemSettings()`.
  - `Win32Platform::applyWindowAppearance(hwnd, WindowBackdrop::Mica | Acrylic | Tabbed, darkTitleBar, roundedCorners)`.
- **Theme Presets (`Style/Theme.h`)**:
  - `Theme::Dark`, `Theme::Light`, `Theme::HighContrast`, `Theme::Midnight`, `Theme::Nord`.
- **Developer Mode (`UiDevMode`, Off by Default)**:
  - `ui.setUiDevMode(bool)` / `holo::setUiDevMode(bool)` (defaults to `false`; must be explicitly enabled by the application programmer). Gates `showInspector()`, `debugMetrics()`, and `devThemeEditor()`.
