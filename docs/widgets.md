# Widgets Reference

All widgets live in namespace `holo` and are declared in `Source/Widgets/Widgets.h` (included by `HoloUI.h`). HoloUI uses an immediate-mode API backed by retained layout/scroll/text/popup state keyed by deterministic widget hashes.

---

## General Widget Conventions

- **ID Disambiguation**: Widget IDs combine the enclosing container scope, the widget label/ID string, and an intra-container counter. If two sibling widgets share a label (or live inside a loop), append `##uniqueKey` (the suffix after `##` is hidden when rendered) or bracket each iteration with `holo::pushId(...)` / `holo::popId()`.
- **Container Pairing**: Every `begin*` container call that opens a scope must be closed with its matching `end*()` call. Conditional containers (`beginModal`, `beginDrawer`, `beginContextMenu`, `beginMenuBar`, `beginMenu`, `beginSubMenu`, `beginDockPanel`) return `bool` — call their matching `end*()` **only** when they return `true`. `beginTreeNode` returns `TreeNodeResult` and always expects `endTreeNode()`.
- **Theme-Aware Defaults**: All built-in widgets read palette tokens (`var("surface")`, `var("surface-elevated")`, `var("text")`, `var("accent")`, `var("border")`, `var("radius")`, etc.) and merge any `customStyle` passed by the caller on top.

---

## 1. Layout & Container Widgets

### `window` / `box` / `scrollArea` / `end`
```cpp
void window(std::string_view title, const Style& customStyle = Style());
void box(const Style& customStyle = Style());
void scrollArea(const Style& customStyle = Style());
void end();
```
- `window`: Elevated rounded panel (`Column`, `gap(12)`, `padding(20)`, shadow) with optional bold title text (`title` may be `""` or `"##hidden"`). Close with `end()`.
- `box`: Generic layout container (`Flex` or `Grid` depending on `customStyle`). Close with `end()`.
- `scrollArea`: Column container with `.overflow(Scroll)` and built-in interactive scrollbar track/thumb & smooth wheel handling. Close with `end()`.

### `beginSection` / `endSection`
```cpp
void beginSection(std::string_view title, const Style& customStyle = Style());
void endSection();
```
Grouped visual section with header title and column body.

### `beginField` / `endField`
```cpp
void beginField(std::string_view label, const Style& customStyle = Style());
void endField(
    std::string_view errorText = std::string_view(),
    std::string_view helperText = std::string_view());
```
Wraps an input widget with a label on top and optional red error message or muted helper text underneath.

```cpp
holo::beginField("API Key");
holo::passwordInput("sk-...", apiKey);
holo::endField(apiKey.empty() ? "Required" : "", "Stored locally only");
```

### `beginSplitPane` / `splitPaneNext` / `endSplitPane`
```cpp
void beginSplitPane(
    std::string_view id,
    float& splitRatio,
    bool vertical = false,
    const Style& customStyle = Style());
void splitPaneNext();
void endSplitPane();
```
Interactive draggable two-pane splitter clamping `splitRatio` cleanly between panes (`vertical = false` splits horizontally side-by-side, `vertical = true` stacks top/bottom).

```cpp
static float ratio = 0.32f;
holo::beginSplitPane("InspectorSplit", ratio, false, holo::style().width(holo::percent(100)).height(500));
    holo::box(); holo::text("Left Hierarchy"); holo::end();
holo::splitPaneNext();
    holo::box(); holo::text("Right Viewport"); holo::end();
holo::endSplitPane();
```

### `beginDockspace` / `beginDockPanel` / `endDockPanel` / `endDockspace`
```cpp
void beginDockspace(std::string_view id, DockspaceState& state, const Style& customStyle = Style());
void endDockspace();
bool beginDockPanel(std::string_view id, std::string_view title, bool* open = nullptr);
void endDockPanel();
```
Full editor-grade docking tree supporting nested splits, tab reordering, drag-to-split drop zones (`Center`, `Left`, `Right`, `Top`, `Bottom`), closeable tabs, and layout persistence via `DockspaceState::serializeLayout()` / `deserializeLayout()`.

