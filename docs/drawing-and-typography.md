# Drawing, Media, Icons & Typography

HoloUI implements its own math primitives, analytical SDF draw list, font parser/rasterizer, image decoders, and SVG path/document engine inside the dependency-free core library.

---

## 1. Geometry Primitives (`Source/Geometry/`)

- **`Vec2`**: `x`, `y`, arithmetic operators, dot/length helpers.
- **`Rect`**: `x`, `y`, `width`, `height`, `right()`, `bottom()`, `isEmpty()`, `contains(Vec2)`, `intersect(Rect)`.
- **`CornerRadii`**: `topLeft`, `topRight`, `bottomRight`, `bottomLeft`.
- **`Transform2D`**: 2D affine matrix (`m00..m11`, `tx`, `ty`), `then(...)`, `transformPoint(...)`, `transformBoundingBox(...)`.

---

## 2. Color, Brush, Shadow & ImageLoader

### `Color` (`Drawing/Color.h`)
Stores normalized linear-ish `float` RGBA (`r`, `g`, `b`, `a`):
- `Color::fromHex("#rrggbb")` / `"#rrggbbaa"`
- `rgb(r, g, b)` / `rgba(r, g, b, a)` (`0..255` RGB, `0..1` A)
- `hsl(hDeg, sPct, lPct, a = 1.0f)`
- `oklch(l, c, hDeg, a = 1.0f)`
- `colorMix(a, b, factor = 0.5f)`
- `.withOpacity(factor)`, `.withAlpha(alpha)`, `.toRgba8()`

### `Brush` (`Drawing/Brush.h`)
Supports solid fills and up to 4-stop GPU gradients (`LinearGradient`, `RadialGradient`, `ConicGradient`), plus repeating variants:
- `Brush::solid(...)`, `Brush::linear(...)`, `Brush::radial(...)`, `Brush::conic(...)`
- Helper constructors: `linearGradient(...)`, `radialGradient(...)`, `conicGradient(...)`, `repeatingLinearGradient(...)`, `repeatingRadialGradient(...)`

### `ImageLoader` (`Drawing/ImageLoader.h`)
Zero-dependency image decoder for **PNG, JPEG, BMP, and TGA**:
```cpp
holo::DecodedImage img = holo::ImageLoader::loadFromFile("assets/hero.png");
if (img.isValid()) {
    // img.width, img.height, img.pixelsRgba8
}
```
When using `Context` with a connected backend (or custom `TextureCallbacks`), call `ui.loadImageTexture(path)` or `ui.loadImageTextureFromMemory(key, bytes)` (cached automatically by path/key).

---

## 3. SDF `DrawList`, `DrawVertex` & `DrawCommand`

Every UI primitive lowers into indexed triangles inside `ui.drawList()`:

### `DrawVertex` (`Drawing/DrawVertex.h`) & `PrimitiveMode`
Each quad emits 4 `DrawVertex` entries carrying geometry and analytical SDF parameters evaluated per-pixel by `UI.hlsl`:
- `TexturedQuad` (`0`) — glyph atlas quads & user RGBA textures
- `RoundedSolid` (`1`) — rounded rect / squircle / circle with per-side border widths & styles
- `RoundedLinearGradient` (`2`) — multi-stop directional gradient
- `RoundedRadialGradient` (`3`) — multi-stop radial gradient
- `OuterShadow` (`4`) — smooth box-shadow falloff
- `InsetShadow` (`5`) — inner box shadow clipped inside shape
- `RoundedConicGradient` (`6`) — angular conic gradient

### `DrawCommand` & `LayerEffectParams` (`Drawing/DrawCommand.h`)
Commands batch consecutive primitives sharing clip rect & texture ID:
- `Triangles` (`indexOffset`, `indexCount`, `clipRect`, `textureId`)
- `BackdropBlur` (requests blur of underlying scene/UI inside `effect.bounds`)
- `PushLayer` / `PopLayer` (offscreen subtree isolation when `opacity < 1` on groups or CSS filters/masks/blend modes are set)

---

## 4. Typography, Custom Fonts & `FontAtlas`

