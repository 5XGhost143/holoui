# Drawing, Geometry & Typography API Reference

This page documents HoloUI's 2D geometry primitives (`Geometry/*`), low-level vector/SDF drawing pipeline (`Drawing/*`), and built-in TrueType typography engine (`Text/*`).

---

## 1. Geometry Primitives (`Geometry/`)

### `holo::Vec2` (`Geometry/Vec2.h`)

```cpp
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float posX, float posY);

    constexpr Vec2 operator+(const Vec2& other) const;
    constexpr Vec2 operator-(const Vec2& other) const;
    constexpr Vec2 operator*(float scalar) const;
    constexpr bool operator==(const Vec2& other) const;
    constexpr bool operator!=(const Vec2& other) const;
};
```

### `holo::Rect` (`Geometry/Rect.h`)

Top-left origin `(x, y)` with `width` extending right and `height` extending down.

```cpp
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr Rect() = default;
    constexpr Rect(float posX, float posY, float rectWidth, float rectHeight);

    constexpr float right() const;
    constexpr float bottom() const;
    constexpr bool isEmpty() const;
    constexpr bool contains(const Vec2& point) const;
    constexpr Rect intersect(const Rect& other) const;
    constexpr bool operator==(const Rect& other) const;
    constexpr bool operator!=(const Rect& other) const;
};
```

- **`isEmpty()`**: Returns `true` when `width <= 0.0f || height <= 0.0f`.
- **`contains(point)`**: Half-open containment test: `point.x >= x && point.x < right() && point.y >= y && point.y < bottom()`.
- **`intersect(other)`**: Returns the overlapping rectangle, clamping negative widths or heights to `0.0f`.

### `holo::CornerRadii` (`Geometry/CornerRadii.h`)

```cpp
struct CornerRadii {
    float topLeft = 0.0f;
    float topRight = 0.0f;
    float bottomRight = 0.0f;
    float bottomLeft = 0.0f;

    constexpr CornerRadii() = default;
    constexpr explicit CornerRadii(float uniformRadius);
    constexpr CornerRadii(
        float topLeftRadius,
        float topRightRadius,
        float bottomRightRadius,
        float bottomLeftRadius);

    constexpr bool isZero() const;
    CornerRadii clamped(float width, float height) const;
};
```

- **`clamped(width, height)`**: Implements the W3C CSS Backgrounds & Borders corner-overlap proportional reduction rule: if any adjacent pair of radii (`topLeft + topRight`, `bottomLeft + bottomRight`, `topLeft + bottomLeft`, or `topRight + bottomRight`) exceeds the corresponding box dimension, all four radii are scaled down uniformly by `min(1.0f, dimension / sum)` so pill shapes (`radius(9999)`) always form clean semicircular caps without distortion.

### `holo::Transform2D` (`Geometry/Transform2D.h`)

2x3 row-major affine matrix mapping `(x, y)` to `(m00 * x + m01 * y + tx, m10 * x + m11 * y + ty)`:

```cpp
struct Transform2D {
    float m00 = 1.0f;
    float m01 = 0.0f;
    float m10 = 0.0f;
    float m11 = 1.0f;
    float tx = 0.0f;
    float ty = 0.0f;

    static constexpr Transform2D identity();
    constexpr bool isIdentity() const;
    constexpr Vec2 apply(const Vec2& point) const;
    constexpr Transform2D then(const Transform2D& child) const;
    static Transform2D fromTRS(
        const Vec2& pivot,
        const Vec2& translation,
        const Vec2& scaleFactors,
        float rotateDegrees);
    Rect transformBoundingBox(const Rect& rect) const;
};
```

---

## 2. Vertices, Commands & `DrawList` (`Drawing/`)

If you are writing a custom rendering backend (e.g., Metal or WebGPU) or drawing custom vector HUD overlays alongside HoloUI widgets, `ui.drawList()` exposes the complete GPU-ready frame geometry.

### `holo::PrimitiveMode` & `holo::DrawVertex` (`Drawing/DrawVertex.h`)

Every `DrawVertex` is an 88-byte (`22` floats) tightly packed vertex carrying both screen-space coordinates and local SDF box parameters:

```cpp
enum class PrimitiveMode : int {
    TexturedQuad = 0,
    RoundedSolid = 1,
    RoundedLinearGradient = 2,
    RoundedRadialGradient = 3,
    OuterShadow = 4,
    InsetShadow = 5
};

struct DrawVertex {
    Vec2 position;
    Vec2 uv;
    Color primaryColor;
    Color secondaryColor;
    Color borderColor;
    Vec2 localPosition;
    Vec2 rectHalfSize;
    CornerRadii cornerRadii;
    float borderWidth = 0.0f;
    float shadowSoftness = 0.0f;
    float mode = 0.0f;
    float gradientAngleRadians = 0.0f;
};
```

| Field | Byte Offset | Format | Purpose |
| --- | --- | --- | --- |
| `position` | `0` | `float2` | Transformed 2D screen position in logical viewport pixels (`(0,0)` = top-left). |
| `uv` | `8` | `float2` | Texture UV coordinates (`[0, 1]`) for `TexturedQuad` (font glyphs and images). |
| `primaryColor` | `16` | `float4` | Solid fill color, gradient start/center color, shadow color, or texture tint. |
| `secondaryColor` | `32` | `float4` | Gradient end/edge color. |
| `borderColor` | `48` | `float4` | Analytical SDF border stroke color. |
| `localPosition` | `64` | `float2` | Unrotated local offset from shape center in pixels (interpolated linearly across the quad so rotated/scaled SDF shapes stay pixel-accurate). |
| `rectHalfSize` | `72` | `float2` | `(width * 0.5f, height * 0.5f)` of the SDF box. |
| `cornerRadii` | `80` | `float4` | Clamped `(topLeft, topRight, bottomRight, bottomLeft)` corner radii. |
| `borderWidth` | `96` | `float` | Inward SDF border thickness in pixels. |
| `shadowSoftness` | `100` | `float` | Blur radius in pixels for `OuterShadow` and `InsetShadow`. |
| `mode` | `104` | `float` | Encoded `PrimitiveMode` (`0.0f` through `5.0f`). |
| `gradientAngleRadians` | `108` | `float` | Linear gradient angle in radians (`sizeof(DrawVertex) == 112` bytes). |

*(Note: `sizeof(DrawVertex)` is `112` bytes: `2 + 2 + 4 + 4 + 4 + 2 + 2 + 4 + 1 + 1 + 1 + 1 = 28` floats = `112` bytes.)*

### `holo::TextureId` & `holo::DrawCommand` (`Drawing/DrawCommand.h`)

```cpp
using TextureId = uint64_t;
inline constexpr TextureId kNoTexture = 0;
inline constexpr TextureId kFontAtlasTexture = 0xFFFFFFFFFFFFFFFEULL;

enum class DrawCommandKind : uint8_t {
    Triangles = 0,
    BackdropBlur = 1,
    PushLayer = 2,
    PopLayer = 3
};

struct DrawCommand {
    DrawCommandKind kind = DrawCommandKind::Triangles;
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    uint32_t vertexOffset = 0;
    Rect clipRect;
    TextureId textureId = kNoTexture;
    LayerEffectParams effect;
};
```

- **`Triangles`**: Draw `indexCount` indexed triangles starting at `indexOffset` (32-bit `uint32_t` indices) with scissor rectangle `clipRect` and bound texture `textureId` (`kNoTexture` binds a `1x1` opaque white texture, `kFontAtlasTexture` binds `Context::fontAtlas()`, and user IDs bind textures created on the backend).
- **`BackdropBlur`**: Blur the region `effect.bounds` of the current backdrop by `effect.blurRadius` and composite masked by `effect.radii` under `clipRect`.
- **`PushLayer` / `PopLayer`**: Begin and composite an isolated offscreen filter/opacity layer described by `effect`.

### `holo::ShapeStyle` (`Drawing/ShapeStyle.h`) & `holo::DrawList` (`Drawing/DrawList.h`)

