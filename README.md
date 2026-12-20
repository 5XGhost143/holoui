# HoloUI

Zero-dependency C++20 UI library for game engines, tools, and desktop apps. A full GPU app with swapchain, DPI scaling, gradients, multi-layer shadows, and smooth transitions runs in about 20 MB of RAM.

![HoloUI Demo](docs/assets/demo.gif)

## Why HoloUI?

Game and tool developers often have to choose between two options:

* **Dear ImGui** is great for debug menus and tools. It is hard to build polished HUDs, Flexbox layouts, shadows, gradients, and smooth animations with it.
* **RmlUi, Electron, and WebViews** give you modern styling and layout. They also add HTML/CSS/JS overhead or use hundreds of MB of RAM.

HoloUI sits in the middle. You write simple immediate-mode C++20 code. Under the hood, HoloUI uses a retained Flexbox and Grid layout engine, a fluent `holo::Style` builder, and one analytical SDF shader per quad. There is no DOM, no script VM, and no required third-party library.

## Key Highlights

* **About 20 MB RAM**: Warm frame memory (`FrameArena`), layout reuse, and batched GPU buffers keep RAM low and stable.
* **Zero dependencies**: The pure C++20 core (`holo::HoloUI`) includes font loading, text shaping, image decoders, SVG paths, and layout.
* **Modern styling and motion**: Use the fluent `holo::Style()` builder with Flexbox, linear and radial gradients, multi-layer shadows, theme variables, named custom themes, DPI scaling, and smooth transitions (`.transition()`, `.hover()`, `.active()`).
* **Decoupled rendering**: Use the built-in `D3D11Backend` with `setPreserveHostState(true)` in an existing engine. Use the optional `VulkanBackend`. Or connect your own renderer for Vulkan, DX12, OpenGL, or WebGPU.
* **Live DevTools and AI support**: Use the built-in inspector and live debugger. Share [`CONTEXT.md`](CONTEXT.md) with AI coding assistants so they know the real API.

## Quick Taste

```cpp
#include "HoloUI.h"

holo::Context ui;
ui.loadSystemDefaultFont();
ui.setScaleMode(holo::ScaleMode::DpiAware);
ui.setTheme(holo::Theme::Dark);
ui.setVar("accent", "#ff6a00");

float volume = 0.72f;

ui.beginFrame(fbW, fbH, mouseX, mouseY, leftMouseDown, dt);

const holo::Style cardStyle = holo::Style()
    .centerInParent()
    .width(360)
    .padding(24)
    .gap(14)
    .radius(14)
    .flex(holo::Column)
    .background(holo::linearGradient(135.0f, "#1a1a24", "#0f0f15"))
    .border(1, holo::var("border"))
    .shadow(0.0f, 16.0f, 36.0f, holo::Color::rgba(0, 0, 0, 0.45f))
    .shadowLayer(0.0f, 2.0f, 8.0f, holo::Color::rgba(0, 0, 0, 0.25f));

const holo::Style applyStyle = holo::Style()
    .height(38)
    .padding(0, 18)
    .radius(8)
    .background(holo::var("accent"))
    .color("#ffffff")
    .borderWidth(0.0f)
    .transition(0.16f, holo::EaseOut)
    .hover(holo::Style().background(holo::var("accent-hover")))
    .active(holo::Style().scale(0.98f));

holo::box(cardStyle);
    holo::text("Audio Settings", holo::Style().fontSize(18).fontWeight(700));
    holo::slider("Master Volume", volume, 0.0f, 1.0f);
    if (holo::button("Apply", applyStyle)) {
        holo::toastSuccess("Saved", "Audio settings updated.");
    }
holo::end();

ui.endFrame();
```

## Quick Start

### CMake

When you add HoloUI as a subproject, it builds only the pure C++20 core (`holo::HoloUI`). Turn on the optional backends you want:

```cmake
set(HOLO_BUILD_ADAPTERS ON CACHE BOOL "" FORCE)
set(HOLO_BUILD_D3D11 ON CACHE BOOL "" FORCE)
set(HOLO_BUILD_VULKAN OFF CACHE BOOL "" FORCE)

add_subdirectory(external/holoui)

target_link_libraries(YourApp PRIVATE holo::HoloD3D11)
```

CMake targets:
* `holo::HoloUI`: pure C++20 core with layout, styling, widgets, text, and `RenderPlanner`
* `holo::HoloD3D11`: optional Direct3D 11 backend for Windows
* `holo::HoloVulkan`: optional Vulkan backend
* `holo::HoloBackends`: interface target with the core and all enabled backends

### Existing D3D11 Engine

```cpp
holo::D3D11Backend backend(ui, existingDevice, existingContext);
backend.setPreserveHostState(true);

existingContext->OMSetRenderTargets(1, &existingRtv, nullptr);
backend.render();
```

### Custom Renderer (Vulkan, DX12, OpenGL, WebGPU)

Link only `holo::HoloUI`. After `ui.endFrame()`, build a `RenderPlan`:

```cpp
holo::RenderPlannerOptions options;
options.framebufferWidth = fbW;
options.framebufferHeight = fbH;

holo::RenderPlan plan;
holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), options, plan);
```

Upload `plan.atlasPixelsR8` when `plan.atlasRevision` changes. Upload `plan.uiVertices` and `plan.uiIndices`. Then run each step in `plan.steps`. See [`docs/backends.md`](docs/backends.md) for the full guide.

## Documentation

**[Documentation (`docs/index.md`)](docs/index.md)**

### Fundamentals
* [Getting Started & Architecture](docs/index.md)
* [Core, Input & Accessibility](docs/core-and-input.md)
* [Widgets](docs/widgets.md)

### Design & Layout
* [Styling & Theming](docs/styling-and-theming.md)
* [Layout Engine](docs/layout-engine.md)
* [Motion & Visual Effects](docs/motion-and-effects.md)

### Rendering & Typography
* [Drawing, Icons & Typography](docs/drawing-and-typography.md)
* [Backends & Custom Renderers](docs/backends.md)

### Tooling & AI
* [DevTools & Live Debugging](docs/devtools-and-debugging.md)
* [AI Coding Context (`CONTEXT.md`)](CONTEXT.md)

## License

[MIT](LICENSE)
