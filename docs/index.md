# HoloUI Documentation

HoloUI is a zero-configuration, dependency-free C++20 user interface library designed to embed directly into an existing rendering pipeline. The core library owns neither a window nor a graphics device: it computes layout, typography, animations, and signed-distance-field (SDF) geometry into a platform-independent `holo::DrawList`, while lightweight per-API backends render those draw commands using the host application's graphics objects.

## Supported Platforms and Graphics Backends

CMake automatically detects the target operating system and compiles only the graphics backends supported on that platform:

| Platform | OpenGL 3.3+ | Vulkan 1.1+ | Direct3D 11 | Direct3D 12 |
| --- | --- | --- | --- | --- |
| **Linux** | `holo::OpenGLBackend` (`HOLO_HAS_OPENGL`) | `holo::VulkanBackend` (`HOLO_HAS_VULKAN`) | Not compiled | Not compiled |
| **Windows** | `holo::OpenGLBackend` (`HOLO_HAS_OPENGL`) | `holo::VulkanBackend` (`HOLO_HAS_VULKAN`) | `holo::D3D11Backend` (`HOLO_HAS_D3D11`) | `holo::D3D12Backend` (`HOLO_HAS_D3D12`) |

No CMake options, preprocessor flags, external third-party packages, or configuration files are required.

---

## CMake Integration

Add the HoloUI repository directory via `add_subdirectory()` and link against `HoloUI` (or the namespaced alias `holo::HoloUI`):

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApplication LANGUAGES CXX)

add_subdirectory(external/holo)

