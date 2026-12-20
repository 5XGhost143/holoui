# HoloUI - AI Coding Context (`CONTEXT.md`)

> Single-file, high-density coding specification for AI assistants generating C++20 UI code with HoloUI or modifying this repository.

## 1. Library Overview & Build Targets

- **Language**: C++20 (`cxx_std_20`, `CXX_EXTENSIONS OFF`).
- **Include**: `#include "HoloUI.h"` (exposes the entire core API plus `VulkanBackend.h` / `D3D11Backend.h` when `HOLO_HAS_VULKAN` / `HOLO_HAS_D3D11` are defined).
- **CMake Targets**:
  - `holo::HoloUI`: Pure-core library (layout, style, typography, motion, draw list, SVG/image decoding, DevTools). Zero graphics API dependency.
  - `holo::HoloVulkan`: Optional Vulkan 1.1+ / 1.3 adapter (`Adapters/Vulkan/VulkanBackend.h`). Defines `HOLO_HAS_VULKAN`.
  - `holo::HoloD3D11`: Optional Direct3D 11 adapter on Windows (`Adapters/D3D11/D3D11Backend.h`). Defines `HOLO_HAS_D3D11`.
  - `holo::HoloBackends`: Interface target linking `HoloUI` plus all enabled adapters.
- **Shaders**: Single-source HLSL in `Source/Shader/UI.hlsl` & `Source/Shader/Effect.hlsl`, exposed at compile time via `holo::shader::uiHlslSource()` / `holo::shader::effectHlslSource()` for custom renderers.

---

## 2. Mandatory Frame Lifecycle & Scaling

Every UI frame executes on a `holo::Context` bound to the current thread (`ui.beginFrame(...)` automatically calls `makeCurrent()`):

```cpp
holo::Context ui;
ui.loadSystemDefaultFont(); // Required once for text rendering unless custom font loaded
ui.setScaleMode(holo::ScaleMode::DpiAware); // Optional: FixedLogical | DpiAware | ReferenceHeight | ReferenceFit

// Between frames (optional OS event forwarding):
ui.setMouseButton(holo::MouseButton::Right, rightDown);
ui.addScroll(wheelX, wheelY);
ui.setKey(holo::Key::Enter, isDown);
ui.setModifiers(shiftDown, ctrlDown, altDown);
ui.addTextInput(utf8Chars);

// Inside render loop:
ui.beginFrame(viewportWidth, viewportHeight, mouseX, mouseY, leftMouseDown, deltaSeconds);
    holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).flex(holo::Column));
        // Widgets go here
    holo::end();
ui.endFrame();

// Backend render:
// D3D11:  backend.render();
// Vulkan: backend.prepareFrame(cmd); ... inside render pass: backend.render(cmd);
```

### Coordinate & Scaling Rules
- `beginFrame(width, height, mouseX, mouseY, mouseDown, dt)` takes **framebuffer/window client coordinates in pixels** (or logical units if `FixedLogical` with `scale = 1.0f`).
- When using `ScaleMode::DpiAware`, `ReferenceHeight`, or `ReferenceFit`, HoloUI divides `beginFrame`'s input coordinates and viewport by `effectiveScale()` internally and scales `viewportSize` in `RenderPlan` back cleanly. Do **not** manually double-scale mouse coordinates or layout sizes when `ScaleMode` is active.
- `ui.viewportSize()` returns **logical** UI size; `ui.framebufferSize()` returns raw pixel size passed to `beginFrame()`.

---

## 3. Critical Rules & Common Pitfalls (Read First)

