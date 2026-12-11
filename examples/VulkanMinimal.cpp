#include "Core/Holo.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>
#elif defined(__linux__)
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_xlib.h>
#endif

namespace {
constexpr float kDefaultDeltaTime = 1.0f / 60.0f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxDeltaTime = 0.1f;
constexpr int kSmokeTestFrameCount = 2;

struct MinimalVulkanState {
    int width = 760;
    int height = 520;
    bool isMinimized = false;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float volume = 0.65f;
    int saveCount = 0;
};

struct VulkanSwapchainState {
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D extent{};
    std::vector<VkImageView> imageViews;
    std::vector<VkFramebuffer> framebuffers;
};

void buildMinimalUI(holo::Context& ui, MinimalVulkanState& state, float deltaTime) {
    ui.beginFrame(
        static_cast<float>(state.width),
        static_cast<float>(state.height),
        state.mouseX,
        state.mouseY,
        state.mouseDown,
        deltaTime);

    const auto panelStyle = holo::style()
        .width(340)
        .margin(60, holo::Auto)
        .padding(20)
        .radius(16);

    const auto primaryStyle = holo::style()
        .background(holo::linearGradient(135.0f, "#4a8cff", "#7c3aed"))
        .color("#ffffff")
        .borderColor("transparent")
        .hover(holo::style().scale(1.02f))
        .active(holo::style().scale(0.98f))
        .transition(0.18f, holo::EaseOut);

    holo::window("Einstellungen", panelStyle);
    holo::text("Hallo aus dem Vulkan-Minimalbeispiel!");
    holo::slider("Lautstärke", state.volume, 0.0f, 1.0f);
    if (holo::button("Speichern", primaryStyle)) {
        state.saveCount += 1;
    }
    if (state.saveCount > 0) {
        holo::text(
            "Gespeichert (" + std::to_string(state.saveCount) + "x)",
            holo::style().fontSize(13).color(holo::var("success")));
    }
    holo::end();

    ui.endFrame();
}

VkSurfaceFormatKHR chooseSurfaceFormat(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface) {
    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, nullptr);
    if (formatCount == 0) {
        return {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    }
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, formats.data());
    if (formats[0].format == VK_FORMAT_UNDEFINED) {
        return {VK_FORMAT_B8G8R8A8_UNORM, formats[0].colorSpace};
    }
    for (const VkSurfaceFormatKHR& candidate : formats) {
        if (candidate.format == VK_FORMAT_B8G8R8A8_UNORM || candidate.format == VK_FORMAT_R8G8B8A8_UNORM) {
            return candidate;
        }
    }
    return formats[0];
}

void destroySwapchainResources(VkDevice device, VulkanSwapchainState& swapState) {
    for (VkFramebuffer framebuffer : swapState.framebuffers) {
        if (framebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(device, framebuffer, nullptr);
        }
    }
    swapState.framebuffers.clear();
    for (VkImageView view : swapState.imageViews) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, view, nullptr);
        }
    }
    swapState.imageViews.clear();
    if (swapState.swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device, swapState.swapchain, nullptr);
        swapState.swapchain = VK_NULL_HANDLE;
    }
}

