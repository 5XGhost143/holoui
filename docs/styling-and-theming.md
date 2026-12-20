# Styling, Units & Theming

HoloUI uses an immutable, chainable C++ style builder (`holo::style()`) modeled closely on modern CSS, Tailwind utilities, and CSS variables, backed by theme-aware tokens and dynamic conditional resolution.

---

## 1. Style Builder Basics

Call `holo::style()` to create an empty style and chain any combination of setters:

```cpp
const auto cardStyle = holo::style()
    .width(340)
    .padding(16, 20)
    .gap(12)
    .background(holo::var("surface"))
    .border(1, holo::var("border"))
    .radius(14)
    .shadow(0.0f, 12.0f, 28.0f, holo::rgba(0, 0, 0, 0.35f))
    .hover(holo::style().borderColor(holo::var("accent")).scale(1.01f))
    .transition(0.18f, holo::EaseOut);
```

- `mergedWith(const Style& overrideStyle)`: Returns a new `Style` where set fields from `overrideStyle` override base fields.
- `applyOverridesFrom(const Style& overrideStyle)`: Mutates in place.
- `StyleVariants<Key>`: Helper map for variant-based component styles (`base(...)`, `add(key, style)`, `resolve(key, override)`).

---

## 2. Lengths, Expressions & Intrinsic Keywords

`holo::Length` accepts raw integers/floats (resolved as `px`), viewport units, container units, font-relative units, variables, intrinsic content keywords, and arithmetic expressions.

| Constructor / Unit | Meaning |
| --- | --- |
| `16` / `16.0f` / `px(16)` | Fixed logical pixels |
| `Auto` | Automatic size / offset |
| `percent(50)` | Percentage of parent content box (`%`, or parent border box for `Absolute` children) |
| `em(1.5f)` | Relative to the current element's computed `fontSize` |
| `rem(1.25f)` | Relative to `Context::rootFontSize()` (default `16.0f`) |
| `vw(50)` / `vh(50)` | Percentage of logical viewport width / height |
| `cqw(50)` / `cqh(50)` | Percentage of enclosing container width / height |
| `cqi(50)` / `cqb(50)` | Inline / block container percentage |
| `minContent()` / `maxContent()` / `fitContent()` | Intrinsic content sizing keywords |
| `var("gap")` | Evaluates a `Length` variable from `StyleStore` |

### Expressions (`calc`, `min`, `max`, `clamp`)
```cpp
holo::style()
    .width(holo::clamp(holo::px(240), holo::percent(50), holo::px(640)))
    .height(holo::calc(holo::vh(100) - holo::px(48)))
    .padding(holo::min(holo::vw(4), holo::px(32)));
```

---

## 3. Colors, Gradients (`Brush`) & Adaptive Tokens

### Colors (`Color` & `ColorSpec`)
Where `ColorSpec` is accepted, you can pass hex literals, `Color` values, computed color spaces, variable references, or theme pairs:
- Hex literals: `"#ff6a00"`, `"#ff6a00cc"`, `"transparent"`
- Constructors: `Color(r, g, b, a)`, `rgb(255, 120, 0)`, `rgba(255, 120, 0, 0.5f)`
- Color spaces: `hsl(24.0f, 95.0f, 52.0f, 1.0f)`, `oklch(0.72f, 0.19f, 45.0f, 1.0f)`
- Operations: `colorMix(first, second, 0.5f)`, `withAlpha(colorSpec, 0.35f)`
- Adaptive / variables: `lightDark("#111827", "#f8fafc")`, `var("accent")`
- Conditional selection: `pick(condition, whenTrue, whenFalse)` (for mixing `Color`, hex, `lightDark(...)`, `withAlpha(...)`, and `var(...)` without ternary type mismatches) and `pickBrush(condition, whenTrue, whenFalse)` (for gradients vs. colors)

