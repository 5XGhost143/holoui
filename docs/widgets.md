# Widgets API Reference

This page documents every widget function declared in `Widgets/Widgets.h`. All widget functions operate on the calling thread's active `holo::Context` (`holo::currentContext()`, automatically bound by `ui.beginFrame(...)`).

Every widget accepts an optional `const holo::Style& customStyle = holo::Style()`. Because HoloUI gives every widget a polished built-in default style backed by theme tokens (`holo::var("surface")`, `holo::var("accent")`, `holo::var("border")`, etc.), widgets look modern out of the box with zero custom styling while allowing arbitrary CSS-like overrides.

### Style Cascade Order on Widgets

For every widget node, properties cascade in increasing order of specificity:

1. **Inherited CSS Properties** from parent container (`font`, `fontSize`, `fontWeight`, `lineHeight`, `letterSpacing`, `color`, `textAlign`).
2. **Widget Default Style** (built-in padding, radius, theme colors, hover/focus states).
3. **Ancestor Nested `.child(WidgetType, ...)` Rules** declared on any enclosing `window`, `box`, or `scrollArea` (outermost ancestor to innermost parent).
4. **Widget `customStyle` Argument** passed directly to the widget call.
5. **Active Conditional & Pseudo-State Overrides** (`.when(...)`, `.hover(...)`, `.active(...)`, `.focus(...)`, `.focusVisible(...)`, `.checked(...)`, `.disabled(...)`).

---

## Container Widgets

Container widgets open a new layout and ID scope. Every call to `holo::window(...)`, `holo::box(...)`, or `holo::scrollArea(...)` **must** be paired with a matching call to `holo::end()`. Containers can be nested arbitrarily deeply.

### `holo::window`

```cpp
void window(std::string_view title, const Style& customStyle = Style());
```

Opens an elevated panel container with an optional header title and separator.

- **Parameters**:
  - `title`: Header title string (UTF-8). If non-empty, `window` automatically emits a bold title label (`fontSize(17)`, `fontWeight(700)`) and a `1px` horizontal divider above the body content. If `title.empty()`, no header or divider is emitted.
  - `customStyle`: Style overrides applied to the outer window panel.
- **Built-in Default Style**:
  - `flex(holo::Column)`
  - `padding(holo::var("padding"))` (`16px` default)
  - `gap(holo::var("gap"))` (`12px` default)
  - `radius(14)`
  - `background(holo::var("surface"))`
  - `color(holo::var("text"))`
  - `border(1, holo::var("border"))`
  - `shadow(0.0f, 10.0f, 28.0f, holo::rgba(0, 0, 0, 0.35f))`
- **Widget Type Token**: `holo::Window` (`WidgetType::Window`).

```cpp
holo::window("Audio Settings", holo::style().width(380).margin(24, holo::Auto));
holo::text("Configure output levels");
holo::end();
```

---

### `holo::box`

```cpp
void box(const Style& customStyle = Style());
```

Opens a general-purpose layout container (analogous to an HTML `<div>`). Use `box` for Flexbox rows/columns, CSS Grid dashboards, cards, toolbars, glassmorphic panels, or absolute overlays.

- **Parameters**:
  - `customStyle`: Layout and visual properties for the container.
- **Built-in Default Style**:
  - `flex(holo::Column)`
  - Transparent background, `0` padding, `0` border, `align(holo::Stretch)`.
- **Widget Type Token**: `holo::Box` (`WidgetType::Box`).

```cpp
holo::box(holo::style().flex(holo::Row).gap(12).justify(holo::SpaceBetween).align(holo::Center));
holo::text("Resolution");
holo::text("2560 x 1440", holo::style().color(holo::var("text-muted")));
holo::end();
```

---

### `holo::scrollArea`

```cpp
void scrollArea(const Style& customStyle = Style());
```

Opens a clipped, mouse-wheel scrollable container.

- **Parameters**:
  - `customStyle`: Sizing, padding, background, and layout style (typically given a fixed or bounded `height(...)` or `grow(1)`).
- **Built-in Default Style**:
  - `flex(holo::Column)`
  - `gap(8)`
  - `overflow(holo::Scroll)`
  - `smoothScroll(true)`