1. **Always balance containers**:
   - `holo::window`, `holo::box`, `holo::scrollArea` -> `holo::end()`
   - `holo::beginField` -> `holo::endField`
   - `holo::beginTable` -> `holo::beginTableRow` -> `holo::beginTableCell` / `holo::endTableCell` -> `holo::endTableRow` -> `holo::endTable()`
   - `holo::beginModal` (ONLY if returns `true`!) -> `holo::endModal()`
   - `holo::beginDrawer` (ONLY if returns `true`!) -> `holo::endDrawer()`
   - `holo::beginContextMenu` / `holo::beginMenuBar` / `holo::beginMenu` / `holo::beginSubMenu` -> matching `end*()` ONLY when `begin*()` returned `true`.
   - `holo::beginSplitPane` -> `holo::splitPaneNext()` -> `holo::endSplitPane()`
   - `holo::beginDockspace` -> `holo::beginDockPanel` (only if `true` -> `holo::endDockPanel()`) -> `holo::endDockspace()`
   - `holo::beginTitleBar` -> `holo::endTitleBar()`
   - `holo::beginTreeNode` -> ALWAYS call `holo::endTreeNode()` (returns `TreeNodeResult`, not `bool`, ALWAYS pushes/needs balancing if opened? Check `TreeNodeResult.expanded`: `if (res.expanded)` -> wait: in HoloUI `beginTreeNode` ALWAYS needs `endTreeNode()`, see Section 4!).
   - `holo::beginRichText` -> `holo::textSpan` / `holo::textLink` -> `holo::endRichText()`
   - `holo::beginSection` -> `holo::endSection()`
2. **Disambiguate IDs in loops & repeated labels**:
   - Widget IDs hash `parentScopeHash + visibleOrRawLabel + siblingCounter`.
   - Use `"DisplayLabel##UniqueId"` so the visible text excludes `##UniqueId` while the ID stays distinct, OR wrap iterations with `holo::pushId(indexOrKey)` / `holo::popId()`.
3. **Never allocate `Style` on every frame unnecessarily if avoidable, or chain cleanly**:
   - `holo::style()` returns an immutable value-like builder. Chaining returns modified copies.
   - Use `.width(holo::percent(100))` or `.width(120)` (numeric literals convert to `Length` in px).
   - Theme tokens use `holo::var("accent")`, `holo::var("surface")`, `holo::var("bg")`, etc.
4. **Overlays & Hit Occlusion**:
   - `beginModal`, `beginDrawer`, `beginContextMenu`, `select`, `combobox`, `datePicker`, `colorPicker`, `commandPalette`, `tooltip`, and `toast` automatically emit onto the root overlay layer above the main UI and block clicks/scroll/hover/focus on occluded background widgets (including custom title bars).
5. **`lastWidgetBounds()` / `tooltip()` / `beginContextMenu()`**:
   - Always place `holo::tooltip("...")` or `if (holo::beginContextMenu("..."))` immediately after the target widget (works for interactive widgets AND `holo::box(...) ... holo::end()`).
6. **Live Font Required**:
   - Call `ui.loadSystemDefaultFont()` or `ui.loadFontFromFile(...)` / `loadFontFromMemory(...)`; otherwise `text` measures 0 width unless an embedded font fallback applies.
7. **If editing the HoloUI repo itself**:
   - Follow `AGENTS.md`: **NO code comments** (`//`, `/* */`), **K&R braces**, 4-space indentation, `< 120` chars per line, build & test with `Scripts/build.ps1` and `Scripts/test.ps1` (or `.sh` on Linux).

---

## 4. Complete Widget API Cheat Sheet (namespace `holo`)

### Containers & Layout
- `void window(std::string_view title, const Style& s = Style());` + `void end();`
- `void box(const Style& s = Style());` + `void end();`
- `void scrollArea(const Style& s = Style());` + `void end();`
- `void beginSection(std::string_view title, const Style& s = Style());` + `void endSection();`
- `void beginField(std::string_view label, const Style& s = Style());` + `void endField(std::string_view errorText = {}, std::string_view helperText = {});`
- `void beginSplitPane(std::string_view id, float& splitRatio, bool vertical = false, const Style& s = Style());` -> `void splitPaneNext();` -> `void endSplitPane();`
- `void beginDockspace(std::string_view id, DockspaceState& state, const Style& s = Style());` / `bool beginDockPanel(std::string_view id, std::string_view title, bool* open = nullptr);` / `void endDockPanel();` / `void endDockspace();`