### Gradients (`Brush` & `BrushSpec`)
Multi-stop linear, radial, and conic gradients are evaluated per-pixel on the GPU:
- `linearGradient(angleDegrees, startColor, endColor)`
- `linearGradient(angleDegrees, startColor, midColor, endColor, midStop = 0.5f)`
- `linearGradient(angleDegrees, { {col0, 0.0f}, {col1, 0.4f}, {col2, 1.0f} })`
- `radialGradient(centerColor, edgeColor)` / `radialGradient(stops)`
- `conicGradient(startAngleDegrees, startColor, endColor)` / `conicGradient(stops)`
- `repeatingLinearGradient(angle, c1, c2, periodFraction)` / `repeatingRadialGradient(...)`

---

## 4. Complete `Style` Property Reference

### Sizing & Box Model
- `.width(len)`, `.height(len)`, `.size(uniform)` / `.size(w, h)`, `.minWidth(len)`, `.maxWidth(len)`, `.minHeight(len)`, `.maxHeight(len)`
- `.boxSizing(BoxSizing::BorderBox | BoxSizing::ContentBox)` — defaults to `BorderBox`; `ContentBox` adds padding & borders outside the specified width/height
- `.zoom(factor)` — scales resolved box sizes, padding, margin, borders, radii, gaps, and font size
- `.aspectRatio(ratio)` — enforces proportional sizing when one axis is auto
- `.objectFit(ObjectFit::Fill | ObjectFit::Contain | ObjectFit::Cover)`
- `.padding(all)` / `.padding(v, h)` / `.padding(t, r, b, l)` / `.paddingTop/Right/Bottom/Left(len)` / `.paddingInline(h)` / `.paddingBlock(v)`
- `.margin(all)` / `.margin(v, h)` / `.margin(t, r, b, l)` / `.marginTop/Right/Bottom/Left(len)` / `.marginInline(h)` / `.marginBlock(v)`

### Borders, Outlines & Rings
- `.border(width, colorSpec)` / `.borderWidth(w)` / `.borderColor(c)`
- `.borderStyle(Solid | Dashed | Dotted | Double)`
- Per-side widths & colors: `.borderTop(...)`, `.borderRight(...)`, `.borderBottom(...)`, `.borderLeft(...)`
- `.outline(width, colorSpec)`, `.outlineOffset(offsetLen)`
- `.ring(width, colorSpec, offset = 2.0f)` (outer ring) and `.insetRing(width, colorSpec)` (sharp inner ring inside the border edge)

### Backgrounds, Nine-Slice & Shape Clipping
- `.background(brushSpec)`
- `.backgroundImage(textureId, fit, tint)` / `.backgroundImage(filePath, fit, tint)`
- `.nineSlice(textureId, uniformInset, texSize, tint)` / `.nineSlice(textureId, top, right, bottom, left, texSize, tint)`
- `.color(textColor)` / `.accentColor(c)` / `.caretColor(c)` / `.selectionColor(c)` / `.opacity(alpha)` (containers with children automatically composite `.opacity(...)` as an isolated offscreen group layer)
- `.radius(uniform)` / `.radius(tl, tr, br, bl)` / `.radiusTop/Bottom/Left/Right(len)` / `.radiusTopLeft/TopRight/BottomRight/BottomLeft(len)` / `.roundedFull()`
- `.squircle(true)` — smooth continuous superellipse corners
- `.clipPath(ClipShape::Circle | ClipShape::Ellipse | ClipShape::Inset)` / `.clipCircle()`
- `.maskFade(topPx, bottomPx = 0.0f)` — vertical alpha mask fade at edges

### Shadows & Filters
- `.shadow(ox, oy, blur, color, spread = 0.0f)` (outer box shadow)
- `.shadow(Inset, ox, oy, blur, color, spread = 0.0f)` (inset box shadow)
- `.shadowLayer(ox, oy, blur, color, spread = 0.0f)` (secondary stacked outer shadow)
- `.textShadow(ox, oy, blur, color)`
- `.backdropBlur(radiusPx)`, `.blur(radiusPx)`
- `.brightness(f)`, `.grayscale(0..1)`, `.saturate(f)`, `.contrast(f)`, `.hueRotate(deg)`, `.sepia(0..1)`, `.invert(0..1)`
- `.blendMode(BlendMode::Normal | Multiply | Screen | Overlay)`

