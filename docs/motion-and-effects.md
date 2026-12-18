# Motion, Transforms & Visual Effects

`holo::MotionEngine` handles interpolation for property transitions, initial mounting transitions (`startingStyle`), FLIP layout/view transitions, keyframe animations, scroll-driven animations, 2D/2.5D transforms, and GPU layer filter pipelines.

---

## 1. Easing Curves & Physics Springs

Every transition and keyframe spec accepts an `EasingCurve`:
- **Built-in presets**: `Linear`, `Ease`, `EaseIn`, `EaseOut`, `EaseInOut`, `Spring`
- **Custom Cubic Bezier**: `holo::cubicBezier(x1, y1, x2, y2)`
- **Physics Damped Spring**: `holo::spring(stiffness = 180.0f, damping = 18.0f)`

```cpp
holo::style()
    .transition(0.25f, holo::spring(240.0f, 18.0f));
```

---

## 2. Transitions, Delays & Stagger

### Property Transitions
Animate state changes (`.hover(...)`, `.active(...)`, `.focus(...)`, `.checked(...)`, conditional `.when(...)`) smoothly:
- `.transition(durationSeconds, curve)` — animates `TransitionProperty::All`.
- `.transition(TransitionProperty::Background | ColorProp | BorderColor | Opacity | Transform | Radius | Width | Height | LayoutSize, durationSeconds, curve)` — target individual channels cleanly.
- `.transitionDelay(seconds)` — fixed delay before transition begins.
- `.stagger(secondsPerSibling)` — automatic cascade delay multiplied by sibling index (`siblingIndex * staggerSeconds`).

### Initial Mount Transitions (`startingStyle`)
Declare the entry visual state on mount when paired with `.transition(...)`:
```cpp
holo::style()
    .opacity(1.0f)
    .translate(0, 0)
    .startingStyle(holo::style().opacity(0.0f).translate(0, 12))
    .transition(0.2f, holo::EaseOut);
```

### Layout & View Transitions
- `.layoutTransition(durationSeconds, curve)`: Automatically animates position changes whenever Flex/Grid reflow moves a node (`FLIP` offset decay via `translate`).
- `.viewTransition("card-hero")`: Smoothly carries position continuity across matching keys in a view group.

---

## 3. Keyframe & Scroll-Driven Animations

### `@keyframes` (`holo::keyframes()`)
Define stops from `0.0f` to `1.0f` and attach them via `.animation(...)` (including inside `.hover(...)`):

```cpp
const holo::Keyframes pulse = holo::keyframes()
    .at(0.0f, holo::style().scale(1.0f).opacity(0.85f))
    .at(0.5f, holo::style().scale(1.06f).opacity(1.0f))
    .at(1.0f, holo::style().scale(1.0f).opacity(0.85f));

holo::box(
    holo::style()
        .width(80).height(80)
        .background("#ff6a00")
        .animation(pulse, 1.4f, holo::Infinite, holo::EaseInOut));
holo::end();
```
Pass `iterationCount = holo::Infinite` (`-1`) or a positive repeat count (`1`, `2`, ...). Optional playback modifiers:
- `.animationDelay(seconds)` — pause before keyframe playback starts
- `.animationDirection(AnimationDirection::Normal | Reverse | Alternate | AlternateReverse)`
- `.animationFillMode(AnimationFillMode::None | Forwards | Backwards | Both)`

### Scroll-Driven Animations
Bind a `Keyframes` timeline directly to the nearest scrollable ancestor's scroll progress (`0.0f`..`1.0f`):
```cpp
holo::style().scrollDriven(heroParallaxFrames, 400.0f /* optional max range; 0 = maxScroll.y */);
```

---

## 4. Transforms & 2.5D Perspective

- `.translate(dx, dy)` / `.translateX(dx)` / `.translateY(dy)` — supports `Length` units (`px`, `%`, etc.)
- `.scale(factor)` / `.scale(scaleX, scaleY)` / `.scaleX(factor)` / `.scaleY(factor)`
- `.rotate(degrees)`
- `.rotateX(degrees)` / `.rotateY(degrees)` / `.skew(degX, degY)` / `.perspective(pixels)`
- `.origin(AlignMode::Center | Start | End)` — pivot for scale/rotation/skew transformations (also rotates/transforms pointer hit-test boxes).

---

## 5. Layer Effects, Filters, Backdrop Blur & Reduced Motion

- **Backdrop Blur**: `.backdropBlur(radiusPx)` blurs rendered content behind a translucent card/modal (sourced from UI drawn behind it or a host `setBackdropTexture(...)` game scene texture).
- **Post-Layer Filters & Compositing**: Setting any filter/mask/blend or non-unit opacity on a container with children isolates the subtree into an offscreen render target via `RenderPlanner`:
  - `.blur(radiusPx)`
  - `.brightness(factor)` (`1.0f` = normal)
  - `.grayscale(0..1)`
  - `.saturate(factor)` (`1.0f` = normal)
  - `.contrast(factor)` (`1.0f` = normal)
  - `.hueRotate(degrees)`
  - `.sepia(0..1)`
  - `.invert(0..1)`
  - `.maskFade(topPx, bottomPx)` — smooth vertical alpha feathering at scroll/panel edges
  - `.blendMode(BlendMode::Normal | Multiply | Screen | Overlay)`
- **Reduced Motion**: Set `ui.setReducedMotion(true)` (or sync OS preference via `ui.syncWithSystemSettings()`) to skip property/layout transitions and non-scroll-driven keyframe durations automatically, while allowing `.when(holo::reducedMotion, ...)` style overrides.
