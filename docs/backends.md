# Graphics Backends Integration & API Reference

HoloUI separates UI computation (`holo::Context`) from GPU execution (`OpenGLBackend`, `VulkanBackend`, `D3D11Backend`, `D3D12Backend`). HoloUI never creates a window, swapchain, or graphics device; instead, each backend records or executes draw calls directly using your engine's existing handles.

All shaders are authored once in HLSL under `Source/Shader/UI.hlsl` and `Source/Shader/Effect.hlsl` and compiled/translated at build time by CMake (`dxc -spirv` -> SPIR-V for Vulkan, `dxc -spirv` + `spirv-cross` -> GLSL 330 Core for OpenGL, `dxc` -> Shader Model 6.0 DXIL for Direct3D 12, and `fxc` -> Shader Model 5.0 DXBC for Direct3D 11)—so zero external shader files need to be shipped alongside your executable at runtime.

---

## 1. OpenGL 3.3+ Backend (`OpenGL/OpenGLBackend.h`)

Available on **Linux** and **Windows** (`HOLO_HAS_OPENGL`). Links against official `OpenGL::GL` (`find_package(OpenGL REQUIRED)`) and resolves OpenGL 3.3 Core entry points via `glXGetProcAddressARB` on Linux and `wglGetProcAddress` on Windows.

### Class Declaration

```cpp
namespace holo {

class OpenGLBackend {
public:
    explicit OpenGLBackend(Context& context);
    ~OpenGLBackend();

    OpenGLBackend(const OpenGLBackend&) = delete;
    OpenGLBackend& operator=(const OpenGLBackend&) = delete;

    bool isValid() const;
    void render();

    void setBackdropTexture(TextureId textureId, bool bottomLeftOrigin = true);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(
        ID3D12Resource* resource,
        DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM);
    void destroyTexture(TextureId textureId);
};

}
```

### Method Reference

- **`OpenGLBackend(Context& context)`**: Compiles the embedded GLSL 330 Core UI and Effect shaders, allocates VAO/VBO/IBO and sampler objects, and uploads the initial `1x1` white texture. An OpenGL 3.3+ Core (or Compatibility) context **must be current** on the calling thread when constructing and destroying `OpenGLBackend`.
- **`isValid()`**: Returns `true` if all OpenGL entry points and shader programs compiled and linked cleanly.
- **`render()`**: Uploads `context.drawList()` vertices/indices, synchronizes `context.fontAtlas()` if its `revision()` changed, executes all `Triangles`, `BackdropBlur`, and `PushLayer`/`PopLayer` commands onto the currently bound `GL_DRAW_FRAMEBUFFER`, and **saves and restores** host OpenGL state (`GL_CURRENT_PROGRAM`, `GL_VERTEX_ARRAY_BINDING`, `GL_ARRAY_BUFFER_BINDING`, `GL_DRAW_FRAMEBUFFER_BINDING`, `GL_VIEWPORT`, `GL_SCISSOR_BOX`, `GL_SCISSOR_TEST`, `GL_BLEND`, blend equations/functions, `GL_CULL_FACE`, `GL_DEPTH_TEST`).
- **`setBackdropTexture(textureId, bottomLeftOrigin)`**: Optional. When `textureId != kNoTexture`, `.backdropBlur(...)` samples from `textureId` instead of copying from the active framebuffer via `glCopyTexSubImage2D`. Pass `bottomLeftOrigin = true` for standard OpenGL FBO attachments or `false` for top-down uploaded images.
- **`createTextureRgba8(width, height, pixels)`**: Creates an owned `GL_RGBA8` texture with linear filtering (`GL_LINEAR`, `GL_CLAMP_TO_EDGE`) from 8-bit RGBA pixel data (`width * height * 4` bytes) and returns a `holo::TextureId` usable with `holo::image(...)` or `DrawList::addTexturedRect(...)`.
- **`destroyTexture(textureId)`**: Deletes a texture created by `createTextureRgba8`.

### Integration Example

```cpp
holo::Context ui;
holo::OpenGLBackend backend(ui);

while (running) {
    render3DScene();

    ui.beginFrame(width, height, mouseX, mouseY, mouseDown, dt);
    holo::window("Overlay");
    holo::text("Rendered over OpenGL 3.3+");
    holo::end();
    ui.endFrame();

    backend.render();
    swapBuffers();
}
```

---

## 2. Vulkan 1.1+ Backend (`Vulkan/VulkanBackend.h`)