---

## 2. Text, Media & Feedback Indicators

### `text` & Rich Text
```cpp
void text(std::string_view content, const Style& customStyle = Style());
void beginRichText(const Style& customStyle = Style());
void textSpan(std::string_view utf8Text, const Style& spanStyle = Style());
bool textLink(std::string_view label, const Style& customStyle = Style());
void endRichText();
```
`text` renders wrapped or single-line UTF-8 text (`userSelect(true)` enables drag selection & copy). `beginRichText` flows inline spans and clickable links (`textLink` returns `true` when clicked) across wrapped lines.

### `image` & Asset Loading
```cpp
void image(TextureId textureId, const Vec2& size, const Style& customStyle = Style());
void image(std::string_view filePath, const Vec2& size = Vec2(), const Style& customStyle = Style());
CachedImageTexture loadImage(std::string_view filePath);
CachedImageTexture loadImageFromMemory(std::string_view cacheKey, std::span<const uint8_t> encodedBytes);
```
Supports PNG, JPEG, BMP, and TGA via the built-in `ImageLoader` when `TextureCallbacks` are wired on `Context` (wired automatically by `D3D11Backend` and `VulkanBackend`). Path-based `image(filePath)` auto-caches GPU textures and uses intrinsic pixel dimensions if `size` is `{0, 0}`. Supports `objectFit(Contain | Cover | Fill)` and rounded corners.

### Icons & SVGs
```cpp
void icon(IconKind kind, float size = 18.0f, const Style& customStyle = Style());
void svgIcon(
    std::string_view svgPathData,
    float size = 18.0f,
    bool filled = false,
    const Style& customStyle = Style(),
    float viewBoxSize = 24.0f);
void svgImage(std::string_view filePath, const Vec2& size = Vec2(24.0f, 24.0f), const Style& customStyle = Style());
void svgImageFromMemory(std::string_view svgXml, const Vec2& size = Vec2(24.0f, 24.0f), const Style& customStyle = Style());
void iconGlyph(std::string_view fontFamily, uint32_t codepoint, float size = 18.0f, const Style& customStyle = Style());
```
Renders any of the 45+ built-in `IconKind` icons (`Close`, `Minimize`, `Maximize`, `Restore`, `Search`, `Settings`, `Eye`, `Trash`, `Download`, `Upload`, `Command`, etc.), raw SVG path data (`M...`), full SVG XML files/strings (`svgImage`/`svgImageFromMemory` with fill/stroke parsing), or icon font codepoints.

### Status, Badges, Avatars & Dividers
```cpp
void separator(const Style& customStyle = Style());
void skeleton(const Style& customStyle = Style());
void progressBar(float fraction, const Style& customStyle = Style());
void spinner(float size = 20.0f, const Style& customStyle = Style());
void badge(std::string_view label, BadgeVariant variant = BadgeVariant::Neutral, const Style& customStyle = Style());
bool chip(std::string_view label, bool& removedOut, const Style& customStyle = Style());
void avatar(TextureId texture, std::string_view initials, float size = 36.0f, bool online = false, const Style& customStyle = Style());
void keyValueRow(std::string_view label, std::string_view value, const Style& customStyle = Style());
```
- `badge` variants: `Neutral`, `Accent`, `Success`, `Warning`, `Danger`, `Outline`.
- `chip`: Returns `true` when the chip body is clicked; sets `removedOut = true` when its close (`X`) button is clicked.

---

## 3. Buttons, Toggles & Form Inputs

### Buttons
```cpp
bool button(std::string_view label, const Style& customStyle = Style(), bool enabled = true);
bool button(IconKind iconKind, std::string_view label, const Style& customStyle = Style(), bool enabled = true);
bool iconButton(IconKind kind, const Style& customStyle = Style(), bool enabled = true);
```
All button variants respond to pointer clicks and `Enter`/`Space` when keyboard-focused.