bool recreateSwapchainResources(
    VkPhysicalDevice physicalDevice,
    VkDevice device,
    VkSurfaceKHR surface,
    VkSurfaceFormatKHR surfaceFormat,
    VkRenderPass renderPass,
    MinimalVulkanState& state,
    VulkanSwapchainState& swapState) {
    vkDeviceWaitIdle(device);

    VkSurfaceCapabilitiesKHR capabilities{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &capabilities) != VK_SUCCESS) {
        return false;
    }

    VkExtent2D extent = capabilities.currentExtent;
    if (extent.width == UINT32_MAX || extent.width == 0 || extent.height == 0) {
        extent.width = static_cast<uint32_t>(std::max(1, state.width));
        extent.height = static_cast<uint32_t>(std::max(1, state.height));
    }
    extent.width = std::clamp(extent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
    extent.height = std::clamp(extent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    if (extent.width == 0 || extent.height == 0) {
        return false;
    }

    uint32_t minImageCount = std::max(capabilities.minImageCount, 2u);
    if (capabilities.maxImageCount > 0 && minImageCount > capabilities.maxImageCount) {
        minImageCount = capabilities.maxImageCount;
    }

    destroySwapchainResources(device, swapState);

    VkSwapchainCreateInfoKHR swapchainInfo{};
    swapchainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchainInfo.surface = surface;
    swapchainInfo.minImageCount = minImageCount;
    swapchainInfo.imageFormat = surfaceFormat.format;
    swapchainInfo.imageColorSpace = surfaceFormat.colorSpace;
    swapchainInfo.imageExtent = extent;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchainInfo.preTransform = capabilities.currentTransform;
    swapchainInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swapchainInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swapchainInfo.clipped = VK_TRUE;

    if (vkCreateSwapchainKHR(device, &swapchainInfo, nullptr, &swapState.swapchain) != VK_SUCCESS) {
        return false;
    }

    uint32_t imageCount = 0;
    vkGetSwapchainImagesKHR(device, swapState.swapchain, &imageCount, nullptr);
    if (imageCount == 0) {
        destroySwapchainResources(device, swapState);
        return false;
    }
    std::vector<VkImage> images(imageCount);
    vkGetSwapchainImagesKHR(device, swapState.swapchain, &imageCount, images.data());

    swapState.extent = extent;
    swapState.imageViews.resize(imageCount, VK_NULL_HANDLE);
    swapState.framebuffers.resize(imageCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < imageCount; i++) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = images[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = surfaceFormat.format;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(device, &viewInfo, nullptr, &swapState.imageViews[i]) != VK_SUCCESS) {
            destroySwapchainResources(device, swapState);
            return false;
        }

        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = renderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &swapState.imageViews[i];
        fbInfo.width = extent.width;
        fbInfo.height = extent.height;
        fbInfo.layers = 1;
        if (vkCreateFramebuffer(device, &fbInfo, nullptr, &swapState.framebuffers[i]) != VK_SUCCESS) {
            destroySwapchainResources(device, swapState);
            return false;
        }
    }

    state.width = static_cast<int>(extent.width);
    state.height = static_cast<int>(extent.height);
    return true;
}