Available on **Linux** and **Windows** (`HOLO_HAS_VULKAN`). Links against official `Vulkan::Vulkan` (`find_package(Vulkan REQUIRED COMPONENTS glslc)`). Uses triple-buffered (`kFramesInFlight = 3`) host-coherent vertex, index, staging, and effect buffers so CPU updates never stall in-flight GPU command buffers.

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
};

}
```

### Method Reference

- **Constructors**:
  - `VulkanBackend(context, physicalDevice, device, graphicsQueue, queueFamilyIndex, renderPass, samples)` or `VulkanBackend(context, info)` builds `VkPipeline` objects compatible with your `renderPass`, `subpass`, and MSAA `samples` count, plus an internal offscreen `VK_FORMAT_R8G8B8A8_UNORM` render pass for blur and filter layers.
  - Ensure `vkDeviceWaitIdle(device)` has completed before destroying `VulkanBackend`.
- **`prepareFrame(transferAndOffscreenCmd)`**:
  - Call **outside** an active `vkCmdBeginRenderPass` scope (after `ui.endFrame()` and before beginning your main render pass) to record font-atlas buffer-to-image transfers, `PushLayer`/`PopLayer` offscreen render passes, and two-pass Gaussian `BackdropBlur` passes directly into `transferAndOffscreenCmd` with zero CPU-GPU stalls.
  - *Automatic Fallback*: If you skip calling `prepareFrame(...)` and only call `render(commandBuffer)` inside your render pass, `VulkanBackend` automatically submits any required font-atlas upload or offscreen layer pass via its internal transient command pool before recording main-pass draw commands. Calling `prepareFrame(cmd)` explicitly is recommended in multi-buffered pipelines to avoid transient queue submissions.
- **`render(commandBuffer)`**:
  - Call **inside** an active `vkCmdBeginRenderPass` scope matching `renderPass` and `subpass`. Records pipeline binds, dynamic viewport/scissor updates, push constants, descriptor set binds, and `vkCmdDrawIndexed` calls into `commandBuffer`.
- **`createTextureRgba8(width, height, pixels)`**: Allocates a `VK_FORMAT_R8G8B8A8_UNORM` `VkImage`, `VkDeviceMemory`, `VkImageView`, and `VkDescriptorSet`, uploads `pixels`, transitions to `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`, and returns its `TextureId`.
- **`registerExternalTexture(imageView, sampler)`**: Wraps an application-owned `VkImageView` (in `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`) into a HoloUI `TextureId` without taking ownership of the underlying `VkImage`. If `sampler == VK_NULL_HANDLE`, uses HoloUI's linear clamp sampler.
- **`setBackdropTexture(textureId)`**: Sets the registered scene color texture (`VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`) sampled by top-level `.backdropBlur(...)` widgets.
- **`destroyTexture(textureId)`**: Frees the descriptor set (and destroys the `VkImage`/`VkImageView`/`VkDeviceMemory` if created via `createTextureRgba8`).

### Integration Example

```cpp
holo::VulkanBackend backend(ui, physicalDevice, device, graphicsQueue, graphicsQueueFamily, renderPass);

ui.beginFrame(width, height, mouseX, mouseY, mouseDown, dt);
buildApplicationUI();
ui.endFrame();

vkBeginCommandBuffer(cmd, &beginInfo);
backend.prepareFrame(cmd);

vkCmdBeginRenderPass(cmd, &renderPassBegin, VK_SUBPASS_CONTENTS_INLINE);
backend.render(cmd);
vkCmdEndRenderPass(cmd);
vkEndCommandBuffer(cmd);
```

---

## 3. Direct3D 11 Backend (`D3D11/D3D11Backend.h`)

Available on **Windows** (`HOLO_HAS_D3D11`). Links against official Windows SDK `d3d11.lib` and `dxgi.lib` with build-time `fxc.exe` Shader Model 5.0 DXBC bytecode.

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

    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(ID3D11ShaderResourceView* srv);
    void destroyTexture(TextureId textureId);
};

}
```

### Method Reference

- **`D3D11Backend(context, device, deviceContext)`**: Creates vertex/pixel shaders, input layouts, constant buffers, blend/rasterizer/depth-stencil/sampler states, and dynamic vertex/index buffers on `device`. If `deviceContext == nullptr`, automatically queries `device->GetImmediateContext(...)`.
- **`render(overrideContext)`**: Renders `context.drawList()` onto whatever `ID3D11RenderTargetView` is currently bound on `OMGetRenderTargets` of `overrideContext` (or `_immediateContext` if `overrideContext == nullptr`). Automatically snapshots and restores all modified D3D11 pipeline bindings (shaders, input layout, topology, vertex/index/constant buffers, blend state, rasterizer state, depth-stencil state, viewports, scissor rects, SRVs, samplers, and RTV/DSV targets).
- **`setBackdropTexture(textureId)`**: Optional. If `kNoTexture` (default), `.backdropBlur(...)` automatically copies the currently bound 2D render target resource via `CopyResource` before blurring. Passing an explicit `TextureId` samples that texture instead (useful when rendering onto an MSAA swapchain backbuffer).
- **`createTextureRgba8(width, height, pixels)`**: Creates an `ID3D11Texture2D` (`DXGI_FORMAT_R8G8B8A8_UNORM`) and `ID3D11ShaderResourceView` from RGBA8 pixels.
- **`registerExternalTexture(srv)`**: Registers an existing `ID3D11ShaderResourceView*` (retaining a `ComPtr` reference until `destroyTexture`) and returns a `TextureId`.
- **`destroyTexture(textureId)`**: Releases the texture entry from the backend's map.

