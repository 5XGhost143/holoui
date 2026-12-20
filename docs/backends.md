# Graphics Backends & Custom Renderer Integration

HoloUI is renderer-agnostic at its core (`holo::HoloUI`). You can either use the official Direct3D 11 / Vulkan adapters or wire HoloUI's `DrawList`, `RenderPlanner`, and embedded HLSL shaders into any graphics API (Direct3D 12, OpenGL, Metal, WebGPU, Vulkan, etc.).

---

## 1. Choosing Your Integration Path

| Approach | Target | Best For |
| --- | --- | --- |
| **Direct3D 11 Adapter** | `holo::HoloD3D11` (`D3D11Backend`) | Windows desktop apps & DX11 games (`examples/ShopDemoD3D11.cpp`) |
| **Vulkan 1.1+ / 1.3 Adapter** | `holo::HoloVulkan` (`VulkanBackend`) | Vulkan apps/engines on Windows & Linux (`examples/ShopDemoVulkan.cpp`) |
| **Pure-Core Custom Renderer** | `holo::HoloUI` + `RenderPlanner` | D3D12, OpenGL, Metal, WebGPU, or custom engine render graphs |

`PlatformCapabilities::hasVulkan()` and `PlatformCapabilities::hasD3D11()` allow portable compile-time checks.

---

## 2. Direct3D 11 Adapter (`holo::D3D11Backend`)

Header: `Adapters/D3D11/D3D11Backend.h` (included automatically via `HoloUI.h` when `HOLO_HAS_D3D11` is defined).

### Setup & Frame Rendering
```cpp
holo::Context ui;
holo::D3D11Backend backend(ui, d3dDevice, d3dContext);

// Per frame after binding main swapchain RTV & ui.endFrame():
backend.render();
```
Constructing `D3D11Backend` automatically wires `Context::setTextureCallbacks` so `holo::image(path)` and `loadImage()` upload straight to D3D11 `ID3D11ShaderResourceView` textures.

### Embedding Into an Existing D3D11 Pipeline
```cpp
holo::Context ui;
ui.loadSystemDefaultFont();
ui.setScaleMode(holo::ScaleMode::DpiAware);

holo::D3D11Backend backend(ui, existingDevice, existingContext);
backend.setPreserveHostState(true);

ui.beginFrame(fbW, fbH, mouseX, mouseY, leftDown, dt);
holo::box(holo::style().centerInParent().padding(16).radius(10).background(holo::Color::rgba(20, 20, 28, 0.9f)));
    holo::text("Overlay Ready", holo::style().color("#ffffff"));
holo::end();
ui.endFrame();

existingContext->OMSetRenderTargets(1, &existingRtv, nullptr);
backend.render();
```
With `setPreserveHostState(true)`, HoloUI saves and restores IA, VS, PS, SRVs/Samplers (`0..1`), Blend, Rasterizer, DepthStencil, Viewport, and Scissor around `backend.render()`.

### Key Methods
- `bool isValid() const` — true if shaders, states, and default 1x1 white texture initialized cleanly.
- `void render(ID3D11DeviceContext* overrideContext = nullptr)` — synchronizes font atlas R8 texture, uploads UI vertices/indices cleanly, resolves offscreen filter/backdrop passes via `RenderPlanner`, and draws onto the currently bound RTV (preserving and restoring host pipeline/SRV/sampler state when `setPreserveHostState(true)` is enabled).
- `bool renderToWindow(void* hwnd, int width, int height, const RenderPlan& plan, bool present = true, ID3D11DeviceContext* overrideCtx = nullptr)` — renders a secondary popup `RenderPlan` to a DXGI swapchain for multi-window popups (`enableNativePopupWindows()`).
- `void destroyPopupSwapchain(void* hwnd)`
- `void setPreserveHostState(bool preserve)` — saves/restores IA, VS, PS, SRVs/Samplers (`0..1`), Blend, Rasterizer, DepthStencil, Viewport, Scissor.
- `void setBackdropTexture(TextureId textureId)` — supplies a background scene texture for `.backdropBlur(...)` over 3D viewports (handles MSAA textures automatically via `ResolveSubresource`).
- `TextureId createTextureRgba8(int width, int height, const uint8_t* pixels)`
- `TextureId registerExternalTexture(ID3D11ShaderResourceView* srv)`
- `void destroyTexture(TextureId textureId)`

