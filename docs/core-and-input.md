# Core, Input, Scaling & Windowing

`holo::Context` is the central runtime object for a UI instance. It holds retained widget interaction state, fonts, theme tokens, animation timelines, the layout solver, accessibility tree, and the per-frame draw list.

---

## 1. Context Lifecycle & Thread Affinity

`holo::Context` binds to the calling thread whenever `makeCurrent()` or `beginFrame()` runs. Multiple independent contexts can exist in the same process (for separate windows or threads).

```cpp
holo::Context ui;
ui.loadSystemDefaultFont();
ui.setTheme(holo::Theme::Dark);
```

### Frame Loop Methods

| Method | Signature | Description |
| --- | --- | --- |
| `makeCurrent` | `void makeCurrent()` | Sets `this` as the active thread-local context (`holo::currentContext()`). |
| `beginFrame` | `void beginFrame(float width, float height, float mouseX, float mouseY, bool mouseDown, float deltaSeconds = 1.0f / 60.0f)` | Calls `makeCurrent()`, consumes queued events, updates DPI/scaling, solves tab navigation and occluders, and opens frame recording. |
| `endFrame` | `void endFrame()` | Emits toasts & drag ghosts, manages focus traps, runs `:has()` propagation, Flexbox/Grid layout, motion stepping, SDF draw emission, accessibility sync, and Live Debug ticking. |
| `isInsideFrame` | `bool isInsideFrame() const` | `true` between `beginFrame()` and `endFrame()`. |
| `frameIndex` | `uint64_t frameIndex() const` | Monotonically incrementing frame counter. |
| `deltaTime` | `float deltaTime() const` | Frame elapsed time in seconds. |
| `metrics` | `const FrameMetrics& metrics() const` | Timing (`frameMs`, `layoutMs`), counts (`nodeCount`, `drawCommandCount`, `vertexCount`, `indexCount`, `layerCount`), and atlas size. |

### Static Helpers on Namespace `holo`
- `Context* currentContext()` / `void setCurrentContext(Context*)`
- `void setTheme(Theme)` / `Theme theme()`
- `void setVar(...)` (delegates to current context)
- `void setUiDevMode(bool)` / `bool uiDevMode()`
- `void pushId(uint64_t)` / `void pushId(std::string_view)` / `void popId()`
- `bool shortcut(Key, bool ctrl = false, bool shift = false, bool alt = false, bool allowWhileTyping = false)`
- `Theme detectSystemTheme()` / `bool detectSystemReducedMotion()`

---

## 2. Logical Scaling & DPI (`ScaleMode`)

HoloUI automatically decouples layout logical coordinates from framebuffer pixel resolution so UIs behave identically across 1080p, 1440p, 4K, and high-DPI monitors.

```cpp
enum class ScaleMode : uint8_t {
    FixedLogical = 0,
    DpiAware = 1,
    ReferenceHeight = 2,
    ReferenceFit = 3
};
```

| Mode | Behavior |
| --- | --- |
| `FixedLogical` | Uses `viewportScale()` directly (defaults to `1.0f`). |
| `DpiAware` | Multiplies `viewportScale()` by `platformDpiScale()` (queried from native window / OS callbacks). |
| `ReferenceHeight` | Scales proportionally to `framebufferHeight / referenceResolution().y * viewportScale()`. |
| `ReferenceFit` | Uniform fit using `min(fbW / refW, fbH / refH) * viewportScale()`. |

Related methods on `Context`:
- `void setScaleMode(ScaleMode mode)` / `ScaleMode scaleMode() const`
- `void setViewportScale(float scale)` / `float viewportScale() const`
- `void setReferenceResolution(float width, float height)` / `Vec2 referenceResolution() const`
- `float effectiveScale() const` — final scale factor applied to this frame.
- `Vec2 viewportSize() const` — logical layout size (`framebufferSize / effectiveScale()`).
- `Vec2 framebufferSize() const` — raw pixel size passed to `beginFrame()`.

Always pass raw client framebuffer pixels into `beginFrame(fbW, fbH, mousePxX, mousePxY, ...)` — HoloUI scales mouse coordinates into logical space internally.

---

## 3. Input, Shortcuts & IME

Call event setters between frames (for example inside your Win32 `WndProc`, GLFW, SDL, or X11 event loop):