int runVulkanLoop(
    VkInstance instance,
    VkSurfaceKHR surface,
    MinimalVulkanState& state,
    bool smokeTest,
    bool (*pumpEvents)(MinimalVulkanState&, void*),
    void* platformData) {
    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        return 1;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data());
    VkPhysicalDevice physicalDevice = gpus[0];

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueProperties(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueProperties.data());

    uint32_t queueFamily = UINT32_MAX;
    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        VkBool32 hasSurfaceSupport = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, i, surface, &hasSurfaceSupport);
        if ((queueProperties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u && hasSurfaceSupport == VK_TRUE) {
            queueFamily = i;
            break;
        }
    }
    if (queueFamily == UINT32_MAX) {
        return 1;
    }

    const float queuePriority = 1.0f;
    VkDeviceQueueCreateInfo queueCreateInfo{};
    queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueCreateInfo.queueFamilyIndex = queueFamily;
    queueCreateInfo.queueCount = 1;
    queueCreateInfo.pQueuePriorities = &queuePriority;

    const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo deviceCreateInfo{};
    deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceCreateInfo.queueCreateInfoCount = 1;
    deviceCreateInfo.pQueueCreateInfos = &queueCreateInfo;
    deviceCreateInfo.enabledExtensionCount = 1;
    deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions;

    VkDevice device = VK_NULL_HANDLE;
    if (vkCreateDevice(physicalDevice, &deviceCreateInfo, nullptr, &device) != VK_SUCCESS) {
        return 1;
    }
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, queueFamily, 0, &queue);

    const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(physicalDevice, surface);

    VkAttachmentDescription colorAttachment{};
    colorAttachment.format = surfaceFormat.format;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &colorAttachment;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    if (vkCreateRenderPass(device, &renderPassInfo, nullptr, &renderPass) != VK_SUCCESS) {
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VulkanSwapchainState swapState;
    if (!recreateSwapchainResources(
            physicalDevice,
            device,
            surface,
            surfaceFormat,
            renderPass,
            state,
            swapState)) {
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamily;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        destroySwapchainResources(device, swapState);
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        vkDestroyCommandPool(device, commandPool, nullptr);
        destroySwapchainResources(device, swapState);
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VkSemaphore acquireSemaphore = VK_NULL_HANDLE;
    VkSemaphore renderSemaphore = VK_NULL_HANDLE;
    if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &acquireSemaphore) != VK_SUCCESS ||
        vkCreateSemaphore(device, &semaphoreInfo, nullptr, &renderSemaphore) != VK_SUCCESS) {
        if (acquireSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, acquireSemaphore, nullptr);
        }
        if (renderSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, renderSemaphore, nullptr);
        }
        vkDestroyCommandPool(device, commandPool, nullptr);
        destroySwapchainResources(device, swapState);
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    int exitCode = 0;
    {
        holo::Context ui;
        holo::VulkanBackend backend(ui, physicalDevice, device, queue, queueFamily, renderPass);
        if (!backend.isValid()) {
            exitCode = 1;
        } else {
            int renderedFrames = 0;
            auto previousTime = std::chrono::steady_clock::now();
            while (pumpEvents(state, platformData)) {
                if (state.isMinimized || state.width <= 0 || state.height <= 0) {
                    continue;
                }
                if (static_cast<uint32_t>(state.width) != swapState.extent.width ||
                    static_cast<uint32_t>(state.height) != swapState.extent.height) {
                    if (!recreateSwapchainResources(
                            physicalDevice,
                            device,
                            surface,
                            surfaceFormat,
                            renderPass,
                            state,
                            swapState)) {
                        exitCode = 1;
                        break;
                    }
                }

                uint32_t imageIndex = 0;
                const VkResult acquireResult = vkAcquireNextImageKHR(
                    device,
                    swapState.swapchain,
                    UINT64_MAX,
                    acquireSemaphore,
                    VK_NULL_HANDLE,
                    &imageIndex);
                if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) {
                    if (!recreateSwapchainResources(
                            physicalDevice,
                            device,
                            surface,
                            surfaceFormat,
                            renderPass,
                            state,
                            swapState)) {
                        exitCode = 1;
                        break;
                    }
                    continue;
                }
                if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) {
                    exitCode = 1;
                    break;
                }

                const auto currentTime = std::chrono::steady_clock::now();
                float deltaTime = kDefaultDeltaTime;
                if (!smokeTest && renderedFrames > 0) {
                    const float rawSeconds = std::chrono::duration<float>(currentTime - previousTime).count();
                    deltaTime = std::clamp(rawSeconds, kMinDeltaTime, kMaxDeltaTime);
                }
                previousTime = currentTime;

                buildMinimalUI(ui, state, deltaTime);

                vkResetCommandBuffer(commandBuffer, 0);
                VkCommandBufferBeginInfo beginInfo{};
                beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                vkBeginCommandBuffer(commandBuffer, &beginInfo);

                backend.prepareFrame(commandBuffer);

                VkClearValue clearValue{};
                clearValue.color = {{0.09f, 0.09f, 0.13f, 1.0f}};

                VkRenderPassBeginInfo passBeginInfo{};
                passBeginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
                passBeginInfo.renderPass = renderPass;
                passBeginInfo.framebuffer = swapState.framebuffers[imageIndex];
                passBeginInfo.renderArea.extent = swapState.extent;
                passBeginInfo.clearValueCount = 1;
                passBeginInfo.pClearValues = &clearValue;

                vkCmdBeginRenderPass(commandBuffer, &passBeginInfo, VK_SUBPASS_CONTENTS_INLINE);
                backend.render(commandBuffer);
                vkCmdEndRenderPass(commandBuffer);
                vkEndCommandBuffer(commandBuffer);

                const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
                VkSubmitInfo submitInfo{};
                submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                submitInfo.waitSemaphoreCount = 1;
                submitInfo.pWaitSemaphores = &acquireSemaphore;
                submitInfo.pWaitDstStageMask = &waitStage;
                submitInfo.commandBufferCount = 1;
                submitInfo.pCommandBuffers = &commandBuffer;
                submitInfo.signalSemaphoreCount = 1;
                submitInfo.pSignalSemaphores = &renderSemaphore;
                vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);

                VkPresentInfoKHR presentInfo{};
                presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
                presentInfo.waitSemaphoreCount = 1;
                presentInfo.pWaitSemaphores = &renderSemaphore;
                presentInfo.swapchainCount = 1;
                presentInfo.pSwapchains = &swapState.swapchain;
                presentInfo.pImageIndices = &imageIndex;
                const VkResult presentResult = vkQueuePresentKHR(queue, &presentInfo);
                vkQueueWaitIdle(queue);
                if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR) {
                    if (!recreateSwapchainResources(
                            physicalDevice,
                            device,
                            surface,
                            surfaceFormat,
                            renderPass,
                            state,
                            swapState)) {
                        exitCode = 1;
                        break;
                    }
                } else if (presentResult != VK_SUCCESS) {
                    exitCode = 1;
                    break;
                }

                renderedFrames += 1;
                if (smokeTest && renderedFrames >= kSmokeTestFrameCount) {
                    break;
                }
            }
        }
    }

    vkDeviceWaitIdle(device);
    vkDestroySemaphore(device, renderSemaphore, nullptr);
    vkDestroySemaphore(device, acquireSemaphore, nullptr);
    vkDestroyCommandPool(device, commandPool, nullptr);
    destroySwapchainResources(device, swapState);
    vkDestroyRenderPass(device, renderPass, nullptr);
    vkDestroyDevice(device, nullptr);
    return exitCode;
}