- **Scrolling Behavior**:
  - Children inside a `scrollArea` do **not** shrink along the scroll axis (`flexShrink` is suppressed along the scrolling direction so overflowing children retain their natural heights/widths).
  - Mouse wheel ticks (`ui.addScroll(dx, dy)`) automatically route to the innermost hovered scrollable container and clamp between `0` and `maxScroll`.
  - With `smoothScroll(true)` (enabled by default on `scrollArea`), scroll offsets interpolate exponentially toward the target scroll position each frame using `deltaTime()`. Pass `holo::style().smoothScroll(false)` for instantaneous stepping.
  - Content outside the `scrollArea`'s border-box is GPU-clipped via hardware scissor rects, and hit-testing automatically ignores scrolled-out child regions.
- **Widget Type Token**: `holo::ScrollArea` (`WidgetType::ScrollArea`).

```cpp
holo::scrollArea(holo::style().height(180).padding(12).radius(10).background(holo::var("surface-elevated")));
for (int i = 0; i < 30; i++) {
    holo::text("Log entry #" + std::to_string(i));
}
holo::end();
```

---

### `holo::end`

```cpp
void end();
```

Closes the most recently opened container (`window`, `box`, or `scrollArea`) on the active `Context`. Safe no-op if called when no container is open.

---

## Content & Interactive Widgets

### `holo::text`

```cpp
void text(std::string_view content, const Style& customStyle = Style());
```

Displays single-line or multi-line UTF-8 text with automatic word wrapping, alignment, optional ellipsis, line clamping, balanced line lengths, and text shadows.

- **Parameters**:
  - `content`: UTF-8 string to render. Supports explicit `\n` line breaks as well as automatic container-width wrapping.
  - `customStyle`: Typography and box overrides (`.fontSize(...)`, `.fontWeight(...)`, `.color(...)`, `.textAlign(...)`, `.ellipsis()`, `.lineClamp(...)`, `.textBalance()`, `.textShadow(...)`, etc.).
- **Built-in Default Style**: Inherits `font`, `fontSize` (`16px` root default), `fontWeight` (`400`), `lineHeight` (`1.4f`), `letterSpacing` (`0px`), `color`, and `textAlign` (`TextAlign::Left`) from its parent container.
- **Widget Type Token**: `holo::Text` (`WidgetType::Text`).

---

### `holo::button`

```cpp
bool button(
    std::string_view label,
    const Style& customStyle = Style(),
    bool enabled = true);
```

Renders an interactive push button with centered label text.

- **Parameters**:
  - `label`: Button caption (UTF-8) and ID hash input.
  - `customStyle`: Visual, layout, state, and transition overrides.
  - `enabled`: When `false`, disables pointer/keyboard activation, removes the button from the `Tab` focus order, applies `.disabled(...)` styles (`opacity(0.45f)` by default), and sets `CursorKind::NotAllowed`.
- **Return Value**:
  - `true` on the frame the button is clicked with `MouseButton::Left` (pressed and released inside bounds) **or** activated via `Key::Enter` / `Key::Space` while focused. Returns `false` otherwise.
- **Built-in Default Style**:
  - `padding(9, 16)`, `radius(holo::var("radius"))` (`10px`)
  - `background(holo::var("surface-elevated"))`, `color(holo::var("text"))`, `border(1, holo::var("border"))`
  - `fontSize(14)`, `fontWeight(600)`, `textAlign(holo::Center)`, `textWrap(false)`
  - `cursor(holo::Pointer)`
  - `.hover(holo::style().background(holo::var("accent-hover")).color("#ffffff"))`
  - `.active(holo::style().background(holo::var("accent")).color("#ffffff"))`
  - `.focusVisible(holo::style().outline(2, holo::var("accent")))`
  - `.disabled(holo::style().opacity(0.45f).cursor(CursorKind::NotAllowed))`
- **Widget Type Token**: `holo::Button` (`WidgetType::Button`).

---

### `holo::checkbox`

```cpp
bool checkbox(
    std::string_view label,
    bool& checked,
    const Style& customStyle = Style(),
    bool enabled = true);
```

Renders a checkable indicator box paired with a text label. When `checked == true`, renders an antialiased vector checkmark inside the indicator box and activates `:checked` styles.