---

## 3. Vulkan Adapter (`holo::VulkanBackend`)

Header: `Adapters/Vulkan/VulkanBackend.h` (included via `HoloUI.h` when `HOLO_HAS_VULKAN` is defined). Supports both `VkRenderPass` and Vulkan 1.3 Dynamic Rendering (`useDynamicRendering = true`).

### Setup & Frame Rendering
```cpp
holo::VulkanBackendInfo info;
info.physicalDevice = physDevice;
info.device = device;
info.graphicsQueue = graphicsQueue;
info.queueFamilyIndex = queueFamily;
info.renderPass = mainRenderPass; // Or set info.useDynamicRendering = true
info.samples = VK_SAMPLE_COUNT_1_BIT;
info.colorFormat = swapchainFormat;
info.framesInFlight = 2;

holo::VulkanBackend backend(ui, info);
```

Each frame follows a two-step command sequence matching Vulkan's render pass rules (transfers & offscreen blur passes happen **outside** the main render pass):

```cpp
ui.beginFrame(width, height, mouseX, mouseY, mouseDown, dt);
// ... widgets ...
ui.endFrame();

vkBeginCommandBuffer(cmd, ...);
backend.prepareFrame(cmd); // Uploads vertex/index/atlas buffers & renders offscreen filter/blur passes

vkCmdBeginRenderPass(cmd, ...);
    // Optional: draw your 3D game world here
    backend.render(cmd); // Draws batched UI quads and composites isolated layers
vkCmdEndRenderPass(cmd);
vkEndCommandBuffer(cmd);
```

### Key Methods
- `void prepareFrame(VkCommandBuffer transferAndOffscreenCmd)` — must be called **before** `vkCmdBeginRenderPass` each frame.
- `void render(VkCommandBuffer commandBuffer)` — binds UI/effect pipelines and executes main-pass draw commands inside your active render pass (or dynamic rendering pass).
- `void renderPlan(VkCommandBuffer commandBuffer, const RenderPlan& plan)` — executes a custom `RenderPlan` using dedicated plan buffers.
- `void setBackdropTexture(TextureId textureId)` — provides an external game scene image for `.backdropBlur(...)`.
- `TextureId createTextureRgba8(int width, int height, const uint8_t* pixels)` / `registerExternalTexture(VkImageView, VkSampler)` / `destroyTexture(TextureId)`
- `size_t allocatedMemoryBlockCount() const` — inspects `VulkanBlockAllocator` block usage.

---

## 4. Pure-Core Custom Renderer Integration (`RenderPlanner`)

When building a renderer for **Direct3D 12, OpenGL, Metal, WebGPU**, or a custom render graph, link only `holo::HoloUI` and use `RenderPlanner::build(...)` after `ui.endFrame()`.

### Step 1: Build the `RenderPlan`
```cpp
holo::RenderPlannerOptions opts;
opts.framebufferWidth = fbWidth;
opts.framebufferHeight = fbHeight;
opts.flipFramebufferUvY = false; // true if framebuffer origin is bottom-left (OpenGL)
opts.supportsMainTargetCopy = true;
opts.hasUserBackdrop = false;

holo::RenderPlan plan;
holo::RenderPlanner::build(
    ui.drawList(),
    ui.fontAtlas(),
    ui.viewportSize(),
    opts,
    plan);
```

### Step 2: Obtain Shaders
Single-source HLSL templates are embedded in `Source/Shader/ShaderSources.h`:
- `holo::shader::uiHlslSource()` (`vsMain` / `psMain`)
- `holo::shader::effectHlslSource()` (`vsMain` / `psMain`)

