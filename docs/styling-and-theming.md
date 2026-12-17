# Styling, Units & Theming API Reference

This page documents `Style/Style.h`, `Style/Length.h`, `Style/Theme.h`, `Style/StyleToken.h`, `Style/StyleStore.h`, `Style/ComputedStyle.h`, `Drawing/Color.h`, `Drawing/Brush.h`, and `Drawing/Shadow.h`.

HoloUI implements modern CSS styling purely in C++20 via immutable, chainable value objects—no CSS parser, no string stylesheets, and no external files.

---

## Creating, Combining, and Deriving Styles

Entry point (`Style/Style.h`):

```cpp
holo::Style holo::style();
```

Every setter on `holo::Style` is `const` and returns a **new** `holo::Style` copy with that property updated. This makes style composition and derivation trivial and bug-free:

```cpp
const auto baseButton = holo::style()
    .padding(10, 18)
    .radius(8)
    .fontWeight(600)
    .transition(0.18f, holo::EaseOut);

const auto primaryButton = baseButton
    .background("#4a8cff")
    .color("#ffffff")
    .hover(holo::style().background("#60a5fa"));

const auto dangerButton = primaryButton
    .background("#ef4444")
    .hover(holo::style().background("#f87171"));
```

Programmatic merging is also available directly:

```cpp
Style Style::mergedWith(const Style& overrideStyle) const;
Style Style::childStyleFor(WidgetType targetWidget) const;
```

- **`mergedWith(overrideStyle)`**: Returns a `Style` containing all set properties of `*this`, with any property explicitly set on `overrideStyle` taking precedence. Conditional `.when(...)` rules and `.child(...)` rules from both styles are concatenated in order; pseudo-state styles (`.hover(...)`, `.active(...)`, etc.) are recursively merged via `mergedWith`.
- **`childStyleFor(targetWidget)`**: Collects and merges all `.child(...)` rules matching ` WidgetType::Any` or `targetWidget`.
- **`holo::StyleVariants<Key>`**: CVA-style type-safe variant builder (`.base(style)`, `.add(key, variantStyle)`, `.resolve(key, overrideStyle)`).

### CSS Property Inheritance

Just like CSS in the browser, typography and foreground text properties automatically inherit from parent containers to all descendant widgets unless explicitly overridden on a child:

| Inherited Properties | Non-Inherited Properties (reset per element) |
| --- | --- |
| `font` (`fontFamily`) | `width`, `height`, `minWidth`, `maxWidth`, `minHeight`, `maxHeight`, `aspectRatio` |
| `fontSize` | `padding*`, `margin*`, `border*`, `outline*`, `radius` |
| `fontWeight` | `background`, `opacity`, `shadow`, `backdropBlur`, `blur`, `brightness`, `grayscale` |
| `lineHeight` | `flex`, `grid`, `gap`, `justify`, `align`, `grow`, `shrink`, `wrap`, `column`, `row` |
| `letterSpacing` | `translate`, `scale`, `rotate`, `origin`, `transition`, `animation` |
| `color` (`textColor`) | `position`, `top`, `right`, `bottom`, `left`, `zIndex`, `overflow`, `cursor`, `visible` |
| `textAlign` | `ellipsis`, `lineClamp`, `textBalance`, `textWrap` |

---

## Units, Expressions & `holo::Length` (`Style/Length.h`)

Any style property expecting a `Length` accepts raw numbers (`int`, `float`, `double` interpreted as logical pixels), unit helpers, `holo::Auto`, `holo::var("...")`, arithmetic expressions, and `calc`/`min`/`max`/`clamp` functions.

### Unit Builders & Constants

```cpp
inline constexpr AutoTag Auto{};

Length px(float value);
Length percent(float value);
Length em(float value);
Length rem(float value);
Length vw(float value);
Length vh(float value);
Length cqw(float value);
Length cqh(float value);
Length cqi(float value);
Length cqb(float value);
Length minContent();
Length maxContent();
Length fitContent();
```