- **Parameters**:
  - `label`: Text displayed next to the checkbox indicator (pass `""` for an indicator-only checkbox).
  - `checked`: In/out boolean reference toggled automatically when the user clicks the row or presses `Enter` / `Space` while focused.
  - `customStyle`: Overrides applied to the outer row container (and `.checked(...)` overrides).
  - `enabled`: Enables or disables interaction and focusability.
- **Return Value**:
  - `true` on the frame `checked` changed value; `false` otherwise.
- **Built-in Default Behavior**:
  - Row layout (`flex(holo::Row)`, `align(holo::Center)`, `gap(10)`), `20x20px` rounded indicator (`radius(6)`), filled with `holo::var("accent")` when checked.
  - Focusable via `Tab` (`:focus-visible` outline on the indicator).
- **Widget Type Token**: `holo::Checkbox` (`WidgetType::Checkbox`).

---

### `holo::toggle`

```cpp
bool toggle(
    std::string_view label,
    bool& value,
    const Style& customStyle = Style(),
    bool enabled = true);
```

Renders a pill-shaped switch (`40x22px` track with a sliding `16x16px` circular thumb) paired with an optional label.

- **Parameters**:
  - `label`: Text displayed alongside the switch (pass `""` for a standalone switch).
  - `value`: In/out boolean reference toggled on click or `Enter` / `Space` key press while focused.
  - `customStyle`: Style overrides applied to the toggle row container.
  - `enabled`: Enables or disables interaction and focusability.
- **Return Value**:
  - `true` on the frame `value` toggled; `false` otherwise.
- **Built-in Default Behavior**:
  - Track transitions smoothly (`transition(0.18f, holo::EaseOut)`) to `holo::var("accent")` when `value == true`, while the circular white thumb slides from the left stop to the right stop.
- **Widget Type Token**: `holo::Toggle` (`WidgetType::Toggle`).

---

### `holo::slider`

```cpp
bool slider(
    std::string_view label,
    float& value,
    float minValue = 0.0f,
    float maxValue = 1.0f,
    const Style& customStyle = Style(),
    bool enabled = true);
```

Renders a labeled horizontal continuous slider with a filled accent progress bar, circular thumb handle, and formatted numeric readout.

- **Parameters**:
  - `label`: Header label displayed on the top-left above the track (if non-empty, paired with a current numeric readout on the top-right).
  - `value`: In/out floating-point value clamped to `[minValue, maxValue]`.
  - `minValue`: Minimum track value (default `0.0f`).
  - `maxValue`: Maximum track value (default `1.0f`).
  - `customStyle`: Style overrides applied to the outer slider container.
  - `enabled`: Enables or disables dragging and keyboard adjustment.
- **Return Value**:
  - `true` on every frame where `value` changed via mouse dragging or keyboard arrow keys; `false` otherwise.
- **Mouse & Keyboard Controls**:
  - Clicking anywhere along the track jumps the thumb immediately to that normalized position and captures active drag tracking until `MouseButton::Left` is released.
  - When focused via `Tab`, `Key::Left` / `Key::Down` decrements `value` by `5%` of `(maxValue - minValue)` (`1%` when `Shift` is held), `Key::Right` / `Key::Up` increments by `5%` (`1%` with `Shift`), `Key::Home` sets `minValue`, and `Key::End` sets `maxValue`.
- **Widget Type Token**: `holo::Slider` (`WidgetType::Slider`).

---

### `holo::textInput`

```cpp
bool textInput(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle = Style(),
    bool enabled = true);
```

Renders a single-line editable UTF-8 text field with placeholder display, caret positioning, and keyboard editing shortcuts.

- **Parameters**:
  - `placeholder`: Hint text rendered in `holo::var("text-muted")` whenever `value.empty()` and unfocused/empty.
  - `value`: In/out UTF-8 `std::string` modified in place as the user types or deletes text.
  - `customStyle`: Style overrides applied to the input field box (border, radius, padding, background, focus ring, etc.).
  - `enabled`: Enables or disables focus and text editing.
- **Return Value**:
  - `true` on every frame `value` was modified; `false` otherwise.