Compile them offline with `dxc` (to SPIR-V / DXIL) or `fxc` (to DXBC), or cross-compile via SPIRV-Cross into GLSL/MSL/WGSL using defines `HOLO_TARGET_VULKAN` or `HOLO_TARGET_OPENGL` (default is D3D-style).

### Step 3: Execute `plan.steps`
1. **Upload Font Atlas**: If `plan.hasAtlasData` (track `plan.atlasRevision`), upload `plan.atlasPixelsR8` (`plan.atlasWidth x plan.atlasHeight` single-channel `R8_UNORM` or `R8_UNORM` swizzled to `(1, 1, 1, r)` — `UI.hlsl` samples `.a` / `.r` cleanly, see `UI.hlsl`!). Keep Texture ID `1` mapped to the font atlas (and ID `0` / `kNoTexture` to a 1x1 white `RGBA(255,255,255,255)` texture).
2. **Upload UI & Effect Buffers**:
   - `plan.uiVertices` (`std::span<const holo::DrawVertex>`)
   - `plan.uiIndices` (`std::span<const uint32_t>`)
   - `plan.effectVertices` (`std::span<const holo::EffectVertex>`)
3. **Create Offscreen Targets**: Allocate `RGBA8_UNORM` textures for `plan.offscreenTargets[i]` (`width`, `height`).
4. **Loop over `plan.steps`**:
   - `RenderStepKind::BeginTarget`: Bind `step.targetIndex` (`0` = main framebuffer, `>0` = `offscreenTargets[targetIndex - 1]`); clear to transparent black if `step.clearTarget` is true.
   - `RenderStepKind::DrawBatch`: Set scissor to `step.clipRect` if `step.hasClip`, bind texture for `step.textureId`, and draw `step.indexCount` indices at `step.indexOffset` with premultiplied-alpha / standard alpha blending matching `UI.hlsl` output.
   - `RenderStepKind::CopyBackdrop`: Copy `step.sourceTargetIndex` texture contents into `step.targetIndex`.
   - `RenderStepKind::EffectQuad`: Bind `Effect` shader + `step.effectConstants` constant buffer + source/backdrop textures, set blend state from `step.blendMode` (for `CompositeLayer` / `CompositeBackdrop`), and draw 4 vertices (6 indices / triangle strip) from `step.effectVertexOffset`.

### `DrawVertex` Input Attribute Layout (matching `Source/Shader/UI.hlsl`)
- `POSITION` (loc 0): `vec2 position`
- `TEXCOORD0` (loc 1): `vec2 uv`
- `COLOR0` (loc 2): `rgba8 primaryColor` (unorm)
- `COLOR1` (loc 3): `rgba8 secondaryColor` (unorm)
- `COLOR2` (loc 4): `rgba8 borderColor` (unorm)
- `TEXCOORD1` (loc 5): `vec4 rectGeometry` (`localPosition.xy`, `rectHalfSize.xy`)
- `TEXCOORD2` (loc 6): `vec4 cornerRadii`
- `TEXCOORD3` (loc 7): `vec4 params` (`borderWidth`, `shadowSoftness`, `mode`, `gradientAngleRadians`)
- `TEXCOORD4` (loc 8): `vec4 extraParams` (`borderStyle`, `squircleFactor`, `repeatPeriod`, `clipShape`)
- `COLOR3` (loc 9): `rgba8 midColor` (unorm)
- `TEXCOORD5` (loc 10): `vec4 gradientStops` (`gradientMidStop`, `gradientStop3`, `gradientStop4`, `gradientStopPad`)
- `TEXCOORD6` (loc 11): `vec4 borderSides` (`borderTop`, `borderRight`, `borderBottom`, `borderLeft`)
- `COLOR4` (loc 12): `rgba8 stop3Color` (unorm)
- `COLOR5` (loc 13): `rgba8 stop4Color` (unorm)
