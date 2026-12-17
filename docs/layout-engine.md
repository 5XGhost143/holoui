# Layout Engine API Reference

This page documents HoloUI's layout algorithms, layout style enums/helpers in `Style/LayoutTypes.h`, and the low-level `LayoutEngine` (`Layout/LayoutEngine.h`) and `LayoutNode` (`Layout/LayoutNode.h`) APIs.

---

## 1. Box Model (`box-sizing: border-box`)

Every element in HoloUI strictly uses **`border-box`** sizing, matching modern CSS resets (`*, *::before, *::after { box-sizing: border-box; }`):

- `width(...)` and `height(...)` specify the outer **border-box** dimensions (`content + padding + borderWidth * 2`).
- `contentBox` is inset from `borderBox` by `padding + borderWidth` on each edge.
- `margin` surrounds `borderBox` and separates sibling items (margins do **not** collapse unpredictably as in legacy CSS block flow; spacing is explicit and predictable).
- **Horizontal Centering (`margin: 0 auto`)**: Setting `.margin(0, holo::Auto)` or `.marginInline(holo::Auto)` on an element whose resolved width is narrower than its parent's content width centers the element horizontally inside the parent. Setting both vertical margins to `holo::Auto` centers vertically when excess vertical space is available.
- **Min/Max & Aspect Ratio**:
  - `minWidth`, `maxWidth`, `minHeight`, and `maxHeight` clamp both intrinsic and explicit sizes (`min` wins over `max` if `min > max`, matching CSS).
  - `aspectRatio(w / h)`: When `width` is resolved and `height` is unset (`Auto`), computes `height = width / aspectRatio`. When `height` is resolved and `width` is unset, computes `width = height * aspectRatio`.
- **Visibility**:
  - `.visible(false)` sets `DisplayMode::None` / `visible = false`: the node and its entire subtree occupy zero layout space and emit zero draw commands.

---

## 2. Flexbox Layout

Enable Flexbox on any container via `.flex(direction)` (`FlexDirection::Column` is the default on `window`, `box`, and `scrollArea`).

### Flexbox Enums & Constants (`Style/LayoutTypes.h`)

```cpp
enum class DisplayMode : uint8_t {
    Flex = 0,
    Grid = 1,
    None = 2
};

enum class FlexDirection : uint8_t {
    Row = 0,
    Column = 1
};

inline constexpr FlexDirection Row = FlexDirection::Row;
inline constexpr FlexDirection Column = FlexDirection::Column;

enum class JustifyContent : uint8_t {
    Start = 0,
    Center,
    End,
    SpaceBetween,
    SpaceAround,
    SpaceEvenly
};

inline constexpr JustifyContent Start = JustifyContent::Start;
inline constexpr JustifyContent End = JustifyContent::End;
inline constexpr JustifyContent SpaceBetween = JustifyContent::SpaceBetween;
inline constexpr JustifyContent SpaceAround = JustifyContent::SpaceAround;
inline constexpr JustifyContent SpaceEvenly = JustifyContent::SpaceEvenly;

enum class AlignMode : uint8_t {
    Stretch = 0,
    Start,
    Center,
    End
};

inline constexpr AlignMode Stretch = AlignMode::Stretch;
inline constexpr AlignMode Center = AlignMode::Center;
```

### Flexbox `Style` Methods