- **Keyboard Editing Support**:
  - **UTF-8 Character Insertion**: Any characters delivered via `ui.addTextInput(...)` are inserted at the current UTF-8 codepoint-aligned caret offset.
  - **`Key::Backspace`**: Deletes the full UTF-8 codepoint immediately preceding the caret (or clears `value` if select-all is active).
  - **`Key::Delete`**: Deletes the full UTF-8 codepoint immediately following the caret (or clears `value` if select-all is active).
  - **`Key::Left` / `Key::Right`**: Moves the caret backward or forward by one UTF-8 codepoint boundary.
  - **`Key::Home` / `Key::End`**: Moves the caret to byte `0` or `value.size()`.
  - **`Ctrl + Key::A`**: Selects the entire string so the next character press, `Backspace`, or `Delete` replaces it cleanly.
  - **`Key::Escape`**: Releases focus from the input field.
  - When newly focused via `Tab`, the caret automatically positions at the end of `value` (`value.size()`). Clicking inside the text field positions the caret near the clicked character offset.
- **Parent `:has()` Integration**:
  - Focusing a `textInput` sets `hasFocusedChild = true` on all enclosing `box` / `window` / `scrollArea` ancestors, enabling `.when(holo::hasFocusedChild, ...)` form-group highlighting.
- **Widget Type Token**: `holo::TextInput` (`WidgetType::TextInput`).

---

### `holo::image`

```cpp
void image(
    TextureId textureId,
    const Vec2& size,
    const Style& customStyle = Style());
```

Displays a GPU texture inside the layout tree with full support for rounded corners (`.radius(...)`), borders (`.border(...)`), shadows (`.shadow(...)`), opacity (`.opacity(...)`), transforms, and post-processing filters (`.blur(...)`, `.brightness(...)`, `.grayscale(...)`).

- **Parameters**:
  - `textureId`: Handle returned by `backend.createTextureRgba8(...)` or `backend.registerExternalTexture(...)`.
  - `size`: Intrinsic `(width, height)` in pixels (can be overridden by `customStyle.width(...)` / `customStyle.height(...)` / `customStyle.aspectRatio(...)`).
  - `customStyle`: Visual, sizing, rounding, border, shadow, and filter properties.
- **Widget Type Token**: `holo::Image` (`WidgetType::Image`).

---

### `holo::separator`

```cpp
void separator(const Style& customStyle = Style());
```

Renders a subtle horizontal divider rule stretching across its parent container.

- **Parameters**:
  - `customStyle`: Style overrides (for example, custom height, margin, or color).
- **Built-in Default Style**:
  - `height(1)`
  - `background(holo::var("border"))`
  - `marginBlock(4)`
- **Widget Type Token**: `holo::Separator` (`WidgetType::Separator`).

---

### `holo::skeleton`

```cpp
void skeleton(const Style& customStyle = Style());
```

Renders an animated shimmering placeholder block (`@keyframes` opacity pulse over a horizontal `surface-elevated` / `border` linear gradient) for loading states.

- **Parameters**:
  - `customStyle`: Width, height, corner radius, or alignment overrides (defaults: `.height(16).radius(8)`).

---

## Icons, Vector Paths & Loading Indicators

- `holo::icon(IconKind kind, float size = 18.0f, const Style& customStyle = Style())`: Renders any of the 45+ built-in Lucide-style UI icons (`Close`, `Minimize`, `Maximize`, `Restore`, `Check`, `ChevronDown`..`Right`, `Search`, `Settings`, `Eye`, `EyeOff`, `Plus`, `Minus`, `Trash`, `Copy`, `Edit`, `Info`, `Warning`, `Error`, `Success`, `Menu`, `Folder`, `File`, `Lock`, `Unlock`, `Sun`, `Moon`, `Refresh`, `Command`, etc.).
- `holo::svgIcon(std::string_view svgPathData, float size = 18.0f, bool filled = false, const Style& customStyle = Style(), float viewBoxSize = 24.0f)`: Parses and renders arbitrary SVG path `d` commands (`M/L/H/V/C/S/Q/T/A/Z`).
- `holo::iconGlyph(std::string_view fontFamily, uint32_t codepoint, float size = 18.0f, const Style& customStyle = Style())`: Renders glyphs from loaded `.ttf` icon fonts.
- `holo::iconButton(IconKind, const Style& = Style(), bool enabled = true)` and `holo::button(IconKind, std::string_view label, ...)`.
- `holo::spinner(float size = 20.0f, const Style& customStyle = Style())`: Animated SDF circular loading arc.