add_executable(MyApplication src/main.cpp)
target_link_libraries(MyApplication PRIVATE holo::HoloUI)
```

When included as a subdirectory (`PROJECT_IS_TOP_LEVEL` is `FALSE`), HoloUI builds **only** the `HoloUI` static library target and skips all internal tests and examples. When built as the top-level project, CMake also builds:

- `HoloTests`: Unit and GPU pixel verification suite (`Scripts/test.ps1` / `Scripts/test.sh`).
- `HoloShowcase`: Full feature showcase (`examples/Showcase.cpp`), supporting `--backend=opengl`, `--backend=vulkan`, `--backend=d3d11`, and `--backend=d3d12`.
- `HoloExampleOpenGL`: Standalone minimal OpenGL example (`examples/OpenGLMinimal.cpp`).
- `HoloExampleVulkan`: Standalone minimal Vulkan example (`examples/VulkanMinimal.cpp`).
- `HoloExampleD3D11`: Standalone minimal Direct3D 11 example (`examples/D3D11Minimal.cpp`, Windows only).
- `HoloExampleD3D12`: Standalone minimal Direct3D 12 example (`examples/D3D12Minimal.cpp`, Windows only).

### Build Requirements

- **Compiler**: Clang with C++20 support (`cxx_std_20`, `CXX_EXTENSIONS OFF`).
- **CMake**: Version 3.21 or newer.
- **Graphics SDKs**:
  - **OpenGL**: System OpenGL library discovered via `find_package(OpenGL REQUIRED)`.
  - **Shader Toolchain (Single-Source HLSL)**: All GPU shaders live in `Source/Shader/UI.hlsl` and `Source/Shader/Effect.hlsl` and are compiled at build time:
    - **Vulkan**: `dxc -spirv` (LunarG Vulkan SDK) into embedded SPIR-V bytecode (`HOLO_HAS_VULKAN`).
    - **OpenGL**: `dxc -spirv` + `spirv-cross` (LunarG Vulkan SDK) into embedded GLSL 330 Core (`HOLO_HAS_OPENGL`).
    - **Direct3D 12 (Windows)**: `dxc` (Windows 10/11 SDK) into embedded Shader Model 6.0 DXIL bytecode (`HOLO_HAS_D3D12`).
    - **Direct3D 11 (Windows)**: `fxc` (Windows 10/11 SDK) into embedded Shader Model 5.0 DXBC bytecode (`HOLO_HAS_D3D11`).

---

## Documentation Map

| Guide | Topics Covered |
| --- | --- |
| [Core & Input](core-and-input.md) | `holo::Context`, frame lifecycle, thread-local binding, `PlatformCapabilities`, `InputState`, `Key`, `MouseButton`, occlusion hit-testing |
| [Widgets](widgets.md) | `window`, `box`, `scrollArea`, `end`, `text`, `button`, `checkbox`, `toggle`, `slider`, `textInput`, `image`, `separator` |
| [Styling & Theming](styling-and-theming.md) | `Style` builder, `Length` units (`px`, `%`, `vw`, `vh`, `em`, `rem`, `calc`, `clamp`), CSS variables, `Light`/`Dark` themes, pseudo-states, container queries |
| [Layout Engine](layout-engine.md) | `LayoutEngine`, `LayoutNode`, border-box model, Flexbox, CSS Grid (`fr`, `minmax`, `repeat`, `AutoFill`), `Absolute` positioning, scrolling |
| [Motion & Effects](motion-and-effects.md) | `EasingCurve`, cubic-bezier, spring physics, property transitions, `Keyframes`, `backdropBlur`, `blur`, `opacity`, CSS filters |
| [Drawing & Typography](drawing-and-typography.md) | `Color`, `Brush`, `Shadow`, `DrawList`, `TrueTypeFont`, `FontAtlas`, `TextLayout`, `Utf8`, `Vec2`, `Rect`, `CornerRadii`, `Transform2D` |
| [Graphics Backends](backends.md) | `OpenGLBackend`, `VulkanBackend`, `D3D11Backend`, `D3D12Backend`, texture management, backdrop blur integration |

---

## Header Structure

Include the single umbrella header `Core/Holo.h` to access the entire core API and all backends available on the current platform:

```cpp
#include "Core/Holo.h"
```

Alternatively, include individual feature headers selectively from `Source/`:

| Feature Folder | Headers | Purpose |
| --- | --- | --- |
| `Core/` | `Holo.h`, `Context.h`, `PlatformCapabilities.h` | Umbrella include, UI context lifecycle, compile-time backend queries |
| `Widgets/` | `Widgets.h` | Immediate-mode retained-layout widget declarations (`window`, `box`, `button`, `slider`, etc.) |
| `Style/` | `Style.h`, `Length.h`, `Theme.h`, `StyleToken.h`, `StyleStore.h`, `LayoutTypes.h`, `ComputedStyle.h` | Chainable CSS-like style builder, responsive units, `calc()`/`clamp()`, variables, Light/Dark themes |
| `Layout/` | `LayoutEngine.h`, `LayoutNode.h` | Border-box, Flexbox, CSS Grid, absolute positioning, scroll clipping, container queries |
| `Motion/` | `Easing.h`, `MotionEngine.h` | Cubic-bezier and spring easing, property transitions, `@keyframes` animations |
| `Drawing/` | `Color.h`, `Brush.h`, `Shadow.h`, `ShapeStyle.h`, `DrawVertex.h`, `DrawCommand.h`, `DrawList.h` | Colors, linear/radial gradients, shadows, SDF vertices, GPU draw commands, layer effects |
| `Text/` | `Utf8.h`, `TrueTypeFont.h`, `FontAtlas.h`, `TextStyle.h`, `TextLayout.h` | Built-in TrueType parser/rasterizer, dynamic shelf-packed glyph atlas, wrapping, ellipsis, line-clamp |
| `Geometry/` | `Vec2.h`, `Rect.h`, `CornerRadii.h`, `Transform2D.h` | 2D math primitives, per-corner radii clamping, affine 2D matrices |
| `Input/` | `Key.h`, `InputState.h` | Mouse buttons, keyboard keys, modifiers, scroll wheel deltas, UTF-8 text input |
| `OpenGL/` | `OpenGLBackend.h` | OpenGL 3.3 Core rendering backend (Linux & Windows) |
| `Vulkan/` | `VulkanBackend.h` | Vulkan 1.1 rendering backend (Linux & Windows) |
| `D3D11/` | `D3D11Backend.h` | Direct3D 11 rendering backend (Windows) |
| `D3D12/` | `D3D12Backend.h` | Direct3D 12 rendering backend (Windows) |

---

## Quick Start & Frame Lifecycle

Every frame follows a deterministic four-step sequence:

1. **Forward Input Events** (optional keyboard, scroll wheel, and text events accumulated between frames via `ui.setKey(...)`, `ui.addScroll(...)`, `ui.addTextInput(...)`).
2. **Begin Frame**: Call `ui.beginFrame(width, height, mouseX, mouseY, mouseDown, deltaSeconds)`. This activates `ui` as the current thread-local context and resets the per-frame layout and draw buffers without releasing their underlying heap capacities.
3. **Declare Widgets**: Call widget functions (`holo::window`, `holo::box`, `holo::text`, `holo::slider`, `holo::button`, `holo::end`, etc.). Widget calls record lightweight `LayoutNode` entries and evaluate immediate interaction against the previous frame's resolved bounds.
4. **End Frame & Render**: Call `ui.endFrame()` to run `:has()` state propagation, Flexbox/Grid layout solving, transitions/keyframe animations, and SDF draw-command emission, then invoke `backend.render(...)` to record or execute GPU draw calls.

```cpp
#include "Core/Holo.h"