### Display, Media & Icons
- `void text(std::string_view content, const Style& s = Style());`
- `void beginRichText(const Style& s = Style());` / `void textSpan(std::string_view utf8, const Style& s = Style());` / `bool textLink(std::string_view label, const Style& s = Style());` / `void endRichText();`
- `void image(TextureId tex, const Vec2& size, const Style& s = Style());`
- `void image(std::string_view filePath, const Vec2& size = Vec2(), const Style& s = Style());`
- `CachedImageTexture loadImage(std::string_view filePath);`
- `CachedImageTexture loadImageFromMemory(std::string_view cacheKey, std::span<const uint8_t> bytes);`
- `void icon(IconKind kind, float size = 18.0f, const Style& s = Style());`
- `void svgIcon(std::string_view svgPathData, float size = 18.0f, bool filled = false, const Style& s = Style(), float viewBoxSize = 24.0f);`
- `void svgImage(std::string_view filePath, const Vec2& size = {24, 24}, const Style& s = Style());`
- `void svgImageFromMemory(std::string_view svgXml, const Vec2& size = {24, 24}, const Style& s = Style());`
- `void iconGlyph(std::string_view fontFamily, uint32_t codepoint, float size = 18.0f, const Style& s = Style());`
- `void separator(const Style& s = Style());`
- `void skeleton(const Style& s = Style());`
- `void progressBar(float fraction, const Style& s = Style());`
- `void spinner(float size = 20.0f, const Style& s = Style());`
- `void badge(std::string_view label, BadgeVariant variant = BadgeVariant::Neutral, const Style& s = Style());`
- `bool chip(std::string_view label, bool& removedOut, const Style& s = Style());`
- `void avatar(TextureId tex, std::string_view initials, float size = 36.0f, bool online = false, const Style& s = Style());`
- `void keyValueRow(std::string_view label, std::string_view value, const Style& s = Style());`

### Interactive Controls
- `bool button(std::string_view label, const Style& s = Style(), bool enabled = true);`
- `bool button(IconKind icon, std::string_view label, const Style& s = Style(), bool enabled = true);`
- `bool iconButton(IconKind kind, const Style& s = Style(), bool enabled = true);`
- `bool checkbox(std::string_view label, bool& checked, const Style& s = Style(), bool enabled = true);`
- `bool toggle(std::string_view label, bool& value, const Style& s = Style(), bool enabled = true);`
- `bool radio(std::string_view label, int& selectedValue, int optionValue, const Style& s = Style(), bool enabled = true);`
- `bool slider(std::string_view label, float& value, float min = 0.0f, float max = 1.0f, const Style& s = Style(), bool enabled = true);`
- `bool textInput(std::string_view placeholder, std::string& value, const Style& s = Style(), bool enabled = true);`
- `bool passwordInput(std::string_view placeholder, std::string& value, const Style& s = Style(), bool enabled = true);`
- `bool textArea(std::string_view placeholder, std::string& value, const Style& s = Style(), bool enabled = true);`
- `bool select(std::string_view label, int& selectedIndex, std::span<const std::string_view> items, const Style& s = Style(), bool enabled = true);`
- `bool combobox(std::string_view label, int& selectedIndex, std::span<const std::string_view> items, std::string& filterQuery, const Style& s = Style(), bool enabled = true);`
- `bool numberInput(std::string_view label, float& value, float min = -1e6f, float max = 1e6f, float step = 1.0f, const Style& s = Style(), bool enabled = true);`
- `bool vec2Input(std::string_view label, Vec2& value, float step = 0.1f, const Style& s = Style(), bool enabled = true);`
- `bool vec3Input(std::string_view label, float& x, float& y, float& z, float step = 0.1f, const Style& s = Style(), bool enabled = true);`
- `bool vec4Input(std::string_view label, float& x, float& y, float& z, float& w, float step = 0.1f, const Style& s = Style(), bool enabled = true);`
- `bool colorPicker(std::string_view label, Color& color, const Style& s = Style());`
- `bool calendar(std::string_view id, int& year, int& month, int& day, const Style& s = Style());`
- `bool datePicker(std::string_view label, int& year, int& month, int& day, const Style& s = Style());`