| Expression | CSS Equivalent | Resolution Semantics |
| --- | --- | --- |
| `24` or `24.0f` or `holo::px(24)` | `24px` | Exact logical pixels. |
| `holo::percent(50)` | `50%` | `0.50f * parentExtent` (parent content width for horizontal properties, parent content height for vertical properties, element's own font size for `fontSize`). |
| `holo::em(1.5f)` | `1.5em` | `1.5f * elementFontSize` (for `fontSize(...)` itself, `1.5f * parentFontSize`). |
| `holo::rem(1.25f)` | `1.25rem` | `1.25f * context.rootFontSize()` (`16.0f` default). |
| `holo::vw(10)` / `holo::vh(25)` | `10vw` / `25vh` | Percentage of viewport width/height. |
| `holo::cqw(50)` / `holo::cqh(25)` / `cqi` / `cqb` | `50cqw` / `25cqh` | Percentage of the enclosing container's resolved width/height (falls back to viewport size). |
| `holo::minContent()` / `maxContent()` / `fitContent()` | `min-content` / `max-content` / `fit-content` | Content-driven intrinsic sizing hints. |
| `holo::Auto` | `auto` | Automatic sizing or centering margin (`margin(0, holo::Auto)` horizontally centers a fixed/max-width block inside its container). |
| `holo::var("radius")` | `var(--radius)` | Looks up the named length variable in `StyleStore` for the active theme. |

### Mathematical Functions & Operators (`calc`, `min`, `max`, `clamp`)

```cpp
Length calc(const Length& expr);
Length min(const Length& first, const Length& second);
Length max(const Length& first, const Length& second);
Length clamp(const Length& minimum, const Length& preferred, const Length& maximum);

Length operator+(const Length& lhs, const Length& rhs);
Length operator-(const Length& lhs, const Length& rhs);
Length operator*(const Length& lhs, float factor);
Length operator*(float factor, const Length& rhs);
Length operator/(const Length& lhs, float divisor);
```

Mixed-unit expressions build an immutable expression tree evaluated dynamically at layout time against `LengthEvalContext`:

```cpp
const auto responsivePanel = holo::style()
    .width(holo::calc(holo::percent(100) - 48))
    .maxWidth(holo::min(960, holo::vw(90)))
    .fontSize(holo::clamp(14, holo::vw(1.8f), 20));
```

### `holo::Length` Class Reference

```cpp
enum class LengthUnit : uint8_t {
    Unset = 0,
    AutoUnit,
    Px,
    Percent,
    Em,
    Rem,
    Vw,
    Vh,
    Var,
    Add,
    Sub,
    Mul,
    Div,
    MinOp,
    MaxOp,
    ClampOp
};

struct LengthEvalContext {
    float parentExtent = 0.0f;
    float fontSize = 16.0f;
    float rootFontSize = 16.0f;
    Vec2 viewportSize = Vec2(1280.0f, 720.0f);
    const StyleStore* store = nullptr;
};

class Length {
public:
    Length() = default;
    Length(float pixels);
    Length(double pixels);
    Length(int pixels);
    Length(AutoTag);

    static Length unset();
    static Length px(float value);
    static Length percent(float value);
    static Length em(float value);
    static Length rem(float value);
    static Length vw(float value);
    static Length vh(float value);
    static Length variable(std::string_view name);
    static Length binary(LengthUnit op, const Length& lhs, const Length& rhs);
    static Length clampExpr(const Length& minimum, const Length& preferred, const Length& maximum);

    bool isSet() const;
    bool isAuto() const;
    LengthUnit unit() const;
    float resolve(const LengthEvalContext& context, float fallbackPixels = 0.0f) const;
};
```

---

## Colors, Gradients, `lightDark()`, and Shadows

### `holo::Color` (`Drawing/Color.h`)

```cpp
struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float red, float green, float blue, float alpha = 1.0f);

    constexpr Color withOpacity(float factor) const;
    constexpr Color withAlpha(float alphaValue) const;
    uint32_t toRgba8() const;
    static Color fromHex(std::string_view hex);
};

Color rgb(int red, int green, int blue);
Color rgba(int red, int green, int blue, float alpha);
Color hsl(float hueDegrees, float saturationPercent, float lightnessPercent, float alpha = 1.0f);
Color oklch(float lightness, float chroma, float hueDegrees, float alpha = 1.0f);
Color colorMix(const Color& first, const Color& second, float factor = 0.5f);
```

- **Normalized Channels**: `r`, `g`, `b`, `a` are stored in `[0.0f, 1.0f]`.
- **`Color::fromHex(hex)`**: Parses CSS hex strings (`"#rgb"`, `"#rgba"`, `"#rrggbb"`, `"#rrggbbaa"`, with or without leading `#`) as well as `"transparent"` (`Color(0, 0, 0, 0)`).
- **`holo::rgb(r, g, b)` / `rgba(r, g, b, alpha)` / `hsl(...)`**: Standard sRGB and HSL color constructors.
- **`holo::oklch(lightness, chroma, hueDegrees, alpha)`**: Perceptual OKLCH color constructor mapped to gamut-clamped sRGB.
- **`holo::colorMix(first, second, factor)`**: Perceptual OKLab color interpolation between two colors (also available dynamically for `ColorSpec` tokens via `holo::colorMix(tokenA, tokenB, factor)` and `holo::withAlpha(token, alpha)`).

### `holo::LightDarkColor` (`Style/StyleToken.h`)

Adapts automatically to the active `holo::Theme` (`holo::Light` vs `holo::Dark`), matching CSS `light-dark(lightColor, darkColor)`:

```cpp
LightDarkColor lightDark(const Color& lightColor, const Color& darkColor);
LightDarkColor lightDark(std::string_view lightHex, std::string_view darkHex);
```

### `holo::ColorSpec` & `holo::BrushSpec` (`Style/StyleToken.h`)

All color-accepting `Style` methods (`.color(...)`, `.borderColor(...)`, `.outline(...)`, `.shadow(...)`, `.textShadow(...)`) accept `ColorSpec`, which implicitly constructs from:
- `holo::Color` (`holo::rgb(...)`, `holo::rgba(...)`, `holo::hsl(...)`)
- Hex string literal `const char*` or `std::string_view` (`"#1e1e2e"`, `"#fff8"`, `"transparent"`)
- `holo::LightDarkColor` (`holo::lightDark("#ffffff", "#1e1e2e")`)
- `holo::VariableRef` (`holo::var("accent")`)

`.background(...)` accepts `BrushSpec`, which implicitly constructs from **all** of the above `ColorSpec` inputs plus linear and radial gradient `Brush` objects:

### `holo::Brush` & Gradients (`Drawing/Brush.h`)

```cpp
enum class BrushKind : uint8_t {
    None = 0,
    Solid = 1,
    LinearGradient = 2,
    RadialGradient = 3,
    ConicGradient = 4
};

Brush linearGradient(float angleDegrees, const Color& startColor, const Color& endColor);
Brush linearGradient(float angleDegrees, std::string_view startHex, std::string_view endHex);
Brush linearGradient(
    float angleDegrees,
    const Color& startColor,
    const Color& midColor,
    const Color& endColor,
    float midStop = 0.5f);
Brush radialGradient(const Color& centerColor, const Color& edgeColor);
Brush conicGradient(float startAngleDegrees, const Color& startColor, const Color& endColor);
Brush conicGradient(float startAngleDegrees, std::string_view startHex, std::string_view endHex);
Brush repeatingLinearGradient(
    float angleDegrees,
    const Color& startColor,
    const Color& endColor,
    float repeatFraction = 0.25f);
Brush repeatingRadialGradient(
    const Color& centerColor,
    const Color& edgeColor,
    float repeatFraction = 0.25f);
```

- **`linearGradient(...)`**: Evaluates a 2-stop or 3-stop (`midColor`, `midStop`) analytical linear gradient (`0` deg = bottom-to-top, `90` deg = left-to-right).
- **`radialGradient(...)`**: Evaluates an elliptical radial gradient from center to edge.
- **`conicGradient(...)`**: Evaluates a sweeping angular conic gradient around the box center starting at `startAngleDegrees` (supports 2-stop and 3-stop).
- **`repeatingLinearGradient` / `repeatingRadialGradient` / `Brush::repeated(frac)`**: Tiles the gradient smoothly across `repeatFraction` periods.

### `holo::Shadow` & `holo::Inset` (`Drawing/Shadow.h`)

```cpp
inline constexpr InsetTag Inset{};

struct Shadow {
    Vec2 offset;
    float blur = 0.0f;
    float spread = 0.0f;
    Color color = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool inset = false;
};
```

An element can simultaneously carry an **outer drop shadow**, an **inset inner shadow**, and a **text shadow**:

```cpp
const auto elevated = holo::style()
    .shadow(0.0f, 8.0f, 24.0f, holo::rgba(0, 0, 0, 0.38f))
    .shadow(holo::Inset, 0.0f, 1.0f, 1.0f, holo::rgba(255, 255, 255, 0.10f))
    .textShadow(0.0f, 1.0f, 2.0f, "#00000088");
```

---

## Variables & Built-In Themes (`Style/Theme.h`, `Style/StyleStore.h`)

```cpp
enum class Theme : uint8_t {
    Dark = 0,
    Light = 1
};

inline constexpr Theme Dark = Theme::Dark;
inline constexpr Theme Light = Theme::Light;

VariableRef var(std::string_view name);
```

### Built-In Theme Palette Tokens

Every `Context` pre-populates the following built-in design tokens for both `holo::Dark` (default) and `holo::Light`. Calling `holo::setVar(name, value)` overrides any built-in token or creates a new custom token.

| Variable Name | Kind | `holo::Dark` Default | `holo::Light` Default |
| --- | --- | --- | --- |
| `"bg"` | Color | `#11111b` | `#f1f5f9` |
| `"surface"` | Color | `#1e1e2e` | `#ffffff` |
| `"surface-elevated"` | Color | `#28283d` | `#f8fafc` |
| `"text"` | Color | `#f8fafc` | `#0f172a` |
| `"text-muted"` | Color | `rgba(203, 213, 225, 0.72f)` | `rgba(51, 65, 85, 0.75f)` |
| `"border"` | Color | `rgba(255, 255, 255, 0.12f)` | `rgba(15, 23, 42, 0.12f)` |
| `"accent"` | Color | `#4a8cff` | `#2563eb` |
| `"accent-hover"` | Color | `#60a5fa` | `#3b82f6` |
| `"danger"` | Color | `#ef4444` | `#dc2626` |
| `"success"` | Color | `#22c55e` | `#16a34a` |
| `"radius"` | Length | `10px` | `10px` |
| `"gap"` | Length | `12px` | `12px` |
| `"padding"` | Length | `16px` | `16px` |

---

## Complete `holo::Style` Method Reference (`Style/Style.h`)

### 1. Sizing & Constraints

| Method Signature | Description |
| --- | --- |
| `Style width(const Length& value) const` | Explicit border-box width (`px`, `%`, `vw`, `calc(...)`, `Auto`, etc.). |
| `Style height(const Length& value) const` | Explicit border-box height (`px`, `%`, `vh`, `calc(...)`, `Auto`, etc.). |
| `Style minWidth(const Length& value) const` | Minimum border-box width clamp (`0px` default). |
| `Style maxWidth(const Length& value) const` | Maximum border-box width clamp. |
| `Style minHeight(const Length& value) const` | Minimum border-box height clamp (`0px` default). |
| `Style maxHeight(const Length& value) const` | Maximum border-box height clamp. |
| `Style aspectRatio(float ratio) const` | Enforces `width / height == ratio` when one dimension is automatic (e.g., `16.0f / 9.0f`). |

### 2. Box Model (`box-sizing: border-box`)

| Method Signature | Description |
| --- | --- |
| `Style padding(const Length& uniform) const` | Sets top, right, bottom, and left inner padding equally. |
| `Style padding(const Length& vertical, const Length& horizontal) const` | Sets `(top/bottom, left/right)` padding. |
| `Style padding(const Length& topVal, const Length& rightVal, const Length& bottomVal, const Length& leftVal) const` | Sets individual clockwise padding edges. |
| `Style paddingInline(const Length& horizontal) const` | Logical property setting left and right padding. |
| `Style paddingBlock(const Length& vertical) const` | Logical property setting top and bottom padding. |
| `Style margin(const Length& uniform) const` | Sets all four outer margin edges equally. |
| `Style margin(const Length& vertical, const Length& horizontal) const` | Sets `(top/bottom, left/right)` outer margins (`margin(0, holo::Auto)` centers horizontally). |
| `Style margin(const Length& topVal, const Length& rightVal, const Length& bottomVal, const Length& leftVal) const` | Sets individual clockwise margin edges. |
| `Style marginInline(const Length& horizontal) const` | Logical property setting left and right margins. |
| `Style marginBlock(const Length& vertical) const` | Logical property setting top and bottom margins. |
| `Style border(const Length& widthValue, const ColorSpec& borderColorValue) const` | Sets inward border thickness and stroke color (`border-box` semantics). |
| `Style borderWidth(const Length& widthValue) const` | Updates border thickness alone. |
| `Style borderColor(const ColorSpec& colorValue) const` | Updates border stroke color alone. |
| `Style borderStyle(BorderStyle styleValue) const` | Selects `Solid` (default), `Dashed`, `Dotted`, or `Double` border rendering in the UI shader. |
| `Style outline(const Length& widthValue, const ColorSpec& outlineColorValue) const` | Draws a non-layout-shifting focus/highlight ring outside the element's border-box. |
| `Style outlineOffset(const Length& offsetValue) const` | Shifts the outer outline/ring outward from the border-box edge (`outline-offset`). |
| `Style ring(const Length& widthValue, const ColorSpec& ringColorValue, const Length& offsetValue = 2.0f) const` | Tailwind-style focus ring combining `outline(...)` and `outlineOffset(...)`. |

### 3. Visual Fill, Opacity, Rounding & Shadows

| Method Signature | Description |
| --- | --- |
| `Style background(const BrushSpec& brushValue) const` | Sets solid color, hex, `lightDark`, `var`, `withAlpha`, `colorMix`, linear/radial/conic or repeating gradient fill. |
| `Style color(const ColorSpec& textColorValue) const` | Sets foreground text color (inherited by children). |
| `Style accentColor(const ColorSpec& accentColorValue) const` | Sets widget accent highlight tint (`accent-color`). |
| `Style caretColor(const ColorSpec& caretColorValue) const` | Overrides text input caret color (`caret-color`). |
| `Style selectionColor(const ColorSpec& selectionColorValue) const` | Configures text selection highlight background (`::selection`). |
| `Style opacity(float value) const` | Element/subtree opacity in `[0.0f, 1.0f]`. Containers with children and `opacity < 1.0f` automatically render into an isolated opacity group layer. |
| `Style radius(const Length& uniform) const` | Sets uniform corner radius on all 4 corners (clamped automatically per CSS overlapping-curve rules). |
| `Style radius(const Length& topLeft, const Length& topRight, const Length& bottomRight, const Length& bottomLeft) const` | Sets independent corner radii clockwise starting from top-left. |
| `Style squircle(bool enabled = true) const` | Enables continuous Apple-style superellipse squircle corners in the SDF shader. |
| `Style clipPath(ClipShape shape) const` / `Style clipCircle() const` | Clips the box or isolated layer to `ClipShape::Circle` or `ClipShape::Ellipse`. |
| `Style maskFade(float topPixels, float bottomPixels = 0.0f) const` | Applies vertical top/bottom alpha mask gradients across the element or scroll container. |
| `Style shadow(float offsetX, float offsetY, float blurRadius, const ColorSpec& shadowColor, float spreadRadius = 0.0f) const` | Configures an analytical SDF outer drop shadow. |
| `Style shadowLayer(float offsetX, float offsetY, float blurRadius, const ColorSpec& shadowColor, float spreadRadius = 0.0f) const` | Adds a stacked secondary outer drop shadow for multi-layer elevation. |
| `Style shadow(InsetTag, float offsetX, float offsetY, float blurRadius, const ColorSpec& shadowColor, float spreadRadius = 0.0f) const` | Configures an analytical SDF inner (`holo::Inset`) shadow clipped cleanly to the rounded box interior. |
| `Style textShadow(float offsetX, float offsetY, float blurRadius, const ColorSpec& shadowColor) const` | Configures a drop shadow behind rendered text glyphs. |

### 4. Filter & Backdrop Effects

| Method Signature | Description |
| --- | --- |
| `Style backdropBlur(float radiusPixels) const` | Applies a real-time two-pass separable Gaussian blur (`radiusPixels`) to the rendered background behind the element, masked to the element's `radius(...)` ("glassmorphism"). |
| `Style blur(float radiusPixels) const` | Isolates the element and its children into an offscreen layer and blurs the layer by `radiusPixels`. |
| `Style brightness(float factor) const` | Multiplies the isolated layer's RGB luminance by `factor` (`1.0f` = unchanged, `> 1.0f` = brighter, `< 1.0f` = darker). |
| `Style grayscale(float amount) const` | Desaturates the isolated layer toward Rec. 709 luminance (`0.0f` = full color, `1.0f` = pure grayscale). |
| `Style saturate(float factor) const` | Adjusts color saturation (`0.0f` = monochrome, `1.0f` = normal, `> 1.0f` = vivid). |
| `Style contrast(float factor) const` | Adjusts contrast (`1.0f` = normal). |
| `Style hueRotate(float degrees) const` | Rotates pixel hue around the luminance axis by `degrees`. |
| `Style sepia(float amount) const` | Applies a warm sepia tone filter in `[0.0f, 1.0f]`. |
| `Style invert(float amount) const` | Inverts RGB channels by `amount` in `[0.0f, 1.0f]`. |
| `Style blendMode(BlendMode mode) const` | Sets compositing blend mode (`Normal`, `Multiply`, `Screen`, `Overlay`) on the element layer. |

### 5. Typography & Text Layout

| Method Signature | Description |
| --- | --- |
| `Style font(std::string_view familyName) const` | Selects a font family registered via `ui.loadFontFromFile` / `ui.loadFontFromMemory` (`"default"` uses the built-in font). Inherited. |
| `Style fontSize(const Length& sizeValue) const` | Sets font size (`px`, `em`, `rem`, `vw`, `clamp(...)`). Inherited (`16px` root default). |
| `Style fontWeight(int weightValue) const` | Sets numeric CSS weight (`100`–`900`; weights `> 400` apply proportional subpixel glyph emboldening, e.g., `600` semi-bold, `700` bold). Inherited. |
| `Style lineHeight(float multiplier) const` | Line-height multiplier relative to `fontSize` (`1.4f` default). Inherited. |
| `Style letterSpacing(const Length& spacingValue) const` | Extra tracking added between consecutive glyphs (`0px` default). Inherited. |
| `Style textAlign(TextAlign alignment) const` | Horizontal alignment: `TextAlign::Left`, `TextAlign::Center`, or `TextAlign::Right`. Inherited. |
| `Style textAlign(AlignMode alignment) const` | Overload accepting `holo::Start` (`Left`), `holo::Center` (`Center`), or `holo::End` (`Right`). Inherited. |
| `Style textDecoration(TextDecoration decoration) const` | Adds `holo::Underline` or `holo::LineThrough` strokes. |
| `Style underlineOffset(float pixels) const` | Offsets underline vertical placement (`text-underline-offset`). |
| `Style decorationThickness(float pixels) const` | Sets thickness of underline/line-through lines (`text-decoration-thickness`). |
| `Style textTransform(TextTransform transform) const` | Transforms text case during layout (`Uppercase`, `Lowercase`, `Capitalize`). |
| `Style tabularNums(bool enabled = true) const` | Forces uniform tabular advance widths for ASCII digits `'0'`–`'9'` (`font-variant-numeric: tabular-nums`). |
| `Style whiteSpace(WhiteSpace mode) const` | Controls whitespace and wrapping (`Normal`, `Nowrap`, `Pre`, `PreWrap`). |
| `Style textGradient(const BrushSpec& gradient) const` | Fills text glyphs with an interpolated background gradient (`bg-clip-text text-transparent`). |
| `Style ellipsis(bool enabled = true) const` | Appends `"..."` when text overflows its available width or `lineClamp` limit. |
| `Style lineClamp(int maxLines) const` | Caps multi-line wrapped text to at most `maxLines` lines (implicitly truncating with `"..."` when `ellipsis` is enabled or `lineClamp > 0`). |
| `Style textBalance(bool enabled = true) const` | Balances wrapped line widths across multi-line headings (`text-wrap: balance`) to eliminate single-word orphans. |
| `Style textWrap(bool enabled) const` | Enables (`true`, default) or disables (`false`, `white-space: nowrap`) automatic line wrapping. |

### 6. Pseudo-Classes, `:has()` Conditions, Container Queries & Nesting

| Method Signature | Description |
| --- | --- |
| `Style hover(const Style& stateStyle) const` | Applied when the pointer hovers the widget (`:hover`). |
| `Style active(const Style& stateStyle) const` | Applied while the widget is pressed/held (`:active`). |
| `Style focus(const Style& stateStyle) const` | Applied whenever the widget holds focus (`:focus`), whether clicked or tabbed. |
| `Style focusVisible(const Style& stateStyle) const` | Applied only when the widget was focused via keyboard navigation (`:focus-visible`). |
| `Style disabled(const Style& stateStyle) const` | Applied when `enabled == false` is passed to the widget (`:disabled`). |
| `Style checked(const Style& stateStyle) const` | Applied when a `checkbox` or `toggle` is `true` (`:checked`). |
| `Style startingStyle(const Style& initialStyle) const` | Mount-time starting values transitioned immediately on the element's first frame (`@starting-style`). |
| `Style when(const StyleCondition& condition, const Style& matchingStyle) const` | Evaluates a parent `:has()`, reduced-motion, or container-size query and merges `matchingStyle` when true. |
| `Style child(WidgetType targetWidget, const Style& nestedStyle) const` | CSS nesting: applies `nestedStyle` to all descendant widgets of type `targetWidget` (e.g., `holo::Button`, `holo::Text`, or `WidgetType::Any`). |

#### Available `StyleCondition` Predicates (`Style/LayoutTypes.h`)

```cpp
inline constexpr StyleCondition hasFocusedChild;
inline constexpr StyleCondition hasHoveredChild;
inline constexpr StyleCondition hasActiveChild;
inline constexpr StyleCondition reducedMotion;

StyleCondition widthBelow(float pixels);
StyleCondition widthAbove(float pixels);
StyleCondition heightBelow(float pixels);
StyleCondition heightAbove(float pixels);
StyleCondition notWhen(const StyleCondition& condition);
```

- `hasFocusedChild` / `hasHoveredChild` / `hasActiveChild`: True when **any** descendant inside the container is currently focused, hovered, or active (CSS `:has(:focus)`, `:has(:hover)`, `:has(:active)`).
- `widthBelow(px)` / `widthAbove(px)` / `heightBelow(px)` / `heightAbove(px)`: Responsive container queries evaluated against the enclosing container's available width/height (or viewport width/height for root elements).
- `notWhen(cond)`: Logical negation (`:not(...)`) of any `StyleCondition`.

### 7. Layout, Positioning, Motion & Miscellaneous Methods

See [**Layout Engine (`docs/layout-engine.md`)**](layout-engine.md) for full details on:
- `flex`, `gap`, `rowGap`, `columnGap`, `justify`, `align`, `alignSelf`, `grow`, `shrink`, `wrap`
- `grid`, `gridGap`, `column`, `row`
- `position`, `top`, `right`, `bottom`, `left`, `zIndex`, `overflow`, `smoothScroll`, `cursor`, `visible`

See [**Motion, Transforms & Visual Effects (`docs/motion-and-effects.md`)**](motion-and-effects.md) for full details on:
- `translate`, `scale`, `rotate`, `origin`
- `transition`, `animation`, `holo::keyframes()`

---

## `holo::ComputedStyle` (`Style/ComputedStyle.h`)

`ComputedStyle` holds fully resolved floating-point pixel lengths, concrete `Color`/`Brush` values, and resolved layout/typography flags after evaluating a `Style` against `StyleResolveContext`.

```cpp
struct StyleResolveContext {
    Vec2 parentSize = Vec2(0.0f, 0.0f);
    Vec2 viewportSize = Vec2(1280.0f, 720.0f);
    float rootFontSize = 16.0f;
    const StyleStore* store = nullptr;
    bool hovered = false;
    bool active = false;
    bool focused = false;
    bool focusVisible = false;
    bool disabled = false;
    bool checked = false;
    bool hasFocusedChild = false;
    bool hasHoveredChild = false;
    bool hasActiveChild = false;
    float containerWidth = 0.0f;
    float containerHeight = 0.0f;
};

struct EdgeValues {
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    float left = 0.0f;

    float horizontal() const;
    float vertical() const;
};
```

Helper converters on `ComputedStyle`:
- **`ShapeStyle toShapeStyle() const`**: Extracts `background`, `radii`, `borderWidth`, `borderColor`, `outerShadow`, `insetShadow`, and `opacity` into a `ShapeStyle` ready for `DrawList::addStyledBox(...)`.
- **`TextStyle toTextStyle() const`**: Extracts all resolved font, spacing, alignment, color, shadow, wrapping, ellipsis, line-clamp, and balance fields into a `TextStyle` ready for `TextLayout::build(...)`.
- **`static ComputedStyle resolve(const Style& declared, const ComputedStyle* parentComputed, const StyleResolveContext& context)`**: Performs the complete cascade, condition matching, pseudo-state merging, theme variable lookup, and unit evaluation.