#if defined(_WIN32)

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<MinimalVulkanState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (state != nullptr) {
        switch (msg) {
        case WM_SIZE:
            state->isMinimized = (wParam == SIZE_MINIMIZED || LOWORD(lParam) == 0 || HIWORD(lParam) == 0);
            if (!state->isMinimized) {
                state->width = LOWORD(lParam);
                state->height = HIWORD(lParam);
            }
            return 0;
        case WM_MOUSEMOVE:
            state->mouseX = static_cast<float>(GET_X_LPARAM(lParam));
            state->mouseY = static_cast<float>(GET_Y_LPARAM(lParam));
            return 0;
        case WM_LBUTTONDOWN:
            state->mouseDown = true;
            SetCapture(hwnd);
            return 0;
        case WM_LBUTTONUP:
            state->mouseDown = false;
            ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            state->mouseDown = false;
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                state->running = false;
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_CLOSE:
            state->running = false;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            state->running = false;
            PostQuitMessage(0);
            return 0;
        default:
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool pumpWin32(MinimalVulkanState& state, void*) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            state.running = false;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (state.running && state.isMinimized) {
        Sleep(10);
    }
    return state.running;
}

int runMinimalVulkan(bool smokeTest) {
    MinimalVulkanState state;
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = wndProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"HoloVulkanMinimalWin";
    RegisterClassExW(&windowClass);

    RECT windowRect{0, 0, state.width, state.height};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"HoloUI - Vulkan Minimal",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        windowRect.right - windowRect.left,
        windowRect.bottom - windowRect.top,
        nullptr,
        nullptr,
        instance,
        &state);
    if (hwnd == nullptr) {
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }
    ShowWindow(hwnd, smokeTest ? SW_HIDE : SW_SHOW);

    const char* instanceExtensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "HoloExampleVulkan";
    appInfo.applicationVersion = 1;
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instanceCreateInfo{};
    instanceCreateInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceCreateInfo.pApplicationInfo = &appInfo;
    instanceCreateInfo.enabledExtensionCount = 2;
    instanceCreateInfo.ppEnabledExtensionNames = instanceExtensions;

    int exitCode = 1;
    VkInstance vkInstance = VK_NULL_HANDLE;
    if (vkCreateInstance(&instanceCreateInfo, nullptr, &vkInstance) == VK_SUCCESS) {
        VkWin32SurfaceCreateInfoKHR surfaceInfo{};
        surfaceInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        surfaceInfo.hinstance = instance;
        surfaceInfo.hwnd = hwnd;
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (vkCreateWin32SurfaceKHR(vkInstance, &surfaceInfo, nullptr, &surface) == VK_SUCCESS) {
            exitCode = runVulkanLoop(vkInstance, surface, state, smokeTest, &pumpWin32, nullptr);
            vkDestroySurfaceKHR(vkInstance, surface, nullptr);
        }
        vkDestroyInstance(vkInstance, nullptr);
    }

    if (IsWindow(hwnd)) {
        DestroyWindow(hwnd);
    }
    UnregisterClassW(windowClass.lpszClassName, instance);
    return exitCode;
}