### Navigation, Collections & Trees
- `bool tabs(std::string_view id, int& activeIndex, std::span<const std::string_view> labels, const Style& s = Style());`
- `bool segmentedControl(std::string_view id, int& activeIndex, std::span<const std::string_view> labels, const Style& s = Style());`
- `bool collapsingHeader(std::string_view title, bool& open, const Style& s = Style());`
- `bool breadcrumbs(std::span<const std::string_view> items, int& clickedIndexOut, const Style& s = Style());`
- `bool pagination(std::string_view id, int& currentPage, int totalPages, const Style& s = Style());`
- `int stepper(std::string_view id, std::span<const std::string_view> steps, int activeStep, const Style& s = Style());`
- `void virtualList(std::string_view id, size_t itemCount, float itemHeight, const std::function<void(size_t index)>& renderItem, const Style& s = Style());`
- `void beginTable(std::string_view id, std::span<const TableColumn> cols, TableState& state, const Style& s = Style());` -> `beginTableRow`/`tableCell`/`beginTableCell`/`endTableCell`/`endTableRow`/`endTable()`
- `void virtualTable(std::string_view id, std::span<const TableColumn> cols, TableState& state, size_t rowCount, float rowHeight, const std::function<void(size_t row, bool selected)>& renderCells, const Style& s = Style());`
- `TreeNodeResult beginTreeNode(std::string_view label, TreeViewState& state, bool hasChildren = true, const Style& s = Style());` -> render children if `res.expanded`, **always** call `holo::endTreeNode();` afterward!

### Overlays, Menus, Drag-Drop & Window Chrome-Free TitleBar
- `void tooltip(std::string_view textValue, const Style& s = Style());`
- `bool beginModal(std::string_view id, bool& open, const Style& s = Style());` / `void endModal();`
- `bool confirmDialog(std::string_view id, bool& open, std::string_view title, std::string_view msg, std::string_view ok = "Confirm", std::string_view cancel = "Cancel");`
- `bool beginDrawer(std::string_view id, bool& open, DrawerSide side = DrawerSide::Right, const Style& s = Style());` / `void endDrawer();`
- `int commandPalette(std::string_view id, bool& open, std::string& query, std::span<const CommandItem> items, const Style& s = Style());`
- `bool beginContextMenu(std::string_view id, const Style& s = Style());` / `void endContextMenu();`
- `bool beginMenuBar(const Style& s = Style());` / `void endMenuBar();`
- `bool beginMenu(std::string_view label, bool enabled = true);` / `void endMenu();`
- `bool beginSubMenu(std::string_view label, bool enabled = true);` / `void endSubMenu();`
- `bool menuItem(std::string_view label, std::string_view shortcut = {}, bool enabled = true);`
- `bool menuItem(std::string_view label, std::string_view shortcut, bool* checked, bool enabled = true);`
- `void menuSeparator();`
- `void toast(std::string_view title, std::string_view msg = {}, ToastVariant var = ToastVariant::Info, float dur = 4.0f);`
  (+ `toastInfo`, `toastSuccess`, `toastWarning`, `toastError`, `setToastPosition`)
