# HoloUI Documentation

HoloUI is a zero-dependency C++20 user interface library built to embed cleanly into existing game engines, editors, and desktop applications. The pure core library (`holo::HoloUI`) owns neither a window nor a graphics device: it runs layout, styling, typography, animations, hit-testing, accessibility, and DevTools, emitting a platform-independent `holo::DrawList` and optional multi-pass `holo::RenderPlan` that either optional adapters (`HoloD3D11`, `HoloVulkan`) or your own renderer can execute.

> **Using an AI coding assistant?** Point it at [`CONTEXT.md`](../CONTEXT.md) in the repository root for a single-file, high-density API and rules specification.

---

## Architecture Overview

HoloUI separates pure UI state & geometry from GPU execution:

1. **Pure Core (`HoloUI` / `Source/`)**: Zero graphics API headers or window creation. Includes `Context`, `LayoutEngine`, `StyleStore`, `MotionEngine`, `DrawList`, `RenderPlanner`, `TrueTypeFont`/`FontAtlas`, `ImageLoader` (PNG/JPEG/BMP/TGA), `SvgDocument`/`SvgPath`, `UiDebugJson`, `LiveDebugBridge`, `AccessibilityTree`, and widgets.
2. **Single-Source HLSL Shaders (`Source/Shader/`)**: `UI.hlsl` and `Effect.hlsl` are compiled during build via `dxc` (SPIR-V for Vulkan) or `fxc` (DXBC for Direct3D 11), and embedded as string views (`holo::shader::uiHlslSource()`, `holo::shader::effectHlslSource()`) for custom engines (D3D12, OpenGL, Metal, WebGPU).
3. **Optional Graphics Adapters (`Adapters/`)**:
   - **Direct3D 11** (`holo::D3D11Backend` / `HoloD3D11`, Windows)
   - **Vulkan 1.1+ / 1.3** (`holo::VulkanBackend` / `HoloVulkan`, Windows & Linux)

---

## Supported Platforms & CMake Integration

| Platform | Pure Core (`HoloUI`) | Vulkan 1.1+ (`HoloVulkan`) | Direct3D 11 (`HoloD3D11`) |
| --- | --- | --- | --- |
| **Windows** | Supported | Supported (`HOLO_HAS_VULKAN`) | Supported (`HOLO_HAS_D3D11`) |
| **Linux** | Supported | Supported (`HOLO_HAS_VULKAN`) | Disabled |
| **macOS** | Supported (core + Cocoa/Clipboard hooks) | Experimental / custom | Disabled |

### Embedding via `add_subdirectory`

Link against `holo::HoloUI` if you drive rendering with your own engine, or link `holo::HoloD3D11` / `holo::HoloVulkan` / `holo::HoloBackends` to use the built-in adapters:

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp LANGUAGES CXX)

# Set OFF if you want Pure-Core HoloUI without Vulkan/D3D11 adapter dependencies:
set(HOLO_BUILD_ADAPTERS ON CACHE BOOL "" FORCE)
add_subdirectory(external/holo)