#elif defined(__linux__)

struct X11Env {
    Display* display = nullptr;
    Atom wmDelete = None;
};

bool pumpX11(MinimalVulkanState& state, void* raw) {
    auto* env = static_cast<X11Env*>(raw);
    while (XPending(env->display) > 0) {
        XEvent event{};
        XNextEvent(env->display, &event);
        if (event.type == ConfigureNotify) {
            state.isMinimized = (event.xconfigure.width <= 0 || event.xconfigure.height <= 0);
            if (!state.isMinimized) {
                state.width = event.xconfigure.width;
                state.height = event.xconfigure.height;
            }
        } else if (event.type == MotionNotify) {
            state.mouseX = static_cast<float>(event.xmotion.x);
            state.mouseY = static_cast<float>(event.xmotion.y);
        } else if (event.type == ButtonPress && event.xbutton.button == Button1) {
            state.mouseDown = true;
        } else if (event.type == ButtonRelease && event.xbutton.button == Button1) {
            state.mouseDown = false;
        } else if (event.type == KeyPress && XLookupKeysym(&event.xkey, 0) == XK_Escape) {
            state.running = false;
        } else if (event.type == ClientMessage && static_cast<Atom>(event.xclient.data.l[0]) == env->wmDelete) {
            state.running = false;
        }
    }
    return state.running;
}

int runMinimalVulkan(bool smokeTest) {
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) {
        return 1;
    }

    MinimalVulkanState state;
    Window window = XCreateSimpleWindow(
        display,
        DefaultRootWindow(display),
        0,
        0,
        static_cast<unsigned int>(state.width),
        static_cast<unsigned int>(state.height),
        1,
        0,
        0);
    XSelectInput(
        display,
        window,
        ExposureMask | KeyPressMask | ButtonPressMask |
            ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    Atom wmDelete = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, window, &wmDelete, 1);
    if (!smokeTest) {
        XMapWindow(display, window);
    }

    const char* instanceExtensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "HoloExampleVulkan";
    appInfo.applicationVersion = 1;
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instanceCreateInfo{};
    instanceCreateInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceCreateInfo.pApplicationInfo = &appInfo;
    instanceCreateInfo.enabledExtensionCount = 2;
    instanceCreateInfo.ppEnabledExtensionNames = instanceExtensions;

    int exitCode = 1;
    VkInstance vkInstance = VK_NULL_HANDLE;
    if (vkCreateInstance(&instanceCreateInfo, nullptr, &vkInstance) == VK_SUCCESS) {
        VkXlibSurfaceCreateInfoKHR surfaceInfo{};
        surfaceInfo.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
        surfaceInfo.dpy = display;
        surfaceInfo.window = window;
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (vkCreateXlibSurfaceKHR(vkInstance, &surfaceInfo, nullptr, &surface) == VK_SUCCESS) {
            X11Env env{display, wmDelete};
            exitCode = runVulkanLoop(vkInstance, surface, state, smokeTest, &pumpX11, &env);
            vkDestroySurfaceKHR(vkInstance, surface, nullptr);
        }
        vkDestroyInstance(vkInstance, nullptr);
    }

    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return exitCode;
}

#endif
}

int main(int argc, char** argv) {
    bool smokeTest = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            smokeTest = true;
        }
    }
    return runMinimalVulkan(smokeTest);
}