void renderUI(
    holo::Context& ui,
    holo::VulkanBackend& backend,
    VkCommandBuffer commandBuffer,
    float width,
    float height,
    float mouseX,
    float mouseY,
    bool mouseDown,
    float& volume) {
    const auto panelStyle = holo::style()
        .width(360)
        .padding(20)
        .radius(16);

    const auto primaryStyle = holo::style()
        .background("#4a8cff")
        .color("#ffffff")
        .hover(holo::style().background("#60a5fa"))
        .active(holo::style().scale(0.97f))
        .transition(0.18f, holo::EaseOut);

    ui.beginFrame(width, height, mouseX, mouseY, mouseDown);

    holo::window("Settings", panelStyle);
    holo::text("Hello from HoloUI");
    holo::slider("Master Volume", volume, 0.0f, 1.0f);
    if (holo::button("Save", primaryStyle)) {
        applyAudioSettings(volume);
    }
    holo::end();

    ui.endFrame();

    backend.render(commandBuffer);
}
```

### Steady-State Performance Architecture

- **Zero Frame Allocations in Normal Steady State**: `DrawList`, `LayoutEngine`, and backend ring buffers retain their allocated `std::vector` and GPU buffer capacities across `clear()` / `beginFrame()` boundaries.
- **Analytical GPU SDF Rendering**: Rounded corners, borders, outer drop shadows, inset shadows, linear gradients, and radial gradients are evaluated per-pixel in the fragment/pixel shader from a single quad (`4` vertices, `6` indices) rather than CPU tessellation.
- **Automatic Batching**: Consecutive primitives sharing the same clip rectangle and texture ID merge into a single indexed triangle `DrawCommand`.

---

## API Reference Index

- [**Core Context & Input (`docs/core-and-input.md`)**](core-and-input.md) — `holo::Context`, thread-local context management, `InputState`, `Key`, `MouseButton`, `CursorKind`, `WidgetInteraction`, `TextEditState`, and `PlatformCapabilities`.
- [**Widgets (`docs/widgets.md`)**](widgets.md) — Complete specification of all 11 widgets (`window`, `box`, `scrollArea`, `end`, `text`, `button`, `checkbox`, `toggle`, `slider`, `textInput`, `image`, `separator`), keyboard navigation, and ID scoping.
- [**Styling, Units & Theming (`docs/styling-and-theming.md`)**](styling-and-theming.md) — `holo::Style`, CSS inheritance, `Length` units (`px`, `%`, `em`, `rem`, `vw`, `vh`, `Auto`), `calc()`/`clamp()`/`min()`/`max()`, `Color`, `Brush`, `Shadow`, `lightDark()`, `var()`/`setVar()`, `Theme` (`Dark`/`Light`), pseudo-classes, `:has()` parent rules, and nested `.child(...)` rules.
- [**Layout Engine (`docs/layout-engine.md`)**](layout-engine.md) — Border-box model, Flexbox, CSS Grid (`fr`, `minmax`, `repeat`, `AutoFill`, `Subgrid`, line spans), `Absolute` positioning, `Scroll` areas, container queries (`widthBelow`, etc.), `LayoutEngine`, and `LayoutNode`.
- [**Motion, Transforms & Visual Effects (`docs/motion-and-effects.md`)**](motion-and-effects.md) — 2D transforms (`translate`, `scale`, `rotate`, `origin`), transitions, `@keyframes` animations, cubic-bezier and physics `spring()` easing, `backdropBlur`, `blur`, `brightness`, `grayscale`, and opacity isolation groups.
- [**Drawing, Geometry & Typography (`docs/drawing-and-typography.md`)**](drawing-and-typography.md) — `Vec2`, `Rect`, `CornerRadii`, `Transform2D`, `DrawVertex`, `DrawCommand`, `DrawList`, `TrueTypeFont`, `FontAtlas`, `TextStyle`, and `TextLayout`.
- [**Graphics Backends (`docs/backends.md`)**](backends.md) — Complete integration guides and class references for `OpenGLBackend`, `VulkanBackend`, `D3D11Backend`, and `D3D12Backend`, including custom textures, native GPU handles, and scene backdrop blur wiring.