---

## Extended Inputs, Scroll & Data Widgets

- **Text Editing Upgrade**: `textInput` now includes mouse-drag / `Shift+Arrow` selection with `selectionColor()`, `Ctrl+C/X/V` clipboard support, and `Ctrl+Z` / `Ctrl+Y` undo/redo stacks.
- `holo::passwordInput(placeholder, value, customStyle, enabled)`: Masked password input with built-in Eye/EyeOff toggle.
- `holo::textArea(placeholder, value, customStyle, enabled)`: Multi-line text input (`WhiteSpace::PreWrap`, `Enter` inserts `\n`).
- `holo::beginField(label, customStyle)` / `holo::endField(errorText, helperText)`: Form field wrapper with validation error/helper footer.
- `holo::virtualList(id, itemCount, itemHeight, renderCallback, customStyle)`: Viewport-windowed virtual scrolling for 100k+ items.
- `holo::beginTable(id, columns, state, customStyle)` / `beginTableRow` / `tableCell` / `beginTableCell` / `endTableCell` / `endTableRow` / `endTable`: Sticky sortable headers and draggable column resize handles.

---

## Overlays, Modals, Menus, Toasts & Drag/Drop

- `holo::pushOverlay()` / `holo::popOverlay()`: Escapes enclosing clips (`OverflowMode::Hidden` / `Scroll`) onto the top-level overlay layer.
- `holo::pushFocusScope(bool trapFocus)` / `holo::popFocusScope()` & `holo::arrowNavigate(...)`.
- `holo::tooltip(text, customStyle)`: Hover-delayed tooltip anchored to the preceding widget with viewport clamping.
- `holo::beginModal(id, open, customStyle)` / `endModal()` & `holo::beginDrawer(id, open, side, customStyle)` / `endDrawer()`: Backdrop dimming, outside-click & `Escape` dismissal, and `Tab` focus trapping.
- `holo::beginContextMenu(id, customStyle)` / `holo::menuItem(label, shortcut, enabled)` / `endContextMenu()`: Right-click context menus.
- `holo::toast(title, message, variant, durationSec)` & `holo::setToastPosition(ToastPosition)`.
- `holo::beginDragSource(type, data, ghostLabel)` / `holo::acceptDropTarget(type, outData)`.

---

## Custom Titlebar, App Controls & `UiDevMode` Tools

- `holo::beginTitleBar(title, preset, nativeHwnd, customStyle)` / `holo::endTitleBar()` / `holo::titleBar(...)`: Custom frameless titlebar supporting `TitleBarStylePreset::Windows` and `TitleBarStylePreset::MacOS` controls, OS window drag zones, and custom child widgets.
- `holo::select(label, selectedIndex, items, ...)` & `holo::combobox(label, selectedIndex, items, filterQuery, ...)`.
- `holo::tabs(id, activeIndex, labels, ...)` & `holo::segmentedControl(id, activeIndex, labels, ...)`.
- `holo::collapsingHeader(title, open, ...)`, `holo::progressBar(fraction, ...)`, `holo::badge(label, variant, ...)`, `holo::chip(label, removedOut, ...)`, `holo::avatar(texture, initials, size, online, ...)`, `holo::radio(label, selectedValue, optionValue, ...)`.
- `holo::numberInput(label, value, min, max, step, ...)` (stepper + scrub drag) and `holo::colorPicker(label, color, ...)`.
- `holo::commandPalette(id, open, query, items, ...)`: Fuzzy command search modal.
- `holo::beginSplitPane(id, splitRatio, vertical, ...)` / `holo::splitPaneNext()` / `holo::endSplitPane()`.
- **DevTools (`ctx.setUiDevMode(true)` required; no-op by default)**:
  - `holo::showInspector()`: Live hovered box-model overlay and metrics tooltip.
  - `holo::debugMetrics()`: Frame time, layout time, node/command/vertex/layer/atlas HUD.
  - `holo::devThemeEditor()`: Live theme preset switcher and variable editor.