| Container Method | CSS Equivalent | Default | Description |
| --- | --- | --- | --- |
| `.flex(holo::Row)` / `.flex(holo::Column)` | `display: flex; flex-direction: ...` | `Column` | Sets main axis to horizontal (`Row`) or vertical (`Column`). |
| `.gap(len)` | `gap` | `0px` | Sets both `rowGap` and `columnGap` between adjacent flex lines and items. |
| `.rowGap(len)` | `row-gap` | `0px` | Vertical spacing between rows or column items. |
| `.columnGap(len)` | `column-gap` | `0px` | Horizontal spacing between columns or row items. |
| `.justify(mode)` | `justify-content` | `Start` | Distributes remaining free space along the main axis (`Start`, `Center`, `End`, `SpaceBetween`, `SpaceAround`, `SpaceEvenly`). |
| `.align(mode)` | `align-items` | `Stretch` | Aligns items along the cross axis (`Stretch` expands items without an explicit cross size to fill the line's cross size; `Start`, `Center`, `End` preserve intrinsic cross size). |
| `.placeItems(align)` / `.placeContent(justify)` | `place-items` / `place-content` | - | Shorthands setting alignment and distribution cleanly. |
| `.divide(width, color)` | Tailwind `divide-x` / `divide-y` | unset | Automatically draws divider hairlines between consecutive visible children along the container's axis. |
| `.wrap(enabled)` | `flex-wrap: wrap` | `false` | When `true`, breaks items onto multiple flex lines whenever adding the next item would exceed the container's main-axis content size. |

| Child Item Method | CSS Equivalent | Default | Description |
| --- | --- | --- | --- |
| `.grow(weight)` | `flex-grow` | `0.0f` | Proportion of positive free main-axis space absorbed by this item. |
| `.shrink(weight)` | `flex-shrink` | `1.0f` | Proportion of overflow shrinkage absorbed when items exceed container size (automatically disabled along the scroll axis of `OverflowMode::Scroll` containers). |
| `.alignSelf(mode)` | `align-self` | *unset* | Overrides the parent container's `.align(...)` mode for this specific child. |

```cpp
holo::box(
    holo::style()
        .flex(holo::Row)
        .gap(12)
        .justify(holo::SpaceBetween)
        .align(holo::Center)
        .wrap(true));
holo::button("Back");
holo::box(holo::style().grow(1));
holo::end();
holo::button("Continue");
holo::end();
```

---

## 3. CSS Grid Layout

Enable CSS Grid on any container via `.grid(...)`. Supports fixed pixel/percentage/unit tracks, fractional `fr` tracks, `minmax()` constraints, fixed-count `repeat(N, ...)`, responsive `repeat(holo::AutoFill, ...)`, explicit 1-based column/row line spans, and `holo::Subgrid`.

### Grid Types & Builders (`Style/LayoutTypes.h`)

```cpp
struct AutoFillTag {};
inline constexpr AutoFillTag AutoFill{};

struct SubgridTag {};
inline constexpr SubgridTag Subgrid{};

enum class TrackUnit : uint8_t {
    Fixed = 0,
    Fraction,
    MinMax
};

struct GridTrack {
    TrackUnit unit = TrackUnit::Fraction;
    Length minLength = Length::px(0.0f);
    Length maxLength = Length::px(0.0f);
    float fraction = 1.0f;
};

struct GridTemplate {
    std::vector<GridTrack> tracks;
    bool autoFill = false;
    bool subgrid = false;
    GridTrack repeatedTrack;
};

GridTrack fr(float weight);
GridTrack minmax(const Length& minimum, const GridTrack& maximum);
GridTrack minmax(const Length& minimum, const Length& maximum);
GridTemplate repeat(int count, const GridTrack& track);
GridTemplate repeat(AutoFillTag, const GridTrack& track);
```

### Grid `Style` Methods

| Method | CSS Equivalent | Description |
| --- | --- | --- |
| `.grid(holo::repeat(3, holo::fr(1)))` | `display: grid; grid-template-columns: repeat(3, 1fr)` | Creates a 3-column equal-width grid. |
| `.grid(holo::repeat(holo::AutoFill, holo::minmax(200, holo::fr(1))))` | `grid-template-columns: repeat(auto-fill, minmax(200px, 1fr))` | Automatically computes how many `>= 200px` columns fit inside the container width (accounting for `columnGap`) and stretches them equally to fill remaining space. |
| `.grid(holo::repeat(holo::AutoFit, holo::minmax(200, holo::fr(1))))` | `grid-template-columns: repeat(auto-fit, minmax(200px, 1fr))` | Fits as many columns as available and collapses unused trailing tracks. |
| `.gridAutoFlowDense(true)` | `grid-auto-flow: dense` | Packs smaller grid items into earlier unoccupied gaps left by wide spans. |
| `.grid(GridTemplate{tracks})` | `grid-template-columns: 240px 1fr 2fr` | Custom mixed track vector (combine `GridTrack{TrackUnit::Fixed, 240, 240, 0}` with `holo::fr(1)` and `holo::fr(2)`). |
| `.grid(holo::Subgrid)` | `grid-template-columns: subgrid` | Inherits the resolved column track offsets and widths spanned by this child directly from its parent Grid container. |
| `.gridGap(len)` | `gap` / `grid-gap` | Sets both row and column gap between grid cells. |
| `.column(startLine, endLine)` | `grid-column: startLine / endLine` | Places a grid item across 1-based CSS grid lines `[startLine, endLine)`. For example, `.column(1, 3)` spans columns 1 and 2 (2 tracks wide). Clamped safely to active column count. |
| `.row(startLine, endLine)` | `grid-row: startLine / endLine` | Places a grid item across 1-based CSS row lines `[startLine, endLine)`. Items without explicit placement auto-place into the next unoccupied cell in row-major order. |

```cpp
holo::box(
    holo::style()
        .grid(holo::repeat(holo::AutoFill, holo::minmax(220, holo::fr(1))))
        .gridGap(16));

holo::box(holo::style().column(1, 3).padding(16).radius(12).background(holo::var("surface")));
holo::text("Hero Summary Card (Spans 2 Columns)");
holo::end();

for (int i = 0; i < 4; i++) {
    holo::box(holo::style().padding(16).radius(12).background(holo::var("surface")));
    holo::text("Metric Tile");
    holo::end();
}

holo::end();
```

---

## 4. Positioning, Layering (`zIndex`), and Overflow

### Enums & Constants (`Style/LayoutTypes.h`)

```cpp
enum class PositionMode : uint8_t {
    Relative = 0,
    Absolute = 1,
    Sticky = 2
};

inline constexpr PositionMode Relative = PositionMode::Relative;
inline constexpr PositionMode Absolute = PositionMode::Absolute;
inline constexpr PositionMode Sticky = PositionMode::Sticky;

enum class OverflowMode : uint8_t {
    Visible = 0,
    Hidden = 1,
    Scroll = 2
};

inline constexpr OverflowMode Visible = OverflowMode::Visible;
inline constexpr OverflowMode Hidden = OverflowMode::Hidden;
inline constexpr OverflowMode Scroll = OverflowMode::Scroll;
```

### Positioning Semantics

- **`PositionMode::Relative` (default)**: Participates in normal Flexbox or Grid flow. If `top`, `left`, `right`, or `bottom` are specified on a `Relative` element, they offset the element visually from its normal flow slot (`top` beats `bottom`; `left` beats `right`).
- **`PositionMode::Absolute`**: Removes the element from normal Flexbox/Grid flow so sibling items ignore it. Anchors directly against the **parent container's border-box** (or the viewport if declared at the root level). Supports `.inset(v)`, `.insetInline(h)`, and `.insetBlock(v)`.
- **`PositionMode::Sticky` (`.sticky()`)**: Participates in normal flow and pins smoothly to `.top(...)` / `.left(...)` within its scrollable ancestor bounds during scroll.
- **Anchor Positioning (`.anchorName(id)`, `.positionAnchor(target)`, `.positionArea(vertical, horizontal)`)**: Pins tooltips, dropdowns, and popovers relative to another named node's resolved `borderBox` with automatic viewport edge flipping and clamping.
- **`.zIndex(int layerIndex)` & `.pointerEvents(bool)`**: Controls paint and hit-test stacking order among siblings; setting `.pointerEvents(false)` makes overlays click-through.

### Overflow, Scroll & Interaction Semantics

- **`OverflowMode::Visible` (default)**: Descendants and shadows extending outside the container's border-box remain visible.
- **`OverflowMode::Hidden`**: Intersects the hardware scissor clip rectangle with the container's border-box for all descendants.
- **`OverflowMode::Scroll`**: Clips descendants to the container's border-box, suppresses automatic `flexShrink` compression along the scroll axis, computes `contentExtent` and `maxScroll`, offsets child positions by `-scrollOffset`, and accepts mouse-wheel scrolling (with `.smoothScroll(true)`, `.scrollSnap(ScrollSnapType)`, `.scrollSnapAlign(AlignMode)`, `.overscrollContain(true)`, `.scrollbarWidth(px)`, `.scrollbarColor(color)`, and `.scrollbarGutterStable(true)`).
- **`.objectFit(ObjectFit)` & `.userSelect(bool)`**: Controls media aspect containment (`Fill`, `Contain`, `Cover`) on `holo::image(...)` and text selection permission.

---

## 5. Responsive Container Queries

Any element can adapt its layout or appearance dynamically based on the available width or height of its enclosing container (or the viewport for root nodes):

```cpp
holo::box(
    holo::style()
        .flex(holo::Row)
        .gap(16)
        .when(holo::widthBelow(640), holo::style().flex(holo::Column).gap(10)));
```

Available responsive predicates:
- `holo::widthBelow(float pixels)` (`containerWidth < pixels`)
- `holo::widthAbove(float pixels)` (`containerWidth > pixels`)
- `holo::heightBelow(float pixels)` (`containerHeight < pixels`)
- `holo::heightAbove(float pixels)` (`containerHeight > pixels`)
- `holo::notWhen(condition)` (negates any predicate)

Because HoloUI evaluates container queries against the **parent container's resolved content box** during top-down layout traversal, components respond cleanly to both window resizing and split-pane/sidebar width changes.

---

## 6. Low-Level `LayoutEngine` & `LayoutNode` API

Applications can inspect computed widget rectangles after `ui.endFrame()` via `ui.layout().nodes()`, or instantiate `holo::LayoutEngine` standalone in headless tools and unit tests.

### `holo::LayoutNode` (`Layout/LayoutNode.h`)

```cpp
using NodeId = int32_t;
inline constexpr NodeId kInvalidNode = -1;

struct NodeInteractionFlags {
    bool hovered = false;
    bool active = false;
    bool focused = false;
    bool focusVisible = false;
    bool disabled = false;
    bool checked = false;
    bool hasFocusedChild = false;
    bool hasHoveredChild = false;
    bool hasActiveChild = false;
};

enum class NodeVisualOverlay : uint8_t {
    None = 0,
    Checkmark,
    Caret
};

struct LayoutNode {
    uint64_t stableKey = 0;
    WidgetType widgetType = WidgetType::Box;
    NodeId parent = kInvalidNode;
    std::vector<NodeId> children;

    Style defaultStyle;
    Style declaredStyle;
    ComputedStyle computed;
    NodeInteractionFlags flags;

    std::string textContent;
    Vec2 intrinsicContentSize;
    TextureId imageTexture = kNoTexture;
    NodeVisualOverlay overlay = NodeVisualOverlay::None;
    float caretOffsetX = 0.0f;

    Vec2 scrollOffset;
    Vec2 maxScroll;
    Vec2 contentExtent;

    Rect borderBox;
    Rect contentBox;
    Rect clipBox;
    bool hasClip = false;

    std::vector<float> resolvedGridTrackOffsets;
    std::vector<float> resolvedGridTrackWidths;
};
```

### `holo::LayoutEngine` (`Layout/LayoutEngine.h`)

```cpp
class LayoutEngine {
public:
    void clear();

    NodeId addNode(
        NodeId parent,
        WidgetType widgetType,
        const Style& declaredStyle,
        uint64_t stableKey = 0,
        const Style& defaultStyle = Style());

    LayoutNode& node(NodeId id);
    const LayoutNode& node(NodeId id) const;
    std::span<const LayoutNode> nodes() const;
    std::span<LayoutNode> nodesMutable();

    void compute(
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store,
        FontAtlas& fontAtlas);
};
```

- **`clear()`**: Clears all nodes from the previous frame while keeping `_nodes` vector capacity allocated.
- **`addNode(parent, widgetType, declaredStyle, stableKey, defaultStyle)`**: Appends a node, links it to `parent` (if `parent != kInvalidNode`), and returns its 0-based `NodeId`.
- **`compute(viewportSize, rootFontSize, store, fontAtlas)`**: Resolves styles, measures intrinsic content and wrapped text dimensions, solves Flexbox/Grid/Absolute geometry for every root node and subtree, clamps `scrollOffset` to `[0, maxScroll]`, and propagates scrolled screen-space `borderBox`, `contentBox`, and `clipBox` rectangles.