- `bool beginDragSource(std::string_view type, std::string_view data, std::string_view ghostLabel = {});`
- `bool acceptDropTarget(std::string_view type, std::string& outData);`
- `void beginTitleBar(std::string_view title, TitleBarStylePreset preset = TitleBarStylePreset::Windows, void* hwnd = nullptr, const Style& s = Style());` / `TitleBarActions endTitleBar();`
- `TitleBarActions titleBar(std::string_view title, void* hwnd = nullptr, TitleBarStylePreset preset = TitleBarStylePreset::Windows, const Style& s = Style());`

---

## 5. Styling Builder Cheat Sheet (`holo::style()`)

### Lengths (`holo::Length`)
- Literals (`12`, `16.5f`) = pixels (`px`).
- `Auto`, `px(v)`, `percent(v)`, `em(v)`, `rem(v)`, `vw(v)`, `vh(v)`, `cqw(v)`, `cqh(v)`, `cqi(v)`, `cqb(v)`
- Intrinsics: `minContent()`, `maxContent()`, `fitContent()`
- Math: `calc(a + b)`, `min(a, b)`, `max(a, b)`, `clamp(lo, pref, hi)`, operators `+`, `-`, `*`, `/`
- Variables: `var("gap")`, `var("padding")`, `var("radius")`

### Colors & Brushes
- Colors: `"#rrggbb"`, `"#rrggbbaa"`, `Color(r,g,b,a)`, `Color::fromHex(...)`, `Color::rgb/rgba/hsl/oklch(...)` (and free `rgb(r,g,b)`, `rgba(r,g,b,a)`, `hsl(h,s,l,a)`, `oklch(l,c,h,a)`), `colorMix(a,b,t)`, `withAlpha(c,a)`, `lightDark(light, dark)`, `var("accent")`, `pick(cond, t, f)`, `pickBrush(cond, t, f)`
- Theme vars: `"bg"`, `"surface"`, `"surface-elevated"`, `"text"`, `"text-muted"`, `"border"`, `"accent"`, `"accent-hover"`, `"danger"`, `"success"`, `"warning"`, `"info"`, `"radius"`, `"gap"`, `"padding"`
- Custom themes: `registerTheme(name, ThemePreset{base}.color(...).length(...))`, `setTheme(name)`, `unregisterTheme(name)`, `hasTheme(name)`, `activeCustomTheme()`, `customThemeNames()` (on `Context`, `StyleStore`, and `holo::*`; resolution: `setVar` overrides -> active custom theme -> base `Theme`).
- Gradients (`Brush`): `linearGradient(...)`, `radialGradient(...)`, `conicGradient(...)`, `repeatingLinearGradient(...)`, `repeatingRadialGradient(...)`