```cpp
struct ShapeStyle {
    Brush background = Brush::none();
    CornerRadii radii;
    float borderWidth = 0.0f;
    Color borderColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    Shadow outerShadow;
    Shadow insetShadow;
    float opacity = 1.0f;
};

class DrawList {
public:
    void clear();
    void setViewportBounds(const Rect& bounds);

    void pushClipRect(const Rect& clipRect, bool intersectWithCurrent = true);
    void popClipRect();
    Rect currentClipRect() const;

    void pushTexture(TextureId textureId);
    void popTexture();
    TextureId currentTexture() const;

    void pushTransform(const Transform2D& localTransform);
    void popTransform();
    Transform2D currentTransform() const;

    void addFilledRect(const Rect& rect, const Color& color, const CornerRadii& radii = CornerRadii());
    void addFilledRect(const Rect& rect, const Brush& brush, const CornerRadii& radii = CornerRadii());
    void addBorderRect(
        const Rect& rect,
        float borderWidth,
        const Color& borderColor,
        const CornerRadii& radii = CornerRadii());
    void addShadow(const Rect& rect, const Shadow& shadow, const CornerRadii& radii = CornerRadii());
    void addStyledBox(const Rect& rect, const ShapeStyle& style);
    void addBackdropBlur(const Rect& rect, float blurRadius, const CornerRadii& radii = CornerRadii());
    void pushEffectLayer(const LayerEffectParams& effect);
    void popEffectLayer();

    void addTexturedRect(
        const Rect& rect,
        const Vec2& uvMin,
        const Vec2& uvMax,
        const Color& tint,
        TextureId textureId);
    void addTextLayout(
        const TextLayoutResult& layout,
        const Vec2& origin,
        const Color& color,
        const Shadow& textShadow = Shadow());
    void addTriangle(
        const DrawVertex& first,
        const DrawVertex& second,
        const DrawVertex& third);

    std::span<const DrawVertex> vertices() const;
    std::span<const uint32_t> indices() const;
    std::span<const DrawCommand> commands() const;
    bool isEmpty() const;
};
```

- **`addStyledBox(rect, style)`**: High-level composite primitive that emits, in exact CSS paint order:
  1. `style.outerShadow` (expanded quad padded by `blur * 1.5f + max(0, spread) + 2.0f`)
  2. `style.background` + `style.borderWidth` / `style.borderColor` (single combined SDF quad!)
  3. `style.insetShadow` (clipped to the interior rounded contour)

---

## 3. Typography & TrueType Engine (`Text/`)

HoloUI contains its own self-contained TrueType (`.ttf`) parser, contour flattener, analytical scanline/supersampled coverage rasterizer, dynamic shelf-packing RGBA8 font atlas, and multi-line UTF-8 text layout engine—requiring zero external libraries such as FreeType.

### `holo::Utf8` (`Text/Utf8.h`)

```cpp
struct Utf8 {
    static uint32_t decodeNext(std::string_view text, size_t& cursor);
};
```

Decodes the next Unicode codepoint (`U+0000`..`U+10FFFF`) from `text[cursor]` and advances `cursor`. Malformed byte sequences safely emit `U+FFFD` (replacement character) and advance by 1 byte without out-of-bounds reads.

### `holo::TrueTypeFont` & `holo::RasterizedGlyph` (`Text/TrueTypeFont.h`)

```cpp
struct RasterizedGlyph {
    int width = 0;
    int height = 0;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float advanceX = 0.0f;
    std::vector<uint8_t> coverage;
};

class TrueTypeFont {
public:
    bool loadFromMemory(std::span<const uint8_t> data);
    bool loadFromFile(std::string_view filePath);
    bool isValid() const;

    float scaleForPixelHeight(float pixelHeight) const;
    float ascent(float scale) const;
    float descent(float scale) const;
    float lineGap(float scale) const;

    uint32_t findGlyphIndex(uint32_t codepoint) const;
    float glyphAdvance(uint32_t glyphIndex, float scale) const;
    float kerningAdvance(uint32_t leftGlyph, uint32_t rightGlyph, float scale) const;

    RasterizedGlyph rasterizeGlyph(
        uint32_t glyphIndex,
        float scale,
        float emboldenPixels = 0.0f) const;
};
```

Supports `cmap` formats 4 and 12 (full Unicode BMP + astral planes), simple and compound glyphs (`glyf` with affine component matrices), `hmtx` horizontal metrics, `kern` pair tables, and synthetic subpixel emboldening for `fontWeight > 400`.

### `holo::FontAtlas`, `holo::FontMetrics` & `holo::AtlasGlyph` (`Text/FontAtlas.h`)

