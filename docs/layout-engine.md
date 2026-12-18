# Layout Engine

`holo::LayoutEngine` resolves styles, intrinsic content sizes, Flexbox tracks, CSS Grid placements, sticky offsets, CSS anchor positioning, and scroll clipping across every `LayoutNode` in one deterministic pass per frame.

---

## 1. Box Model & Node Geometry

Every node uses **CSS Border-Box sizing** (`width` / `height` include padding + borders):

- `borderBox`: Outer visual rectangle of the node (`padding + border + content`). Margins lie outside `borderBox`.
- `contentBox`: Inner box inset by `borderBox` minus borders and padding.
- `clipBox` / `hasClip`: Active ancestor clipping rectangle intersected down the subtree.
- `scrollOffset`: Applied scroll translation (`x`, `y`).
- `maxScroll`: Maximum scrollable overflow range (`contentExtent - contentBox`).

### Overflow Clipping Semantics
When a node sets `.overflow(Hidden)` or `.overflow(Scroll)`:
- Child nodes are clipped to the container's **padding box** (`borderBox` inset by borders), matching CSS so padding-area overlays/badges (like an input's eye icon placed in right padding) remain unclipped and interactive.
- The node's own text, text selection, and caret are clipped directly to `contentBox` so long strings never bleed into padding.

---

## 2. Flexbox Layout

Containers default to `DisplayMode::Flex`:
- **Direction**: `.flex(Row)` or `.flex(Column)` (defaults to `Column` for `window`/`scrollArea`/`box`).
- **Gaps**: `.gap(len)`, `.rowGap(len)`, `.columnGap(len)`.
- **Alignment**: `.justify(Start | Center | End | SpaceBetween | SpaceAround | SpaceEvenly)`, `.align(Stretch | Start | Center | End | Baseline)`, `.alignSelf(mode)`, `.placeItems(align)`, `.placeContent(justify)`.
- **Sizing & Wrapping**: `.grow(factor)`, `.shrink(factor)`, `.flexBasis(len)`, `.order(int)`, `.wrap(true | false)`.
- **Auto Dividers**: `.divide(widthLen, colorSpec)` automatically renders separators between non-absolute siblings.

Flex-shrink freezes items hitting zero/min bounds iteratively before redistributing remaining negative space so un-shrinkable items are never distorted.

---

## 3. CSS Grid & Subgrid

Enable Grid on any container via `.grid(columnsTemplate)`:

```cpp
holo::box(
    holo::style()
        .width(holo::percent(100))
        .grid(holo::repeat(holo::AutoFit, holo::minmax(holo::px(220), holo::fr(1.0f))))
        .gridRows(holo::repeat(2, holo::fr(1.0f)))
        .gridGap(12)
        .gridAutoFlowDense(true));
```

### Grid Templates & Track Units (`LayoutTypes.h`)
- `repeat(count, track)` — fixed track count (e.g., `repeat(3, fr(1.0f))`).
- `repeat(AutoFill, track)` / `repeat(AutoFit, track)` — responsive column wrapping based on available container width.
- `fr(weight)` — proportional remaining space track (works on both `grid(...)` columns and `gridRows(...)`).
- `minmax(minLen, maxTrack)` — bounded flexible tracks (`minmax(200, fr(1.0f))` or fixed bounds).
- `grid(Subgrid)` — aligns child items against parent track offsets cleanly.
- Item placement: `.column(startLine, endLine)` and `.row(startLine, endLine)` (1-based CSS line indices, e.g., `.column(1, 3)` spans 2 columns).

---

## 4. Positioning (`Relative`, `Absolute`, `Sticky` & Anchors)

### Position Modes
- **`Relative` (default)**: Flows normally inside parent Flex/Grid tracks; `.top`/`.left`/`.right`/`.bottom`/`.inset` offset visually relative to flow slot.
- **`Absolute`**: Taken out of normal flow; `.top`/`.right`/`.bottom`/`.left`/`.inset`/`.insetInline`/`.insetBlock` and `%` sizes resolve directly against the parent's **`borderBox`** (or viewport for overlay roots).
- **`Sticky`** (`.sticky()` / `.position(Sticky)`): Clamps inside `activeClip` when scrolling, and propagates `stickyDx`/`stickyDy` cleanly to descendant children.

### CSS Anchor Positioning
Attach popovers, badges, or floating labels directly to a named anchor anywhere in the tree:

```cpp
holo::button("Menu Trigger", holo::style().anchorName("menu-anchor"));

holo::box(
    holo::style()
        .position(holo::Absolute)
        .positionAnchor("menu-anchor")
        .positionArea(holo::End, holo::Start)
        .width(220));
    holo::text("Anchored below left edge");
holo::end();
```
Anchor resolution shifts both positioned subtrees and descendant `clipBox` bounds inside the viewport cleanly.

---

## 5. Scrolling, Snap & Container Queries

- **Scroll Controls**: `.overflow(Scroll)`, `.smoothScroll(true)` (exponential smoothing), `.scrollSnap(X | Y | Both)`, `.scrollSnapAlign(Start | Center | End)`, `.overscrollContain(true)`, `.scrollbarWidth(px)`, `.scrollbarColor(col)`, `.scrollbarGutterStable(true)`.
- **Container Queries**: Conditional rules (`widthBelow(px)`, `widthAbove(px)`, `heightBelow(px)`, `heightAbove(px)`) automatically re-evaluate when container dimensions change across resize or animation frames.
- **Z-Index & Hit Occlusion**: Explicit `.zIndex(int)` sorts sibling paint & reverse hit-test order. Interactive occluders and overlays mask background hover, clicks, scroll wheel events, and scrollbar dragging.