### Boolean & Choice Controls
```cpp
bool checkbox(std::string_view label, bool& checked, const Style& customStyle = Style(), bool enabled = true);
bool toggle(std::string_view label, bool& value, const Style& customStyle = Style(), bool enabled = true);
bool radio(std::string_view label, int& selectedValue, int optionValue, const Style& customStyle = Style(), bool enabled = true);
```
Returns `true` on frames where the value changed.

### Sliders & Numeric Inputs
```cpp
bool slider(std::string_view label, float& value, float minValue = 0.0f, float maxValue = 1.0f, const Style& customStyle = Style(), bool enabled = true);
bool numberInput(std::string_view label, float& value, float minValue = -1e6f, float maxValue = 1e6f, float step = 1.0f, const Style& customStyle = Style(), bool enabled = true);
bool vec2Input(std::string_view label, Vec2& value, float step = 0.1f, const Style& customStyle = Style(), bool enabled = true);
bool vec3Input(std::string_view label, float& x, float& y, float& z, float step = 0.1f, const Style& customStyle = Style(), bool enabled = true);
bool vec4Input(std::string_view label, float& x, float& y, float& z, float& w, float step = 0.1f, const Style& customStyle = Style(), bool enabled = true);
```
`numberInput` and `vec*Input` support horizontal drag-scrubbing as well as double-click / click direct numeric text entry.

### Text Editors
```cpp
bool textInput(std::string_view placeholder, std::string& value, const Style& customStyle = Style(), bool enabled = true);
bool passwordInput(std::string_view placeholder, std::string& value, const Style& customStyle = Style(), bool enabled = true);
bool textArea(std::string_view placeholder, std::string& value, const Style& customStyle = Style(), bool enabled = true);
```
Features supported across text widgets:
- UTF-8 aware caret movement (`Left`/`Right`/`Home`/`End`, `Ctrl+Left`/`Ctrl+Right` word jump, `Shift` selection, double-click word select)
- Multi-line `Up`/`Down` caret navigation & newline (`Enter`) in `textArea`
- Undo/redo (`Ctrl+Z`, `Ctrl+Y`), clipboard (`Ctrl+C`, `Ctrl+X`, `Ctrl+V`), `Ctrl+A`
- Horizontal/vertical scroll following the caret + IME preedit underline
- `passwordInput` includes a masked bullet view and clickable eye toggle icon.

### Dropdowns & Pickers
```cpp
bool select(std::string_view label, int& selectedIndex, std::span<const std::string_view> items, const Style& customStyle = Style(), bool enabled = true);
bool combobox(std::string_view label, int& selectedIndex, std::span<const std::string_view> items, std::string& filterQuery, const Style& customStyle = Style(), bool enabled = true);
bool colorPicker(std::string_view label, Color& color, const Style& customStyle = Style());
bool calendar(std::string_view id, int& year, int& month, int& day, const Style& customStyle = Style());
bool datePicker(std::string_view label, int& year, int& month, int& day, const Style& customStyle = Style());
```
- `select` & `combobox`: Open overlay menu with `Enter`/`Space`/click, navigate filtered items with `Up`/`Down`, scroll long menus via mouse wheel with browser-style edge bounce, and stay open cleanly above parent modals.
- `colorPicker`: Popup with HSV SV square, Hue slider, Alpha slider, and Hex input.

---

## 4. Navigation, Virtual Collections, Tables & Trees

### Navigation
```cpp
bool tabs(std::string_view id, int& activeIndex, std::span<const std::string_view> labels, const Style& customStyle = Style());
bool segmentedControl(std::string_view id, int& activeIndex, std::span<const std::string_view> labels, const Style& customStyle = Style());
bool collapsingHeader(std::string_view title, bool& open, const Style& customStyle = Style());
bool breadcrumbs(std::span<const std::string_view> items, int& clickedIndexOut, const Style& customStyle = Style());
bool pagination(std::string_view id, int& currentPage, int totalPages, const Style& customStyle = Style());
int stepper(std::string_view id, std::span<const std::string_view> steps, int activeStep, const Style& customStyle = Style());
```