- `void setMouseButton(MouseButton button, bool isDown)` (`Left`, `Right`, `Middle`)
- `void addScroll(float scrollX, float scrollY)` (mouse wheel deltas accumulate until `beginFrame`)
- `void setKey(Key key, bool isDown)`
- `void setModifiers(bool shiftDown, bool ctrlDown, bool altDown)`
- `void addTextInput(std::string_view utf8Text)` (accumulates UTF-8 character input for focused text widgets)
- `void setCompositionText(std::string_view utf8Preedit, int cursorOffset = -1)` (IME composition underline / preedit text)
- `void setTouchPoint(uint64_t touchId, float x, float y, TouchPhase phase)` (multi-touch contacts; automatic 2-finger pinch tracking; auto-wired from Win32 `WM_POINTER*`)
- `void addPinchDelta(float deltaScale, float centerX, float centerY)` (explicit trackpad/OS pinch gesture delta)
- `void addDroppedFile(std::string_view filePath)` / `addDroppedFiles(...)` (per-frame OS file drops; auto-wired from Win32 `WM_DROPFILES`)

### Keyboard Shortcut Helper

```cpp
if (ui.shortcut(holo::Key::S, true /* ctrl */)) {
    saveDocument();
}
```

By default, `shortcut()` suppresses single-key triggers while a text input is focused unless `ctrl` or `alt` is held or `allowWhileTyping = true`.

### Reading Input (`ui.input()` -> `InputView`)

Always feed events into `Context` using the setters above. `Context::input()` returns a lightweight read-only `holo::InputView` (getters only, no mutators):

- `mousePosition()`, `mouseDelta()`, `scrollDelta()`
- `isMouseDown(btn)`, `wasMousePressed(btn)`, `wasMouseReleased(btn)`
- `isKeyDown(key)`, `wasKeyPressed(key)`, `wasKeyReleased(key)`
- `isShiftDown()`, `isCtrlDown()`, `isAltDown()`
- `textInput()`, `compositionText()`, `compositionCursorOffset()`
- `activeTouches()`, `pinchGesture()`, `droppedFiles()`, `hasDroppedFiles()`

(`InputState` holds the underlying mutable queue used by `Context` and unit tests.)

---

## 4. Custom Window Frame & Native Platform Integration

HoloUI lets you remove the OS chrome and render a cross-platform custom titlebar while retaining native drag, double-click maximize, snap layouts, rounded corners, and DWM backdrops (Mica/Acrylic).

### Binding & Window Appearance

```cpp
ui.bindNativeWindow(hwnd, true /* attachPlatformHook */);
ui.setTitleBarVisible(false);
ui.setWindowAppearance(holo::WindowBackdrop::Mica, true /* darkTitleBar */, true /* roundedCorners */);
```

- **Windows (`Win32`)**: Attaching the hook handles `WM_NCCALCSIZE`, `WM_NCHITTEST` via `ui.hitTestWindowFrame(x, y)`, and DPI messages automatically.
- **Linux (`Wayland` & `X11`)**: `LinuxPlatform` exposes `isWaylandSession()` / `isX11Session()`, Wayland/X11 clipboard (`wl-paste`/`wl-copy` with `xclip` fallback), escaped `zenity` file/folder/message dialogs, and X11 window actions (`startWindowDrag` with `XQueryPointer`, `minimizeWindow`, `toggleMaximizeWindow`, `closeWindow`, `setTitleBarVisible`). `examples/ShopLinuxHost.h` demonstrates both native Wayland (`xdg-shell` + `VK_KHR_wayland_surface`, enabled automatically when `libwayland-dev` and `wayland-protocols` are installed) and X11 (`VK_KHR_xlib_surface`) with automatic fallback and `poll()` idle waiting.
- **macOS / Custom Engines**: Supply `WindowCallbacks` and call `ui.hitTestWindowFrame(x, y)` or `ui.wantsWindowDrag(x, y)`:

```cpp
ui.setWindowCallbacks({
    .onMinimize = [&]() { minimizeOsWindow(); },
    .onToggleMaximize = [&]() { toggleMaxOsWindow(); },
    .onClose = [&]() { requestExit(); },
    .onStartDrag = [&]() { startOsDrag(); },
    .onSetTitleBarVisible = [&](bool v) { setOsDecorated(v); },
    .onApplyAppearance = [&](const holo::WindowAppearance& a) { applyOsStyle(a); }
});
```

Control methods:
- `void minimizeWindow()`, `void toggleMaximizeWindow()`, `void closeWindow()`, `void startWindowDrag()`
- `void registerWindowFrameRect(WindowHitZone zone, const Rect& bounds)` (`Client`, `TitleBarDrag`, `MinimizeButton`, `MaximizeButton`, `CloseButton`)
- `WindowHitZone hitTestWindowFrame(float x, float y) const`
- `bool wantsWindowDrag(float x, float y) const`

