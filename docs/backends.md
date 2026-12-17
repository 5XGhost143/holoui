# Graphics Backends Integration & API Reference

HoloUI separates UI computation (`Source/`, zero graphics APIs) from optional GPU bindings (`Adapters/`). The `HoloUI` CMake target has **zero graphics API dependencies** (`Vulkan` and `D3D11` live outside `Source/` under `Adapters/` as optional standalone adapter targets/examples: `HoloVulkan`, `HoloD3D11`, and the convenience interface `HoloBackends`). When adding HoloUI via `add_subdirectory(...)`, `HOLO_BUILD_ADAPTERS` defaults to `OFF`, so your engine only pulls in `HoloUI` and the HLSL shader templates in `Source/Shader/` (`UI.hlsl`, `Effect.hlsl`, also exposed in C++ via `holo::shader::uiHlslSource()` and `holo::shader::effectHlslSource()`).

When optional adapters are enabled, `Source/Shader/UI.hlsl` and `Source/Shader/Effect.hlsl` are compiled/translated at build time by CMake (`dxc -spirv` -> SPIR-V for Vulkan and `fxc` -> Shader Model 5.0 DXBC for Direct3D 11)—so zero external shader files need to be shipped alongside your executable at runtime.

---

## 0. Pure-Core / Custom Renderer Integration (`HoloUI` Target, Zero Graphics APIs)

Link **only `holo::HoloUI`** when plugging HoloUI directly into your own engine renderer (e.g., Vulkan, DX12, Metal, WebGPU) with zero graphics SDK or shader compiler build dependencies.

- Raw HLSL sources stay in `Source/Shader/UI.hlsl` and `Source/Shader/Effect.hlsl` and are available directly in C++ via `holo::shader::uiHlslSource()` / `holo::shader::effectHlslSource()` (`#include "Shader/ShaderSources.h"`, automatically included by `"Core/Holo.h"`).

`RenderPlanner::build` resolves the offscreen layer stack, half-resolution Gaussian blurs (`blurRadius > 3.0f`), backdrop blur copies, `R8_UNORM` font atlas data (`pixelsR8()`), and a 64-bit `geometryHash` into a reusable `holo::RenderPlan`:

```cpp
holo::Context ui;
holo::RenderPlan plan;

while (running) {
    ui.beginFrame(width, height, mouseX, mouseY, mouseDown, dt);
    holo::window("Overlay");
    holo::text("Zero Graphics API dependencies linked.");
    holo::end();
    ui.endFrame();

    holo::RenderPlannerOptions opts;
    opts.flipFramebufferUvY = false;
    holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), opts, plan);

    if (plan.hasAtlasData && plan.atlasRevision != uploadedAtlasRevision) {
        uploadR8Texture(plan.atlasWidth, plan.atlasHeight, plan.atlasPixelsR8);
        uploadedAtlasRevision = plan.atlasRevision;
    }
    if (plan.geometryHash != uploadedGeometryHash) {
        uploadVertexAndIndexBuffers(plan.uiVertices, plan.uiIndices);
        uploadedGeometryHash = plan.geometryHash;
    }
    executeRenderSteps(plan.offscreenTargets, plan.effectVertices, plan.steps);
}
```

Key format details for custom shaders/input layouts:
- `DrawVertex` packs `primaryColor`, `secondaryColor`, and `borderColor` as 32-bit `R8G8B8A8_UNORM` (`uint32_t`).
- `FontAtlas::pixelsR8()` stores 1 byte per pixel (`R8_UNORM`); glyph vertices set `borderStyle = 1.0f` (`extraParams.x > 0.5`).
- `RenderStepKind` drives the renderer loop (`BeginTarget`, `DrawBatch`, `CopyBackdrop`, `EffectQuad` with `EffectQuadMode::BlurPass` / `CompositeLayer` / `CompositeBackdrop`) over `plan.offscreenTargets` (`kMainRenderTarget` = `0`, `kUserBackdropTarget` = `0xFFFFFFFFu`).
- `Source/Shader/UI.hlsl` & `Effect.hlsl` support `-DHOLO_TARGET_VULKAN` (push constants + Vulkan NDC Y), `-DHOLO_TARGET_OPENGL` (`dxc -spirv` -> `spirv-cross --glsl-emit-ubo-as-plain-uniforms` for OpenGL/GLSL), and the default `cbuffer : register(b0)` / `t0` / `s0` path (Direct3D 11 DXBC, Direct3D 12 DXIL, or Metal/WebGPU cross-compilation). Use `opts.flipFramebufferUvY = true` in `RenderPlannerOptions` for bottom-up framebuffer APIs like OpenGL.

---

## 1. Vulkan 1.1+ / 1.3 Adapter (`HoloVulkan`, `Vulkan/VulkanBackend.h`)