### Integration Example

```cpp
holo::Context ui;
holo::D3D11Backend backend(ui, d3d11Device, d3d11Context);

d3d11Context->OMSetRenderTargets(1, &backBufferRtv, nullptr);
d3d11Context->ClearRenderTargetView(backBufferRtv, clearColor);

ui.beginFrame(width, height, mouseX, mouseY, mouseDown, dt);
buildApplicationUI();
ui.endFrame();

backend.render();
swapChain->Present(1, 0);
```

---

## 4. Direct3D 12 Backend (`D3D12/D3D12Backend.h`)

Available on **Windows** (`HOLO_HAS_D3D12`). Links against official Windows SDK `d3d12.lib` and `dxgi.lib` with build-time `fxc.exe` Shader Model 5.0 DXBC bytecode. Manages its own shader-visible `CBV_SRV_UAV` descriptor heap (`512` descriptors), internal offscreen `RTV` descriptor heap (`64` descriptors), and triple-buffered (`kFramesInFlight = 3`) persistently mapped upload heaps.

### Class Declaration

```cpp
namespace holo {

class D3D12Backend {
public:
    D3D12Backend(
        Context& context,
        ID3D12Device* device,
        DXGI_FORMAT rtvFormat = DXGI_FORMAT_R8G8B8A8_UNORM,
        ID3D12CommandQueue* uploadQueue = nullptr);
    ~D3D12Backend();

    D3D12Backend(const D3D12Backend&) = delete;
    D3D12Backend& operator=(const D3D12Backend&) = delete;

    bool isValid() const;
    void render(ID3D12GraphicsCommandList* commandList);
    void render(
        ID3D12GraphicsCommandList* commandList,
        D3D12_CPU_DESCRIPTOR_HANDLE currentRtvHandle);

    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(
        ID3D12Resource* resource,
        DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM);
    void destroyTexture(TextureId textureId);
};

}
```

### Method Reference

- **`D3D12Backend(context, device, rtvFormat, uploadQueue)`**:
  - `rtvFormat`: Must match the `DXGI_FORMAT` of the target render target view (defaults to `DXGI_FORMAT_R8G8B8A8_UNORM`).
  - `uploadQueue`: Optional `D3D12_COMMAND_LIST_TYPE_DIRECT` queue used by `createTextureRgba8(...)` for synchronous one-shot texture uploads. Note that the dynamic font atlas and internal `1x1` white texture upload directly inside `render(commandList, ...)` on your frame command list, so `uploadQueue` is only needed when calling `createTextureRgba8(...)`.
- **`render(commandList, currentRtvHandle)`** *(Recommended)*:
  - Records dynamic font-atlas uploads + barriers, offscreen `PushLayer`/`PopLayer` filter/opacity passes, two-pass `BackdropBlur` passes, re-binds `currentRtvHandle`, and records all UI `DrawIndexedInstanced` batches into `commandList`. The target resource backing `currentRtvHandle` must be in `D3D12_RESOURCE_STATE_RENDER_TARGET`.
- **`render(commandList)`**:
  - Convenience overload when no offscreen `PushLayer`/`BackdropBlur` RTV switch needs to restore a render target handle (assumes the caller already called `commandList->OMSetRenderTargets(...)`). Prefer `render(commandList, currentRtvHandle)` whenever `.backdropBlur(...)`, `.blur(...)`, `.brightness(...)`, `.grayscale(...)`, or container `.opacity(...)` effects are used so the backend can restore `currentRtvHandle` after offscreen passes.
- **`createTextureRgba8(width, height, pixels)`**: Creates a default-heap `ID3D12Resource` (`DXGI_FORMAT_R8G8B8A8_UNORM`), uploads `pixels` via `_uploadQueue`, transitions to `D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE`, allocates an SRV slot in the backend's descriptor heap, and returns a `TextureId`.
- **`setBackdropTexture(textureId)`**: Sets the scene texture sampled by top-level `.backdropBlur(...)` commands.
- **`destroyTexture(textureId)`**: Releases the `ID3D12Resource` and recycles its SRV descriptor slot. Ensure in-flight GPU work referencing the texture has completed via fence before calling `destroyTexture` or destroying `D3D12Backend`.

### Integration Example

```cpp
holo::Context ui;
holo::D3D12Backend backend(ui, d3d12Device, DXGI_FORMAT_R8G8B8A8_UNORM, commandQueue);

commandList->OMSetRenderTargets(1, &currentBackBufferRtv, FALSE, nullptr);
commandList->ClearRenderTargetView(currentBackBufferRtv, clearColor, 0, nullptr);

ui.beginFrame(width, height, mouseX, mouseY, mouseDown, dt);
buildApplicationUI();
ui.endFrame();

backend.render(commandList, currentBackBufferRtv);
```