HoloUI parses TrueType/OpenType (`TTF`, `TTC`, `CFF`, `WOFF1` / `wOFF`, and `COLR`/`CPAL` color emoji/icon glyphs) natively without FreeType or HarfBuzz. (`ImageLoader` supports `PNG`, `JPEG`, `BMP`, `TGA`, static & animated `GIF87a`/`GIF89a` via `loadAnimatedFromFile` / `loadAnimatedFromMemory`, and lossless `WebP` `VP8L`.)

### Loading Fonts on `Context`
```cpp
ui.loadSystemDefaultFont(); // Loads Segoe UI / SFNS / Noto/DejaVu depending on OS

// Custom font family & weights:
ui.loadFontFromFile("Inter", "assets/Inter-Regular.ttf", 400, false);
ui.loadFontFromFile("Inter", "assets/Inter-Bold.ttf", 700, false);
ui.loadFontFromMemory("Icons", embeddedFontBytes, 400, false);
ui.setDefaultFont("Inter");
ui.addFallbackFont("SystemSymbol");
```
Free functions `holo::loadFont(...)`, `holo::loadFontFromMemory(...)`, `holo::setDefaultFont(...)`, `holo::addFallbackFont(...)`, `holo::loadSystemDefaultFont()` operate on the current `Context`.

### `FontAtlas`, `TextShaper` & `TextLayout`
- `FontAtlas` dynamically shelf-packs rasterized glyph bitmaps into an `R8` atlas (and tracks `_revision` monotonically so backends only re-upload textures when new glyphs appear; any UV rescaling on atlas resize is handled automatically during `TextLayout::build` and `buildRich`).
- `OpenTypeLayout` & `TextShaper` provide zero-dependency C++20 complex text shaping: OpenType `GSUB` (`isol`/`init`/`medi`/`fina`/`liga`/`clig`/`rlig`/`calt`), `GPOS` (`kern`, `mark`, `mkmk`), `GDEF` mark skipping, UAX #9 BiDi level resolution & line reordering with paired character mirroring, Arabic contextual joining (with Unicode Presentation Forms B fallback), and Devanagari pre-base matra reordering. Controlled via `.ligatures(bool)` and `.kerning(bool)` (default `true`).
- `TextLayout::build(...)` & `TextLayout::buildRich(...)` support wrapping, `Nowrap`/`Pre`/`PreWrap`, ellipsis truncation, `lineClamp`, `textBalance`, tabular digits, gradient fills, underlines/strikethroughs, and hit bounding boxes for inline `textLink` spans.
- `TextLayout::caretOffsetForByte(...)`, `TextLayout::hitTestByteIndex(...)`, and `TextLayout::selectionRangesForBytes(...)` provide BiDi-aware caret placement, click-to-byte hit-testing, and disjoint multi-rect selection spans across mixed LTR/RTL text.
- `TextLayout::hitTestByteIndexInLayout(...)` and `TextLayout::selectionRectsInLayout(...)` extend BiDi-aware hit-testing and per-line selection rectangles across wrapped multi-line layouts (used by `holo::text` with `.userSelect(true)`).
- `TextLayoutCache` caches shaped text layouts keyed by text + style + max width across frames.

---

## 5. Built-in Vector Icons & SVG Engine (`Source/Icons/`)

- **`IconKind`** (`Icons/Icon.h`): 45+ crisp built-in icons (`Close`, `Minimize`, `Maximize`, `Restore`, `Check`, `Chevron*`, `Arrow*`, `Search`, `Settings`, `Eye`, `EyeOff`, `Plus`, `Minus`, `Trash`, `Copy`, `Edit`, `Info`, `Warning`, `Error`, `Success`, `Menu`, `Folder`, `File`, `Lock`, `Unlock`, `Sun`, `Moon`, `Refresh`, `Download`, `Upload`, `Filter`, `SortAsc`, `SortDesc`, `User`, `Bell`, `Home`, `Terminal`, `Sliders`, `GripVertical`, `Command`).
- **`SvgPath`**: Direct parser/tessellator for SVG path strings (`M`, `L`, `H`, `V`, `C`, `Q`, `A`, `Z`).
- **`SvgDocument`**: Lightweight XML `<svg>` document parser supporting `<rect>`, `<circle>`, `<ellipse>`, `<line>`, `<polygon>`, `<polyline>`, `<path>`, transforms, `viewBox`, and `fill`/`stroke` attributes.