### Flexbox & Grid
- `.flex(Row | Column | RowReverse | ColumnReverse)` / `.flexDirection(...)`, `.gap(len)`, `.rowGap(len)`, `.columnGap(len)`
- `.justify(Start | Center | End | SpaceBetween | SpaceAround | SpaceEvenly)`
- `.align(Stretch | Start | Center | End | Baseline)`, `.alignSelf(...)`, `.justifySelf(...)`, `.placeSelf(...)`, `.placeItems(...)`, `.placeContent(...)`
- `.grow(factor)`, `.shrink(factor)`, `.flexBasis(len)`, `.flexAuto()`, `.flexNone()`, `.order(int)`, `.wrap(bool)`
- `.divide(widthLen, colorSpec)` — inserts hairline separators between flex siblings automatically
- `.grid(GridTemplate)` / `.grid(Subgrid)` / `.gridRows(GridTemplate)` / `.gridGap(len)` / `.gridAutoFlowDense(bool)`
- `.column(startLine, endLine)`, `.row(startLine, endLine)`, `.colSpan(count)`, `.rowSpan(count)`

### Positioning, Scroll & Interaction
- `.position(Relative | Absolute | Sticky)` / `.sticky()`
- `.top()`, `.right()`, `.bottom()`, `.left()`, `.inset()`, `.insetInline()`, `.insetBlock()`
- `.centerInParent()` (shorthand for `.position(Absolute).alignSelf(Center).justifySelf(Center)`) and `.anchorInParent(verticalAlign, horizontalAlign)` for positioning overlays inside a parent without manual offset math (explicit `left`/`right`/`top`/`bottom` still take precedence).
- `.zIndex(int)`, `.visible(bool)`, `.visibility(VisibilityMode::Visible | VisibilityMode::Hidden)` (`Hidden` preserves layout box while hiding own visuals & pointer hits)
- `.anchorName("btn")` / `.positionAnchor("btn")` / `.positionArea(verticalAlign, horizontalAlign)`
- `.overflow(Visible | Hidden | Scroll)`, `.overflowX(...)`, `.overflowY(...)`, `.smoothScroll(bool)`, `.scrollSnap(None | X | Y | Both)`, `.scrollSnapAlign(align)`, `.scrollMargin(len)`, `.scrollPadding(len)`
- `.overscrollContain(bool)`, `.scrollbarWidth(px)`, `.scrollbarColor(c)`, `.scrollbarGutterStable(bool)`
- `.cursor(Default | Pointer | Text | Grab | NotAllowed)`, `.pointerEvents(bool)`, `.userSelect(bool)`
- `.windowDragRegion(bool)` — designates custom titlebar background regions as OS window drag targets.

### Typography
- `.font(family)`, `.fontSize(len)`, `.fontWeight(100..900)`, `.fontStyle(FontStyle::Italic)`
- `.lineHeight(multiplier)`, `.letterSpacing(len)`, `.wordSpacing(len)`, `.textIndent(len)`, `.textBoxTrim(bool)`
- `.textAlign(Left | Center | Right)` (or `AlignMode`)
- `.textDecoration(None | Underline | LineThrough)`, `.textDecorationColor(c)`, `.textDecorationStyle(Solid | Dashed | Dotted | Wavy)`, `.underlineOffset(px)`, `.decorationThickness(px)`
- `.textTransform(None | Uppercase | Lowercase | Capitalize)`, `.tabularNums(bool)`
- `.whiteSpace(Normal | Nowrap | Pre | PreWrap)`, `.textWrap(bool)`
- `.textGradient(brushSpec)`, `.ellipsis(bool)`, `.lineClamp(maxLines)`, `.textBalance(bool)`

---

## 5. Pseudo-States, Container Queries & Child Combinators