add_executable(MyApp main.cpp)
target_link_libraries(MyApp PRIVATE holo::HoloBackends)
```

CMake options:
- `HOLO_BUILD_ADAPTERS` (`ON` when top-level, `OFF` when consumed as subproject by default)
- `HOLO_BUILD_VULKAN` (defaults to `${HOLO_BUILD_ADAPTERS}`)
- `HOLO_BUILD_D3D11` (defaults to `${HOLO_BUILD_ADAPTERS}` on Windows)

When built standalone (top-level), CMake also configures:
- `HoloTests`: Full CPU & GPU test suite (`Scripts/test.ps1` / `Scripts/test.sh`).
- `HoloShopDemoD3D11`: Shopping UI showcase with custom titlebar, themes, overlays, and live debug integration on Direct3D 11 (`examples/ShopDemoD3D11.cpp`).
- `HoloShopDemoVulkan`: Same shopping UI showcase running on Vulkan (`examples/ShopDemoVulkan.cpp`).

### Build Toolchain Requirements

- **Compiler**: C++20 compatible compiler (`Clang` / `MSVC` with `cxx_std_20`, `CXX_EXTENSIONS OFF`).
- **CMake**: Version 3.21+.
- **Optional Adapter SDKs** (only when `HOLO_BUILD_ADAPTERS=ON`):
  - **Vulkan**: LunarG Vulkan SDK + `dxc` (SPIR-V compiler).
  - **Direct3D 11 (Windows)**: Windows 10/11 SDK (`d3d11`, `dxgi`, `fxc.exe`).

---

## Header Structure

Include the top-level umbrella header from any translation unit:

```cpp
#include "HoloUI.h"
```

`HoloUI.h` pulls in the entire core API and automatically includes `Vulkan/VulkanBackend.h` and/or `D3D11/D3D11Backend.h` when `HOLO_HAS_VULKAN` / `HOLO_HAS_D3D11` are defined. Individual headers can also be included by feature directory under `Source/`:

| Feature Folder | Headers | Purpose |
| --- | --- | --- |
| *(root)* | `HoloUI.h` | Umbrella header exposing the public HoloUI API |
| `Core/` | `Context.h`, `Accessibility.h`, `PlatformCapabilities.h` | Context lifecycle, scaling, window frame hooks, accessibility, backend flags |
| `Widgets/` | `Widgets.h` | Immediate-mode retained-layout widgets, tables, dockspace, popups, titlebars |
| `Style/` | `Style.h`, `Length.h`, `Theme.h`, `StyleToken.h`, `StyleStore.h`, `LayoutTypes.h`, `ComputedStyle.h` | Chainable styling DSL, CSS variables, `calc()`/`clamp()`, 5 built-in themes |
| `Layout/` | `LayoutEngine.h`, `LayoutNode.h` | Border-box, Flexbox, CSS Grid, subgrid, sticky, CSS anchor positioning, scrolling |
| `Motion/` | `Easing.h`, `MotionEngine.h` | Cubic-bezier, physics springs, property/layout/view transitions, keyframes, scroll-driven FX |
| `Drawing/` | `Color.h`, `Brush.h`, `Shadow.h`, `ShapeStyle.h`, `ImageLoader.h`, `DrawVertex.h`, `DrawCommand.h`, `DrawList.h` | `oklch`/`hsl`, gradients, shadows, PNG/JPEG/BMP/TGA loader, analytical SDF draw commands |
| `Icons/` | `Icon.h`, `SvgDocument.h`, `SvgPath.h` | 45+ built-in vector icons, SVG path & document XML parser/rasterizer |
| `Text/` | `Utf8.h`, `TrueTypeFont.h`, `FontAtlas.h`, `TextStyle.h`, `TextLayout.h` | Built-in TTF parser/rasterizer, custom & fallback fonts, shelf-packed atlas, rich text |
| `Rendering/` | `RenderPlanner.h` | Multi-pass render step planner (main batches, backdrop copy, blur/filter passes) |
| `DevTools/` | `UiDebugJson.h`, `LiveDebugBridge.h` | Snapshot/diff JSON exporter, layout anomaly detector, HTTP live debug server |
| `Shader/` | `ShaderSources.h`, `UI.hlsl`, `Effect.hlsl` | Single-source HLSL templates embedded into C++ |
| `Geometry/` | `Vec2.h`, `Rect.h`, `CornerRadii.h`, `Transform2D.h` | 2D vectors, rectangles, per-corner radii, 2D affine transforms |
| `Input/` | `Key.h`, `InputState.h` | Mouse buttons, keyboard keys, modifiers, scroll deltas, IME preedit, UTF-8 text |
| `Adapters/D3D11/` | `D3D11Backend.h` | Optional Direct3D 11 rendering & popup swapchain adapter |
| `Adapters/Vulkan/` | `VulkanBackend.h`, `VulkanBlockAllocator.h` | Optional Vulkan rendering adapter & sub-allocator |

---

## Quick Start & Frame Lifecycle

Every frame follows a four-step loop:

1. **Forward Input Events** (optional OS events accumulated before `beginFrame`): `ui.setKey(...)`, `ui.setModifiers(...)`, `ui.setMouseButton(...)`, `ui.addScroll(...)`, `ui.addTextInput(...)`, `ui.setCompositionText(...)`.
2. **Begin Frame**: `ui.beginFrame(width, height, mouseX, mouseY, mouseDown, deltaSeconds)` activates `ui` as the thread-local context and resets frame scratch buffers while keeping heap capacities warm.
3. **Declare UI**: Call immediate-mode widget functions (`holo::box`, `holo::button`, `holo::beginModal`, etc.).
4. **End Frame & Render**: `ui.endFrame()` computes Flexbox/Grid layout, transitions/keyframes, occlusion culling, accessibility, and optional DevTools updates into `ui.drawList()`; then invoke your backend (`backend.render(...)`).

```cpp
#include "HoloUI.h"

