# HoloUI

Simple C++20 UI library with no required dependencies. A full GPU app runs in about 20 MB of RAM.

![HoloUI Demo](docs/assets/demo.gif)

Real numbers for `HoloShopDemoD3D11.exe` in Windows Task Manager (idle, with Live DevTools on):

| RAM | CPU | GPU | Power |
| :--- | :--- | :--- | :--- |
| 25 MB | 0.2% | 0% | Very low |

## Why HoloUI?

* **Dear ImGui** is great for debug menus. It is harder for nice HUDs, Flexbox layouts, shadows, and animations.
* **RmlUi, Electron, and WebViews** give you modern styling. They also need HTML/CSS/JS or a lot of RAM.

HoloUI sits in the middle. You write simple C++20 code. It gives you Flexbox, gradients, shadows, and smooth animations in one small library.

## Highlights

* **Low RAM**: A full desktop app with swapchain, DPI scaling, gradients, shadows, and transitions uses about 20 MB of RAM.
* **No dependencies**: The core (`holo::HoloUI`) needs only C++20. Fonts, images, SVGs, and layout are built in.
* **Easy styling**: Use `holo::Style()` for Flexbox, gradients, shadows, themes, and animations (`.transition()`, `.hover()`, `.active()`).
* **Works with any engine**: Use the D3D11 backend with `setPreserveHostState(true)`, the Vulkan backend, or build your own renderer for DX12, OpenGL, or WebGPU.
* **DevTools and AI support**: Live DevTools are built in. [`CONTEXT.md`](CONTEXT.md) helps AI coding assistants use the API.

## Quick Example

```cpp
#include "HoloUI.h"

holo::Context ui;
ui.loadSystemDefaultFont();
ui.setScaleMode(holo::ScaleMode::DpiAware);
ui.setTheme(holo::Theme::Dark);
ui.setVar("accent", "#ff6a00");

float volume = 0.72f;

ui.beginFrame(fbW, fbH, mouseX, mouseY, leftMouseDown, dt);

const holo::Style card = holo::Style()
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

const holo::Style btn = holo::Style()
    .height(38)
    .padding(0, 18)
    .radius(8)
    .background(holo::var("accent"))
    .color("#ffffff")
    .transition(0.16f, holo::EaseOut)
    .hover(holo::Style().background(holo::var("accent-hover")))
    .active(holo::Style().scale(0.98f));

holo::box(card);
    holo::text("Audio Settings", holo::Style().fontSize(18).fontWeight(700));
    holo::slider("Master Volume", volume, 0.0f, 1.0f);
    if (holo::button("Apply", btn)) {
        holo::toastSuccess("Saved", "Settings updated.");
    }
holo::end();

ui.endFrame();
```

## Quick Start

### CMake

Add HoloUI to your project. Turn on the backends you need:

```cmake
set(HOLO_BUILD_ADAPTERS ON CACHE BOOL "" FORCE)
set(HOLO_BUILD_D3D11 ON CACHE BOOL "" FORCE)
set(HOLO_BUILD_VULKAN OFF CACHE BOOL "" FORCE)

add_subdirectory(external/holoui)

target_link_libraries(YourApp PRIVATE holo::HoloD3D11)
```

Targets:
* `holo::HoloUI`: core library
* `holo::HoloD3D11`: Direct3D 11 backend (Windows)
* `holo::HoloVulkan`: Vulkan backend
* `holo::HoloBackends`: core plus all enabled backends

### D3D11 in Your Engine

```cpp
holo::D3D11Backend backend(ui, existingDevice, existingContext);
backend.setPreserveHostState(true);

existingContext->OMSetRenderTargets(1, &existingRtv, nullptr);
backend.render();
```

### Your Own Renderer

Link only `holo::HoloUI`. Build a `RenderPlan` after `ui.endFrame()`:

```cpp
holo::RenderPlannerOptions options;
options.framebufferWidth = fbW;
options.framebufferHeight = fbH;

holo::RenderPlan plan;
holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), options, plan);
```

See [`docs/backends.md`](docs/backends.md) for the full guide.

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