### Interaction & Lifecycle Pseudo-Classes
- `.hover(Style)` / `.active(Style)` / `.focus(Style)` / `.focusVisible(Style)` / `.disabled(Style)` / `.checked(Style)`
- `.startingStyle(Style)` — initial style interpolated when a node first mounts (for entry fade/slide animations).

### Conditional Merging (`.ifTrue(...)`)
```cpp
holo::style()
    .padding(10, 14)
    .color(holo::pick(isSelected, "#ffffff", holo::var("text")))
    .ifTrue(isSelected, holo::style().background(holo::var("accent")))
    .ifTrue(isActive, holo::style().borderColor(holo::var("accent")), holo::style().borderColor("#333333"));
```
Use `.ifTrue(bool, style)` / `.ifTrue(bool, whenTrue, whenFalse)` for runtime C++ booleans (`isSelected`, `isActive`, etc.) and `.when(StyleCondition, style)` for layout/state queries evaluated during resolution.

### Parent `:has()`, Container Queries & Reduced Motion (`.when(...)`)
```cpp
holo::style()
    .padding(20)
    .when(holo::hasFocusedChild, holo::style().borderColor(holo::var("accent")))
    .when(holo::widthBelow(480), holo::style().flex(holo::Column).padding(12))
    .when(holo::reducedMotion, holo::style().transition(0.0f));
```
Available conditions (`StyleCondition`):
- `hasFocusedChild`, `hasHoveredChild`, `hasActiveChild`
- `reducedMotion`
- `widthBelow(px)`, `widthAbove(px)`, `heightBelow(px)`, `heightAbove(px)`
- `notWhen(condition)`

### Nested Child Selectors (`.child(...)`)
Target descendants by `WidgetType` (`Any`, `Window`, `Box`, `Text`, `Button`, `Checkbox`, `Toggle`, `Slider`, `TextInput`, `Image`, `ScrollArea`, `Separator`):
```cpp
const auto toolbar = holo::style()
    .flex(holo::Row)
    .gap(8)
    .child(holo::Button, holo::style().padding(6, 12).fontSize(13));
```

---

## 6. Themes & CSS Variables

HoloUI ships with 5 built-in themes (`holo::Theme`):
`Dark` (default), `Light`, `HighContrast`, `Midnight`, `Nord`.

```cpp
ui.setTheme(holo::Theme::Midnight);
ui.setVar("accent", "#ff6a00");
ui.setVar("accent-hover", "#ff8533");
ui.setVar("radius", 8);
```

### Standard Built-in Variables (`StyleStore`)
Every built-in theme defines:
- **Colors**: `"bg"`, `"surface"`, `"surface-elevated"`, `"text"`, `"text-muted"`, `"border"`, `"accent"`, `"accent-hover"`, `"danger"`, `"success"`, `"warning"`, `"info"`
- **Lengths**: `"radius"`, `"gap"`, `"padding"`

All widgets read these variables dynamically, so switching themes or calling `setVar(...)` updates the entire application instantaneously on the next frame (even live via `LiveDebugBridge` HTTP commands).

### Named Custom Themes (`registerTheme`)
Register reusable named themes on top of any built-in base `Theme` and switch between them by name:

```cpp
ui.registerTheme(
    "ember",
    holo::ThemePreset{holo::Theme::Dark}
        .color("bg", "#09090c")
        .color("surface", "#111116")
        .color("accent", "#ff6a00")
        .length("radius", 10));

ui.setTheme("ember");
```

Available methods (on `Context`, `StyleStore`, and as `holo::*` free functions):
- `registerTheme(name, preset)` — registers or overwrites a named custom theme (empty names are ignored; updating the active theme applies immediately).
- `setTheme(name)` — activates a registered custom theme and returns `true` if found (calling `setTheme(holo::Theme)` switches back to a built-in theme and clears the active custom name).
- `unregisterTheme(name)`, `hasTheme(name)`, `activeCustomTheme()`, `customThemeNames()`.

Token resolution order: `setVar(...)` user overrides → active custom theme preset → base built-in `Theme` defaults → fallback. `resetUserVars()` clears only `setVar(...)` overrides, restoring the active custom theme values.