### Virtual List (100k+ Items at Constant Frame Cost)
```cpp
void virtualList(
    std::string_view id,
    size_t itemCount,
    float itemHeight,
    const std::function<void(size_t index)>& renderItem,
    const Style& customStyle = Style());
```
Computes total height (`itemCount * itemHeight`) inside an ID-scoped scroll container and invokes `renderItem(i)` only for rows intersecting the visible scroll viewport (plus 1-row overscan).

### Data Tables & Virtual Table
```cpp
void beginTable(std::string_view id, std::span<const TableColumn> columns, TableState& state, const Style& customStyle = Style());
void beginTableRow(const Style& customStyle = Style());
void tableCell(std::string_view content, float width = 0.0f, const Style& customStyle = Style());
void beginTableCell(float width = 0.0f, const Style& customStyle = Style());
void endTableCell();
void endTableRow();
void endTable();

void virtualTable(
    std::string_view id,
    std::span<const TableColumn> columns,
    TableState& state,
    size_t rowCount,
    float rowHeight,
    const std::function<void(size_t rowIndex, bool selected)>& renderRowCells,
    const Style& customStyle = Style());
```
Supports sortable column headers, interactive column-divider resizing, single/Ctrl/Shift multi-row selection (`TableState::isRowSelected` / `selectRow`), and `Up`/`Down`/`Home`/`End` keyboard navigation when focused.

### Tree View (`beginTreeNode` / `endTreeNode`)
```cpp
TreeNodeResult beginTreeNode(
    std::string_view label,
    TreeViewState& state,
    bool hasChildren = true,
    const Style& customStyle = Style());
void endTreeNode();
```
Supports expand/collapse chevron toggle, selection (`Ctrl` multi-select), built-in drag-and-drop reparenting (`droppedInside` / `droppedPayload`), and automatic depth indentation. **Always** pair `beginTreeNode()` with `endTreeNode()` regardless of `result.expanded`:

```cpp
const holo::TreeNodeResult node = holo::beginTreeNode("Assets", treeState);
if (node.expanded) {
    const holo::TreeNodeResult leaf = holo::beginTreeNode("Hero.png", treeState, false);
    holo::endTreeNode();
}
holo::endTreeNode();
```

---

## 5. Overlays, Menus, Toasts, Drag-Drop & Custom Titlebars

### Tooltips
```cpp
void tooltip(std::string_view textValue, const Style& customStyle = Style());
```
Place immediately after any widget (or `box(...) ... end()`). Displays an animated floating hint after a `0.35s` hover delay without blocking pointer events.

### Modals, Confirm Dialogs & Drawers
```cpp
bool beginModal(std::string_view id, bool& open, const Style& customStyle = Style());
void endModal();
bool confirmDialog(std::string_view id, bool& open, std::string_view title, std::string_view message, std::string_view confirmLabel = "Confirm", std::string_view cancelLabel = "Cancel");
bool beginDrawer(std::string_view id, bool& open, DrawerSide side = DrawerSide::Right, const Style& customStyle = Style());
void endDrawer();
```
- Creates an elevated backdrop overlay (`pushOverlay()`), traps Tab/keyboard focus (`pushFocusScope(true)`), closes on `Escape` or unobstructed backdrop click, and prevents background hover/scroll/clicks.

### Context Menus, Menu Bars & Sub-Menus
```cpp
bool beginContextMenu(std::string_view id, const Style& customStyle = Style());
void endContextMenu();
bool beginMenuBar(const Style& customStyle = Style());
void endMenuBar();
bool beginMenu(std::string_view label, bool enabled = true);
void endMenu();
bool beginSubMenu(std::string_view label, bool enabled = true);
void endSubMenu();
bool menuItem(std::string_view label, std::string_view shortcutText = std::string_view(), bool enabled = true);
bool menuItem(std::string_view label, std::string_view shortcutText, bool* checked, bool enabled = true);
void menuSeparator();
```
- `beginContextMenu` opens on right-click over the immediately preceding widget bounds (`lastWidgetBounds()`) when unobstructed.
- `menuItem` returns `true` when clicked and automatically closes active menus.