### Chainable `Style` Methods
- **Sizing**: `.width()`, `.height()`, `.size(u | w,h)`, `.minWidth()`, `.maxWidth()`, `.minHeight()`, `.maxHeight()`, `.boxSizing(BorderBox|ContentBox)`, `.zoom(factor)`, `.aspectRatio(r)`, `.objectFit(Fill|Contain|Cover)`
- **Spacing**: `.padding(u | v,h | t,r,b,l)`, `.paddingTop/Right/Bottom/Left()`, `.paddingInline()`, `.paddingBlock()`, `.margin(u | v,h | t,r,b,l)`, `.marginTop/Right/Bottom/Left()`, `.marginInline()`, `.marginBlock()`
- **Borders & Rings**: `.border(w, col)`, `.borderWidth(w)`, `.borderColor(c)`, `.borderStyle(Solid|Dashed|Dotted|Double)`, `.borderTop/Right/Bottom/Left(...)`, `.outline(w, col)`, `.outlineOffset(o)`, `.ring(w, col, offset=2)`, `.insetRing(w, col)`
- **Surfaces**: `.background(brush)`, `.backgroundImage(texOrPath, fit, tint)`, `.nineSlice(tex, inset...)`, `.color(c)`, `.accentColor(c)`, `.caretColor(c)`, `.selectionColor(c)`, `.opacity(0..1)`, `.radius(u | tl,tr,br,bl)`, `.radiusTop/Bottom/Left/Right()`, `.radiusTopLeft/TopRight/BottomRight/BottomLeft()`, `.roundedFull()`, `.squircle(true)`, `.clipPath(Circle|Ellipse|Inset)`, `.clipCircle()`, `.maskFade(topPx, bottomPx=0)`
- **Shadows**: `.shadow(x,y,blur,col,spread=0)`, `.shadow(InsetTag, ...)`, `.shadowLayer(...)`, `.textShadow(x,y,blur,col)`
- **Filters & Blend**: `.backdropBlur(r)`, `.blur(r)`, `.brightness(f)`, `.grayscale(a)`, `.saturate(f)`, `.contrast(f)`, `.hueRotate(deg)`, `.sepia(a)`, `.invert(a)`, `.blendMode(Normal|Multiply|Screen|Overlay)`
- **Flex**: `.flex(Row|Column|RowReverse|ColumnReverse)`, `.flexDirection()`, `.gap()`, `.rowGap()`, `.columnGap()`, `.justify(Start|Center|End|SpaceBetween|SpaceAround|SpaceEvenly)`, `.align(Stretch|Start|Center|End|Baseline)`, `.alignSelf()`, `.justifySelf()`, `.placeSelf()`, `.placeItems()`, `.placeContent()`, `.grow()`, `.shrink()`, `.flexBasis()`, `.flexAuto()`, `.flexNone()`, `.order()`, `.wrap(bool)`, `.divide(w, col)`
- **Grid**: `.grid(repeat(cols, fr(1)))`, `.grid(Subgrid)`, `.gridRows(...)`, `.gridGap()`, `.gridAutoFlowDense(true)`, `.column(start, end)`, `.row(start, end)`, `.colSpan(n)`, `.rowSpan(n)`
- **Positioning**: `.position(Relative|Absolute|Sticky)`, `.sticky()`, `.centerInParent()`, `.anchorInParent(yAlign, xAlign)`, `.top()`, `.right()`, `.bottom()`, `.left()`, `.inset()`, `.insetInline()`, `.insetBlock()`, `.zIndex()`, `.anchorName("name")`, `.positionAnchor("name")`, `.positionArea(yAlign, xAlign)`, `.visible(bool)`, `.visibility(Visible|Hidden)`, `.windowDragRegion(bool)`
- **Scroll & Interaction**: `.overflow(Visible|Hidden|Scroll)`, `.overflowX()`, `.overflowY()`, `.smoothScroll(bool)`, `.scrollSnap(None|X|Y|Both)`, `.scrollSnapAlign()`, `.scrollMargin()`, `.scrollPadding()`, `.overscrollContain(bool)`, `.scrollbarWidth(px)`, `.scrollbarColor(c)`, `.scrollbarGutterStable(bool)`, `.cursor(Default|Pointer|Text|Grab|NotAllowed)`, `.pointerEvents(bool)`, `.userSelect(bool)`
- **Typography**: `.font(family)`, `.fontSize()`, `.fontWeight(w)`, `.fontStyle(Italic)`, `.lineHeight(mult)`, `.letterSpacing()`, `.wordSpacing()`, `.textIndent()`, `.textAlign()`, `.textDecoration(Underline|LineThrough)`, `.textDecorationColor(c)`, `.textDecorationStyle(Solid|Dashed|Dotted|Wavy)`, `.underlineOffset()`, `.decorationThickness()`, `.textBoxTrim(bool)`, `.textTransform(Uppercase|Lowercase|Capitalize)`, `.tabularNums(bool)`, `.ligatures(bool)`, `.kerning(bool)`, `.whiteSpace(Normal|Nowrap|Pre|PreWrap)`, `.textGradient(brush)`, `.ellipsis(bool)`, `.lineClamp(n)`, `.textBalance(bool)`, `.textWrap(bool)`
- **States & Rules**: `.hover(s)`, `.active(s)`, `.focus(s)`, `.focusVisible(s)`, `.disabled(s)`, `.checked(s)`, `.startingStyle(s)`, `.ifTrue(cond, s)`, `.ifTrue(cond, t, f)`, `.when(cond, s)`, `.child(WidgetType, s)`
  - `cond`: `hasFocusedChild`, `hasHoveredChild`, `hasActiveChild`, `reducedMotion`, `widthBelow(px)`, `widthAbove(px)`, `heightBelow(px)`, `heightAbove(px)`, `notWhen(cond)`
