# Motion, Transforms & Visual Effects API Reference

This page documents 2D affine transforms, property transitions, `@keyframes` animations, easing curves and physics springs (`Motion/Easing.h`, `Motion/MotionEngine.h`, `Style/Style.h`), and GPU visual effects (`backdropBlur`, `blur`, `brightness`, `grayscale`, and opacity isolation groups).

---

## 1. 2D Transforms

Every widget supports hardware-accelerated 2D translation, scaling, rotation, and pivot origin without disturbing neighboring Flexbox/Grid layout slots (matching CSS `transform` and `transform-origin`).

### Transform `Style` Methods

```cpp
Style translate(const Length& dx, const Length& dy) const;
Style scale(float uniformFactor) const;
Style scale(float scaleX, float scaleY) const;
Style rotate(float angleDegrees) const;
Style rotateX(float angleDegrees) const;
Style rotateY(float angleDegrees) const;
Style skew(float degX, float degY) const;
Style perspective(float distancePixels) const;
Style origin(AlignMode transformOrigin) const;
```

| Method | CSS Equivalent | Default | Description |
| --- | --- | --- | --- |
| `.translate(dx, dy)` | `translate: dx dy` | `(0px, 0px)` | Offsets the element in 2D. Supports pixels, percentages (resolved relative to the element's own border-box width and height, e.g., `translate(holo::percent(-50), holo::percent(-50))`), `em`, `rem`, `vw`, `vh`, and `calc()`. |
| `.scale(factor)` | `scale: factor` | `(1.0f, 1.0f)` | Uniformly scales the element around its transform origin. |
| `.scale(sx, sy)` | `scale: sx sy` | `(1.0f, 1.0f)` | Non-uniformly scales X and Y axes around the transform origin. |
| `.rotate(degrees)` | `rotate: deg` | `0.0f` | Rotates clockwise by `degrees` around the transform origin. Because HoloUI evaluates rounded rectangles via local-coordinate SDFs in the fragment shader, rotated edges remain razor-sharp and antialiased at every angle. |
| `.rotateX(deg)` / `.rotateY(deg)` | `rotateX(...)` / `rotateY(...)` | `0.0f` | Applies 3D foreshortening projection around horizontal/vertical axes. |
| `.skew(degX, degY)` | `skew(degX, degY)` | `(0, 0)` | Applies affine X/Y shear distortion around the transform origin. |
| `.perspective(distancePixels)` | `perspective` | `0.0f` | Sets projection depth distance in pixels. |
| `.origin(mode)` | `transform-origin` | `holo::Center` | Selects the pivot point within the element's border-box: `holo::Center` (`50% 50%`), `holo::Start` (`0% 0%` top-left), `holo::End` (`100% 100%` bottom-right), or `holo::Stretch` (`50% 50%`). |

Transforms compose hierarchically: transforming a parent `box` or `window` transforms all child shapes, borders, shadows, images, and text glyphs together as a single rigid coordinate space via `DrawList::pushTransform(Transform2D)`.

---

## 2. Easing Curves & Physics Springs (`Motion/Easing.h`)

```cpp
enum class EasingKind : uint8_t {
    Linear = 0,
    Ease,
    EaseIn,
    EaseOut,
    EaseInOut,
    CubicBezier,
    Spring
};

inline constexpr EasingKind Linear = EasingKind::Linear;
inline constexpr EasingKind Ease = EasingKind::Ease;
inline constexpr EasingKind EaseIn = EasingKind::EaseIn;
inline constexpr EasingKind EaseOut = EasingKind::EaseOut;
inline constexpr EasingKind EaseInOut = EasingKind::EaseInOut;
inline constexpr EasingKind Spring = EasingKind::Spring;

struct EasingCurve {
    EasingKind kind = EasingKind::Ease;
    float p1 = 0.25f;
    float p2 = 0.1f;
    float p3 = 0.25f;
    float p4 = 1.0f;

    constexpr EasingCurve() = default;
    constexpr EasingCurve(EasingKind preset);
    constexpr EasingCurve(EasingKind customKind, float a, float b, float c, float d);

    float evaluate(float t) const;
};

EasingCurve cubicBezier(float x1, float y1, float x2, float y2);
EasingCurve spring(float stiffness = 180.0f, float damping = 18.0f);
```

### Preset & Custom Easing Functions

| Easing Expression | Mathematical Definition |
| --- | --- |
| `holo::Linear` | Identity progression `f(t) = t`. |
| `holo::Ease` | CSS default cubic-bezier `(0.25, 0.10, 0.25, 1.00)`. |
| `holo::EaseIn` | CSS ease-in cubic-bezier `(0.42, 0.00, 1.00, 1.00)`. |
| `holo::EaseOut` | CSS ease-out cubic-bezier `(0.00, 0.00, 0.58, 1.00)`. |
| `holo::EaseInOut` | CSS ease-in-out cubic-bezier `(0.42, 0.00, 0.58, 1.00)`. |
| `holo::cubicBezier(x1, y1, x2, y2)` | Arbitrary Newton-Raphson / bisection solved CSS `cubic-bezier(x1, y1, x2, y2)`. Supports `y1, y2` outside `[0, 1]` for anticipation and overshoot curves. |
| `holo::spring(stiffness, damping)` | Analytical damped harmonic oscillator (underdamped, critically damped, and overdamped regimes) normalized to start at `0.0f` and settle cleanly at `1.0f`. Lower `damping` (e.g., `holo::spring(260.0f, 12.0f)`) produces natural elastic overshoot. |

---

## 3. Property Transitions

Transitions smoothly animate style changes whenever a widget enters or leaves `:hover`, `:active`, `:focus`, `:checked`, `.when(...)`, theme switches, or dynamic application state updates.

```cpp
enum class TransitionProperty : uint8_t {
    All = 0,
    Background,
    ColorProp,
    BorderColor,
    Opacity,
    Transform
};

inline constexpr TransitionProperty All = TransitionProperty::All;
inline constexpr TransitionProperty Background = TransitionProperty::Background;

Style transition(
    float durationSeconds,
    const EasingCurve& curve = EasingCurve(EasingKind::Ease)) const;

Style transition(
    TransitionProperty property,
    float durationSeconds,
    const EasingCurve& curve = EasingCurve(EasingKind::Ease)) const;

Style transitionDelay(float delaySeconds) const;
Style stagger(float delayPerSiblingSeconds) const;
Style layoutTransition(
    float durationSeconds,
    const EasingCurve& curve = EasingCurve(EasingKind::EaseOut)) const;
Style viewTransition(std::string_view groupName) const;
Style startingStyle(const Style& initialStyle) const;
```

- **Modern Motion Controls**:
  - **`.startingStyle(initialStyle)`**: Sets initial mount-frame CSS `@starting-style` properties so nodes smoothly animate from `initialStyle` upon first appearance.
  - **`.transitionDelay(seconds)` & `.stagger(perSiblingSeconds)`**: Delays transition starts uniformly or staggered across consecutive siblings (`index * perSiblingSeconds`).
  - **`.layoutTransition(duration, curve)`**: FLIP-style automatic interpolation whenever a node's resolved position or size changes between frames.
  - **`ui.setReducedMotion(bool)` / `holo::reducedMotion`**: Respects `prefers-reduced-motion` by collapsing animated transitions and keyframe animations immediately when enabled.

- **Animated Channels**:
  - `TransitionProperty::Background` (`holo::Background`): Interpolates solid background colors, linear/radial gradient stop colors and angles, corner radii, and outer drop shadow offset/blur/spread/color.
  - `TransitionProperty::ColorProp`: Interpolates foreground text `color`.
  - `TransitionProperty::BorderColor`: Interpolates `borderColor`.
  - `TransitionProperty::Opacity`: Interpolates element `opacity`.
  - `TransitionProperty::Transform`: Interpolates `translate`, `scale`, and `rotate` simultaneously.
  - `TransitionProperty::All` (`holo::All`, used by `.transition(duration, curve)`): Enables smooth transitions across all channels above.
- **Seamless Mid-Flight Retargeting**: If a user un-hovers a button halfway through a `0.25s` hover transition, `MotionEngine` captures the exact instantaneous interpolated value as the new start value rather than snapping or popping.
- **Multiple Per-Property Transitions**: Chain `.transition(...)` multiple times on the same `Style` to configure distinct durations or easing curves per channel:

```cpp
const auto interactiveCard = holo::style()
    .background("#1e1e2e")
    .border(1, "#334155")
    .transition(holo::Background, 0.30f, holo::EaseOut)
    .transition(holo::TransitionProperty::Transform, 0.22f, holo::spring(240.0f, 15.0f))
    .hover(holo::style().background("#28283d").translate(0, -3).scale(1.02f));
```

---

## 4. Keyframe Animations (`@keyframes`)

Create multi-stop timeline animations using `holo::keyframes()` and attach them to any `Style` via `.animation(...)`:

```cpp
inline constexpr int Infinite = -1;

class Keyframes {
public:
    struct Stop {
        float progress = 0.0f;
        Style frameStyle;
    };

    Keyframes at(float progress, const Style& frameStyle) const;
    const std::vector<Stop>& stops() const;
};

Keyframes keyframes();

Style Style::animation(
    const Keyframes& keyframesValue,
    float durationSeconds,
    int iterationCount = 1,
    const EasingCurve& curve = EasingCurve(EasingKind::EaseInOut)) const;

Style Style::scrollDriven(const Keyframes& keyframesValue, float maxScrollRange = 0.0f) const;
```

- **`keyframes().at(progress, frameStyle)`**: Adds a keyframe stop at normalized timeline position `progress` in `[0.0f, 1.0f]` (`0.0f` = `0%`, `0.5f` = `50%`, `1.0f` = `100%`). Stops are automatically sorted by ascending `progress`.
- **`durationSeconds`**: Duration of a single cycle (`1.0f` = 1 second).
- **`iterationCount`**: Number of cycles to play (`1` default), or `holo::Infinite` (`-1`) for continuous looping.
- **`curve`**: Segment easing curve applied between consecutive keyframe stops (`holo::EaseInOut` default).
- **`.scrollDriven(keyframes, maxScrollRange)`**: Drives the keyframe timeline strictly from the nearest enclosing scrollable container's normalized scroll offset `[0.0f, 1.0f]` (CSS `animation-timeline: scroll()`).

```cpp
const auto pulse = holo::keyframes()
    .at(0.0f, holo::style().opacity(1.0f).scale(1.0f))
    .at(0.5f, holo::style().opacity(0.35f).scale(0.90f))
    .at(1.0f, holo::style().opacity(1.0f).scale(1.0f));

holo::box(
    holo::style()
        .width(14)
        .height(14)
        .radius(999)
        .background("#22c55e")
        .animation(pulse, 1.5f, holo::Infinite));
holo::end();
```

---

## 5. `holo::MotionEngine` (`Motion/MotionEngine.h`)

Owned automatically by `holo::Context` and stepped during `Context::endFrame()`. Keyed by each `LayoutNode`'s 64-bit `stableKey`, pruning stale entries automatically when widgets disappear for more than 2 frames.

```cpp
class MotionEngine {
public:
    void step(
        std::span<LayoutNode> nodes,
        float deltaSeconds,
        uint64_t frameIndex,
        const Vec2& viewportSize,
        float rootFontSize,
        const StyleStore& store);
};
```

---

## 6. Visual Effects: Glassmorphism, Filters & Opacity Groups

HoloUI implements real GPU render-pass effects across the core `RenderPlanner` and optional adapters (`VulkanBackend`, `D3D11Backend`).

### Backdrop Blur (`.backdropBlur(radiusPixels)`)

Applies a real-time two-pass separable 9-tap Gaussian blur (`horizontal` -> `vertical`) to the pixels behind the widget and composites the blurred result back onto the render target through an antialiased rounded-rectangle SDF mask matching the element's `.radius(...)`.

```cpp
const auto glassPanel = holo::style()
    .padding(20)
    .radius(18)
    .background(holo::rgba(24, 24, 38, 0.68f))
    .backdropBlur(18.0f)
    .border(1, holo::rgba(255, 255, 255, 0.14f));
```

#### How Backends Sample the Scene Backdrop
- **Direct3D 11**: Automatically copies the active render target behind the UI—or samples a user-supplied scene texture if `backend.setBackdropTexture(texId)` was called.
- **Vulkan**: Call `backend.setBackdropTexture(texId)` with a copy or resolve of your 3D scene's color buffer before rendering UI panels that blur the external 3D scene. Furthermore, when UI layers are nested or when `VulkanBackend::prepareFrame(cmd)` executes offscreen passes, HoloUI composites the blurred texture cleanly with rounded SDF masking.

### Element Filters (`.blur(...)`, `.brightness(...)`, `.grayscale(...)`) & Opacity Groups

Defined via `LayerEffectParams` (`Drawing/DrawCommand.h`):

```cpp
struct LayerEffectParams {
    Rect bounds;
    CornerRadii radii;
    float opacity = 1.0f;
    float blurRadius = 0.0f;
    float brightness = 1.0f;
    float grayscale = 0.0f;
    float saturate = 1.0f;
    float contrast = 1.0f;
    float hueRotateDegrees = 0.0f;
    float sepia = 0.0f;
    float invert = 0.0f;
    float maskFadeTop = 0.0f;
    float maskFadeBottom = 0.0f;
    ClipShape clipShape = ClipShape::None;
    BlendMode blendMode = BlendMode::Normal;

    constexpr bool requiresIsolation(bool hasChildren) const;
};
```

Whenever a widget declares:
- `.blur(r)` with `r > 0.01f`, `.brightness(b != 1.0f)`, `.grayscale(g > 0.001f)`, `.saturate(s != 1.0f)`, `.contrast(c != 1.0f)`, `.hueRotate(deg)`, `.sepia(s > 0.001f)`, `.invert(i > 0.001f)`, `.maskFade(top, bottom)`, `.clipCircle()` / `.clipPath(...)`, `.blendMode(...)`, **or**
- `.opacity(a)` with `a < 0.999f` on a container that has child widgets (`requiresIsolation(true)`),

`Context` automatically wraps the widget and its entire descendant subtree in a `DrawCommandKind::PushLayer` / `DrawCommandKind::PopLayer` pair:

1. **`PushLayer`** redirects rendering into a pooled offscreen RGBA8 render target cleared to `(0, 0, 0, 0)` using premultiplied-alpha blending. This guarantees **CSS Group Opacity** (overlapping children inside an `opacity(0.5f)` container do not bleed through one another).
2. **`PopLayer`** optionally runs the two-pass Gaussian blur on the offscreen layer (`blurRadius > 0`), applies `brightness` scaling, Rec. 709 `grayscale` desaturation, and group `opacity` modulation in the effect shader, and composites the isolated layer back into the parent target.
3. Layer render targets are pooled inside each backend and reused across frames with zero per-frame GPU texture allocations.