### Command Palette (`Ctrl+K` Launcher)
```cpp
int commandPalette(
    std::string_view id,
    bool& open,
    std::string& query,
    std::span<const CommandItem> items,
    const Style& customStyle = Style());
```
Fuzzy/substring filtered command modal with keyboard `Up`/`Down`/`Enter`/`Escape` navigation; returns chosen item index (`-1` when none triggered).

### Toasts
```cpp
void toast(std::string_view title, std::string_view message = {}, ToastVariant variant = ToastVariant::Info, float durationSeconds = 4.0f);
void toastInfo(std::string_view title, std::string_view message = {}, float durationSeconds = 4.0f);
void toastSuccess(std::string_view title, std::string_view message = {}, float durationSeconds = 4.0f);
void toastWarning(std::string_view title, std::string_view message = {}, float durationSeconds = 4.0f);
void toastError(std::string_view title, std::string_view message = {}, float durationSeconds = 4.0f);
void setToastPosition(ToastPosition position);
```
Toasts auto-expire after `durationSeconds` or immediately when their close (`X`) button is clicked.

### Drag & Drop
```cpp
bool beginDragSource(std::string_view type, std::string_view data, std::string_view ghostLabel = std::string_view());
bool acceptDropTarget(std::string_view type, std::string& outData);
```
Call directly after the source or target widget. Shows an elevated floating drag ghost automatically while dragging.

### Custom TitleBar
```cpp
void beginTitleBar(
    std::string_view title,
    TitleBarStylePreset preset = TitleBarStylePreset::Windows,
    void* nativeWindowHandle = nullptr,
    const Style& customStyle = Style());
TitleBarActions endTitleBar();

TitleBarActions titleBar(
    std::string_view title,
    void* nativeWindowHandle = nullptr,
    TitleBarStylePreset preset = TitleBarStylePreset::Windows,
    const Style& customStyle = Style());
```
Builds a draggable window title bar with centered Windows minimize/maximize/close icons (or macOS traffic lights), wiring OS callbacks and `WindowHitZone` regions automatically. Insert custom controls (search inputs, tabs, badges) between `beginTitleBar(...)` and `endTitleBar()`.

```cpp
holo::beginTitleBar("Ember Studio", holo::TitleBarStylePreset::Windows, hwnd);
    holo::badge("v2.0", holo::BadgeVariant::Accent);
const holo::TitleBarActions actions = holo::endTitleBar();
```

The built-in `Windows` and `MacOS` presets use fixed control styling. To build fully custom minimize, maximize, and close buttons, use a `box(...)` with `.windowDragRegion(true)` and call the free window helpers (`holo::minimizeWindow()`, `holo::toggleMaximizeWindow()`, `holo::closeWindow()`, `holo::startWindowDrag()`):

```cpp
holo::box(holo::style()
    .width(holo::percent(100))
    .height(40)
    .padding(0, 12)
    .flex(holo::Row)
    .align(holo::Center)
    .justify(holo::SpaceBetween)
    .windowDragRegion(true));
    holo::text("Ember Studio", holo::style().pointerEvents(false));
    holo::box(holo::style().flex(holo::Row).gap(6).align(holo::Center));
        if (holo::button("-", minStyle)) {
            holo::minimizeWindow();
        }
        if (holo::button("[]", maxStyle)) {
            holo::toggleMaximizeWindow();
        }
        if (holo::button("x", closeStyle)) {
            holo::closeWindow();
        }
    holo::end();
holo::end();
```

On Windows 11, native Snap Layouts on hover require `Context::registerWindowFrameRect(WindowHitZone::MaximizeButton, bounds)` (there is no `.windowHitZone(...)` style builder yet for standalone `button` / `iconButton` widgets).