- **Motion & Transforms**: `.translate(dx, dy)`, `.translateX(dx)`, `.translateY(dy)`, `.scale(f | x,y)`, `.scaleX(f)`, `.scaleY(f)`, `.rotate(deg)`, `.rotateX(deg)`, `.rotateY(deg)`, `.skew(dx, dy)`, `.perspective(px)`, `.origin(align)`, `.transition(prop?, dur, curve)`, `.transitionDelay(s)`, `.stagger(s)`, `.layoutTransition(dur, curve)`, `.viewTransition("name")`, `.animation(keyframes, dur, iters, curve)`, `.animationDelay(s)`, `.animationDirection(Normal|Reverse|Alternate|AlternateReverse)`, `.animationFillMode(None|Forwards|Backwards|Both)`, `.scrollDriven(keyframes, range)`

---

## 6. Window Frame, Dialogs, DevTools & Live Debug API

### Custom Window Frame & TitleBar
- `ui.bindNativeWindow(hwnd, true)` + `ui.setTitleBarVisible(false)` removes native OS frame (cross-platform via `WindowCallbacks` / Win32 hook).
- `ui.setWindowAppearance(WindowBackdrop::Mica | Acrylic | Tabbed | Blur | None, darkTitleBar, roundedCorners)`.
- Use `holo::beginTitleBar(...)` ... `holo::endTitleBar()` inside your UI, mark draggable areas with `.windowDragRegion(true)`, and route `WM_NCHITTEST` via `ui.hitTestWindowFrame(x, y)`.
- For fully custom minimize/maximize/close buttons instead of the fixed `Windows`/`MacOS` titlebar presets, place your own buttons inside a `.windowDragRegion(true)` `box(...)` and call `holo::minimizeWindow()`, `holo::toggleMaximizeWindow()`, `holo::closeWindow()`, or `holo::startWindowDrag()`. Windows 11 hover Snap Layouts additionally require `ui.registerWindowFrameRect(WindowHitZone::MaximizeButton, bounds)`.

### DevTools & AI Live Debugger (requires `ui.setUiDevMode(true)` to draw DevTools)
- In-app UI widgets: `holo::devDebuggerOverlay()`, `holo::showInspector()`, `holo::debugMetrics()`, `holo::devThemeEditor()`.
- Programmatic JSON: `ui.exportDebugSnapshotJson()`, `ui.exportDebugDiffJson(session)`, `ui.detectDebugAnomalies()`.
- Anomaly codes: `SCALE_MISMATCH`, `ZERO_SIZE`, `OUT_OF_VIEWPORT`, `OVERFLOW_CLIPPED`, `SIBLING_OVERLAP`.
- Live HTTP Server (`ui.enableLiveDebugger(9229, ".holo_debug")`):
  - Writes `.holo_debug/snapshot.json` and `.holo_debug/diff.json` when UI changes.
  - Endpoints: `GET /health`, `GET /snapshot.json`, `GET /diff.json`, `GET /anomalies.json`, `GET /frame.ppm`, `POST /command`.
  - `POST /command` JSON actions: `inspect` (`nodeKey`), `setScale` (`scale`), `setScaleMode` (`mode`), `setResolution` (`width`, `height`), `setVar` (`name`, `value`), `setTheme` (`theme`), `showOverlay` (`open`), `showIssues` (`enabled`), `scroll` (`dy`).