```cpp
struct FontMetrics {
    float ascent = 0.0f;
    float descent = 0.0f;
    float lineGap = 0.0f;
    float lineHeight = 0.0f;
};

struct AtlasGlyph {
    uint32_t glyphIndex = 0;
    Vec2 uvMin;
    Vec2 uvMax;
    Vec2 size;
    Vec2 bearing;
    float advanceX = 0.0f;
    bool hasGeometry = false;
};

class FontAtlas {
public:
    FontAtlas();

    bool addFontFromMemory(std::string_view familyName, std::span<const uint8_t> ttfBytes);
    bool addFontFromFile(std::string_view familyName, std::string_view filePath);
    bool hasFont(std::string_view familyName) const;

    FontMetrics metrics(std::string_view familyName, float fontSize) const;
    const AtlasGlyph& queryGlyph(
        std::string_view familyName,
        uint32_t codepoint,
        float fontSize,
        int fontWeight);
    float kerning(
        std::string_view familyName,
        uint32_t leftGlyphIndex,
        uint32_t rightGlyphIndex,
        float fontSize) const;

    int atlasWidth() const;
    int atlasHeight() const;
    std::span<const uint8_t> pixelsRgba8() const;
    uint64_t revision() const;
};
```

- Starts at `512 x 512` RGBA8 (`R = G = B = 255, A = coverage`) and automatically doubles dimensions while recalculating all cached glyph UVs whenever new glyphs exceed remaining shelf capacity.
- Increments `revision()` whenever a new glyph is rasterized or the atlas resizes; graphics backends compare `revision()` against `_uploadedAtlasRevision` so GPU texture uploads occur **only** on frames where unseen glyphs were added.

### `holo::TextStyle` (`Text/TextStyle.h`) & `holo::TextLayout` (`Text/TextLayout.h`)

```cpp
enum class TextAlign : uint8_t {
    Left = 0,
    Center = 1,
    Right = 2
};

struct TextStyle {
    std::string fontFamily = "default";
    float fontSize = 16.0f;
    int fontWeight = 400;
    float lineHeightMultiplier = 1.4f;
    float letterSpacing = 0.0f;
    TextAlign align = TextAlign::Left;
    Color color = Color(1.0f, 1.0f, 1.0f, 1.0f);
    Shadow textShadow;
    bool wrap = true;
    bool ellipsis = false;
    int lineClamp = 0;
    bool balance = false;
    TextDecoration decoration = TextDecoration::None;
    float underlineOffset = 2.0f;
    float decorationThickness = 1.0f;
    TextTransform transform = TextTransform::None;
    WhiteSpace whiteSpace = WhiteSpace::Normal;
    bool tabularNums = false;
    Brush gradientFill = Brush::none();
};

struct TextLineSpan {
    float minX = 0.0f;
    float maxX = 0.0f;
    float baselineY = 0.0f;
};

struct PositionedGlyph {
    uint32_t codepoint = 0;
    Rect quad;
    Vec2 uvMin;
    Vec2 uvMax;
    int lineIndex = 0;
    bool hasGeometry = false;
};

struct TextLayoutResult {
    std::vector<PositionedGlyph> glyphs;
    std::vector<TextLineSpan> lines;
    Vec2 measuredSize;
    int lineCount = 0;
    bool wasTruncated = false;
};

class TextLayout {
public:
    static TextLayoutResult build(
        FontAtlas& atlas,
        std::string_view utf8Text,
        const TextStyle& style,
        float maxWidth = 0.0f);
};
```

- **Word & Character Fallback Wrapping**: When `style.wrap == true` and `maxWidth > 0.0f`, breaks lines at whitespace boundaries, falling back to mid-word character breaking if a single unbroken token exceeds `maxWidth`.
- **Balanced Wrapping (`style.balance == true`)**: Binary-searches the minimal wrap width that preserves the optimal `lineCount`, evening out ragged multi-line titles (`text-wrap: balance`).
- **Truncation (`style.ellipsis` & `style.lineClamp`)**: When `lineClamp > 0` or `wrap == false` with `ellipsis == true`, trims overflowing glyphs on the final allowed line so `"..."` fits strictly within `maxWidth` and sets `wasTruncated = true`.