void drawSettingsPanel(
    holo::Context& ui,
    holo::D3D11Backend& backend,
    float width,
    float height,
    float mouseX,
    float mouseY,
    bool mouseDown,
    float deltaSeconds,
    float& volume) {
    ui.beginFrame(width, height, mouseX, mouseY, mouseDown, deltaSeconds);

    const auto cardStyle = holo::style()
        .width(380)
        .padding(20)
        .gap(12)
        .radius(14)
        .background(holo::var("surface"))
        .border(1, holo::var("border"))
        .shadow(0.0f, 12.0f, 32.0f, holo::rgba(0, 0, 0, 0.35f));

    holo::window("Audio Settings", cardStyle);
    holo::text("Master Output", holo::style().fontSize(16).fontWeight(700));
    holo::slider("Volume", volume, 0.0f, 1.0f);
    if (holo::button("Save", holo::style().background(holo::var("accent")).color("#ffffff"))) {
        holo::toastSuccess("Saved", "Audio preferences updated.");
    }
    holo::end();

    ui.endFrame();
    backend.render();
}
```

### Steady-State Performance Design

- **Warm-Capacity Frame Memory**: `FrameArena`, `LayoutEngine`, `DrawList`, and GPU ring buffers reuse existing allocations across frames.
- **Analytical GPU SDF Shader**: Rounded corners, per-side borders, outer/inset shadows, squircles, clip shapes, and multi-stop gradients render in one quad per box in `UI.hlsl` without CPU polygon tessellation.
- **Global Overlay Occlusion**: Modals, drawers, context menus, dropdowns, date/color pickers, and command palettes automatically block clicks, hover, wheel scroll, and background keyboard focus underneath them.

---

### Quick Cheat-Sheet (Most Common Calls)

| Task | Call |
| --- | --- |
| Frame lifecycle | `ui.beginFrame(fbW, fbH, mouseX, mouseY, mouseDown, dt)` ... `ui.endFrame()` |
| Input forwarding | `ui.setMouseButton(...)`, `ui.addScroll(...)`, `ui.setKey(...)`, `ui.addTextInput(...)` |
| Read-only input | `const holo::InputView in = ui.input();` |
| Containers | `holo::box(style)` ... `holo::end()`, `holo::window(title, style)` ... `holo::end()` |
| Core widgets | `holo::text(str, style)`, `holo::button(label, style)`, `holo::textInput(hint, value, style)` |
| Colors | `holo::Color::fromHex("#ff6a00")`, `holo::Color::rgba(255, 106, 0, 0.8f)`, `holo::rgba(...)` |
| Layout & spacing | `.size(w, h)`, `.padding(...)`, `.gap(...)`, `.flex(holo::Row\|Column)`, `.align(holo::Center)`, `.justify(holo::Center)` |
| Positioning | `.position(holo::Absolute)`, `.centerInParent()`, `.anchorInParent(vert, horiz)`, `.left(...)`, `.top(...)` |
| Surface & shape | `.background(...)`, `.color(...)`, `.radius(px)`, `.border(w, col)`, `.opacity(0..1)` |
| Theming | `ui.setTheme(holo::Theme::Dark)`, `ui.registerTheme("name", preset)`, `ui.setVar("accent", "#ff6a00")` |
| D3D11 overlay | `backend.setPreserveHostState(true); backend.render();` |

---

## Guide Index

| Guide | Topics Covered |
| --- | --- |
| [**AI Context (`CONTEXT.md`)**](../CONTEXT.md) | Single-file condensed API & rules sheet tailored for AI coding agents |
| [**Core, Input & Windowing (`core-and-input.md`)**](core-and-input.md) | `Context`, DPI & `ScaleMode`, input & IME, clipboard, custom window frames, dialogs, accessibility |
| [**Widgets (`widgets.md`)**](widgets.md) | Complete specification of all 50+ widgets: containers, inputs, tables, virtual lists, dockspace, overlays, titlebars |
| [**Styling & Theming (`styling-and-theming.md`)**](styling-and-theming.md) | `Style` DSL, `Length` units, `oklch`/`hsl`/`colorMix`, multi-stop gradients, pseudo-states, container queries, 5 themes |
| [**Layout Engine (`layout-engine.md`)**](layout-engine.md) | Border-box, Flexbox, CSS Grid (`fr`, `minmax`, `AutoFill`, `Subgrid`), `Sticky`, CSS anchor positioning, scroll snap |
| [**Motion & Visual Effects (`motion-and-effects.md`)**](motion-and-effects.md) | Cubic-bezier & spring curves, transitions, stagger, layout/view transitions, keyframes, backdrop blur, CSS filters |
| [**Drawing, Icons & Typography (`drawing-and-typography.md`)**](drawing-and-typography.md) | Geometry primitives, `DrawList`, TTF font loading & fallback chains, rich text, PNG/JPEG loading, SVGs, `IconKind` |
| [**Backends & Custom Renderers (`backends.md`)**](backends.md) | `D3D11Backend`, `VulkanBackend`, Pure-Core `RenderPlanner` integration, custom HLSL shaders, external textures |
| [**DevTools & AI Debugging (`devtools-and-debugging.md`)**](devtools-and-debugging.md) | `setUiDevMode`, Inspector overlay, `UiDebugJson`, anomaly detection, `LiveDebugBridge` HTTP & file API |