>Note: Any widget styled with `.windowDragRegion(true)` automatically registers `WindowHitZone::TitleBarDrag`, and overlays rendered on top mask out titlebar drag/button regions automatically.

>Note: On Windows, calling `setTitleBarVisible(false)` / `bindNativeWindow(...)` changes the window's client rect. If you create your D3D11 or Vulkan swapchain before those calls, initialize your cached swapchain size from the actual created dimensions (e.g. `scDesc.BufferDesc.Width`/`Height` or `vk.extent.width`/`height`) rather than the refreshed `GetClientRect` size so frame 1 resizes immediately instead of stretching.

---

## 5. Platform Callbacks, Dialogs & Clipboard

### Clipboard
Built-in implementations exist for Win32, Linux (X11/Wayland utilities), and macOS, with an automatic internal fallback buffer. Override via `ui.setClipboardCallbacks({getText, setText})`.

### Native Dialogs & IME
Use `Context` methods directly or override via `PlatformCallbacks`:
- `openFileDialog(title, filter, defaultPath)`
- `saveFileDialog(title, filter, defaultPath)`
- `pickFolderDialog(title, defaultPath)`
- `showMessageDialog(title, message, MessageDialogButtons::Ok | OkCancel | YesNo)`
- `setImeCursorRect(rect)` / `platformDpiScale()` / `detectSystemTheme()` / `detectSystemReducedMotion()`

### System Settings Sync
Calling `ui.syncWithSystemSettings()` detects OS light/dark theme and reduced-motion preference once or on system change events.

### Multi-Window Native Popups (Optional)
`ui.setPopupWindowCallbacks({createPopupWindow, updatePopupWindow, destroyPopupWindow})` with `syncExternalPopupWindow(id, rect)` and `closeExternalPopupWindow(id)` lets host engines back menus/dropdowns with separate OS windows (used by `D3D11Backend::enableNativePopupWindows()`).

---

## 6. ID Scoping, Overlays, Focus Traps & Interaction State

### ID Disambiguation
Every widget hashes its parent container hash + label + sequential counter.
- **Same label in a list**: Use `"Item##row_42"` (`visibleLabel()` strips `##row_42` before rendering, while the full string participates in hashing) or wrap with `ui.pushId(index)` / `ui.popId()`.

### Overlays & Focus Scope
- `pushOverlay()` / `popOverlay()` detaches layout placement to the root overlay container (`zIndex = 10000`) and prevents underlying widgets from capturing hover/clicks/scroll.
- `pushFocusScope(bool trapFocus = true)` / `popFocusScope()` restricts Tab cycling and focus to controls inside modals/drawers.
- `pushDisabled(bool)` / `popDisabled()` disables entire subtrees.
- `isOccludedByOverlayAbove(stableKey)` / `isWidgetUnobstructedAtMouse(widgetId)` expose occlusion queries directly.

---

## 7. Accessibility Tree & Native Screenreader Bridge

HoloUI maintains a structural accessibility tree (`holo::AccessibleNode` with roles `Window`, `Pane`, `Text`, `Button`, `CheckBox`, `Switch`, `Slider`, `TextBox`, `Image`, `ScrollArea`, `Separator`, `ListItem`, `Menu`, `MenuItem`, `Tab`, `TabPanel`, `Dialog`, `Tree`, `TreeItem`, `ProgressBar`, `ComboBox`) including hierarchical `childIndices`, range values, toggle/expand/selection state, and password masking:

- `ui.setAccessibilityEnabled(true)` (automatically enabled when `bindNativeWindow(...)` attaches on Windows)
- `ui.setAccessibilityCallbacks({onTreeUpdated, onFocusChanged, onActionRequested})`
- `ui.queueAccessibleAction(nodeId, action, textValue, numericValue)` — thread-safe action injection (`Focus`, `Invoke`, `Toggle`, `Expand`, `Collapse`, `SetValue`, `SetNumericValue`, `Select`, `ScrollIntoView`) executed on the next `beginFrame()` / `interactWidget()`
- `Win32Accessibility` automatically handles `WM_GETOBJECT` (`UiaRootObjectId`) via dynamically loaded `uiautomationcore.dll` and exposes full UIA patterns (`Invoke`, `Toggle`, `RangeValue`, `Value`, `ExpandCollapse`, `SelectionItem`) to Narrator and NVDA whenever `ui.bindNativeWindow(hwnd)` is used.
- `ui.accessibleNodes()` — read-only `std::span<const AccessibleNode>`
- `ui.dumpLayoutSummary()` — compact plain-text tree dump for quick logging.