Available on **Linux** and **Windows** (`HOLO_HAS_VULKAN`). Links against official `Vulkan::Vulkan`. Uses an internal block sub-allocator (`VulkanBlockAllocator`), triple-buffered (`framesInFlight = 3`) host-coherent buffers, `VK_FORMAT_R8_UNORM` font atlas, and non-blocking staging uploads queued onto `prepareFrame(...)`.

### Struct & Class Declaration

```cpp
namespace holo {

struct VulkanBackendInfo {
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex = 0;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    uint32_t subpass = 0;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    bool useDynamicRendering = false;
    VkFormat colorFormat = VK_FORMAT_B8G8R8A8_UNORM;
    uint32_t framesInFlight = 3;
};

class VulkanBackend {
public:
    VulkanBackend(
        Context& context,
        VkPhysicalDevice physicalDevice,
        VkDevice device,
        VkQueue graphicsQueue,
        uint32_t queueFamilyIndex,
        VkRenderPass renderPass,
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
    VulkanBackend(Context& context, const VulkanBackendInfo& info);
    ~VulkanBackend();

    VulkanBackend(const VulkanBackend&) = delete;
    VulkanBackend& operator=(const VulkanBackend&) = delete;

    bool isValid() const;

    void prepareFrame(VkCommandBuffer transferAndOffscreenCmd);
    void render(VkCommandBuffer commandBuffer);

    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(VkImageView imageView, VkSampler sampler = VK_NULL_HANDLE);
    void destroyTexture(TextureId textureId);

    size_t allocatedMemoryBlockCount() const;
};

}
```

### Method Reference

- **Constructors (`VkRenderPass` or Vulkan 1.3 Dynamic Rendering)**:
  - Traditional `VkRenderPass`: pass `renderPass` and `subpass` (`useDynamicRendering = false`).
  - **Vulkan 1.3 Dynamic Rendering**: set `info.useDynamicRendering = true` and `info.colorFormat = <swapchain VkFormat>`, leaving `info.renderPass = VK_NULL_HANDLE`.
  - Ensure `vkDeviceWaitIdle(device)` has completed before destroying `VulkanBackend`.
- **`prepareFrame(transferAndOffscreenCmd)`**:
  - Call **outside** an active `vkCmdBeginRenderPass` / `vkCmdBeginRendering` scope to flush queued `createTextureRgba8` / font-atlas transfers and record offscreen layer and blur passes with zero CPU-GPU stalls.
  - *Automatic Fallback*: If you skip calling `prepareFrame(...)` and only call `render(commandBuffer)`, `VulkanBackend` submits pending work via a transient command buffer using `graphicsQueue` (if provided).
- **`render(commandBuffer)`**: Call **inside** your active `vkCmdBeginRenderPass` or `vkCmdBeginRendering` scope.
- **`createTextureRgba8(width, height, pixels)`**: Sub-allocates an owned `VK_FORMAT_R8G8B8A8_UNORM` `VkImage` + staging upload without blocking on `vkQueueWaitIdle`; uploaded on the next `prepareFrame(...)`.
- **`registerExternalTexture(imageView, sampler)`**: Wraps an application-owned `VkImageView` (`VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`) without taking ownership.

### Dynamic Rendering Integration Example

```cpp
holo::VulkanBackendInfo info;
info.physicalDevice = physicalDevice;
info.device = device;
info.useDynamicRendering = true;
info.colorFormat = VK_FORMAT_B8G8R8A8_UNORM;

holo::VulkanBackend backend(ui, info);

vkBeginCommandBuffer(cmd, &beginInfo);
backend.prepareFrame(cmd);
vkCmdBeginRendering(cmd, &renderingInfo);
backend.render(cmd);
vkCmdEndRendering(cmd);
vkEndCommandBuffer(cmd);
```

---

## 2. Direct3D 11 Adapter (`HoloD3D11`, `D3D11/D3D11Backend.h`)

Available on **Windows** (`HOLO_HAS_D3D11`). Links against `d3d11.lib` and `dxgi.lib` with `fxc.exe` SM 5.0 DXBC bytecode.

### Class Declaration

```cpp
namespace holo {

class D3D11Backend {
public:
    D3D11Backend(
        Context& context,
        ID3D11Device* device,
        ID3D11DeviceContext* deviceContext = nullptr);
    ~D3D11Backend();

    D3D11Backend(const D3D11Backend&) = delete;
    D3D11Backend& operator=(const D3D11Backend&) = delete;

    bool isValid() const;
    void render(ID3D11DeviceContext* overrideContext = nullptr);

    void setPreserveHostState(bool preserve);
    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(ID3D11ShaderResourceView* srv);
    void destroyTexture(TextureId textureId);
};

}
```

### Method Reference

- **`render(overrideContext)`**: Executes `RenderPlan` steps onto the currently bound RTV/DSV, uploads `R8_UNORM` font atlas changes, skips redundant vertex/index uploads via `geometryHash`, and saves/restores D3D11 pipeline state when `preserveHostState` is `true`.
