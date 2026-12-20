#include "ShopLinuxHost.h"
#include "ShopWin32Host.h"

#if (defined(_WIN32) || defined(__linux__)) && defined(HOLO_HAS_VULKAN)
#include "Vulkan/VulkanBackend.h"

#include <vulkan/vulkan.h>
#if defined(_WIN32)
#include <vulkan/vulkan_win32.h>
#elif defined(__linux__)
#include <vulkan/vulkan_xlib.h>
#if defined(HOLO_HAS_WAYLAND)
#include <vulkan/vulkan_wayland.h>
#endif
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

namespace {
constexpr uint32_t kFramesInFlight = 2;

struct QueueFamilySelection {
    uint32_t graphics = UINT32_MAX;
    uint32_t present = UINT32_MAX;

    bool isComplete() const {
        return graphics != UINT32_MAX && present != UINT32_MAX;
    }
};

QueueFamilySelection findQueueFamilies(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    std::vector<VkQueueFamilyProperties> props(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, props.data());

    QueueFamilySelection sel;
    for (uint32_t i = 0; i < count; i++) {
        const bool hasGraphics = (props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u;
        VkBool32 presentSupport = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &presentSupport);
        if (hasGraphics && presentSupport == VK_TRUE) {
            sel.graphics = i;
            sel.present = i;
            return sel;
        }
        if (hasGraphics && sel.graphics == UINT32_MAX) {
            sel.graphics = i;
        }
        if (presentSupport == VK_TRUE && sel.present == UINT32_MAX) {
            sel.present = i;
        }
    }
    return sel;
}

bool supportsSwapchainExtension(VkPhysicalDevice gpu) {
    uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> exts(count);
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, exts.data());
    for (const VkExtensionProperties& ext : exts) {
        if (std::strcmp(ext.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
            return true;
        }
    }
    return false;
}

int scorePhysicalDevice(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    if (!supportsSwapchainExtension(gpu)) {
        return -1;
    }
    const QueueFamilySelection q = findQueueFamilies(gpu, surface);
    if (!q.isComplete()) {
        return -1;
    }
    uint32_t formatCount = 0;
    uint32_t presentCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &formatCount, nullptr);
    vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &presentCount, nullptr);
    if (formatCount == 0 || presentCount == 0) {
        return -1;
    }
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
        return 1000;
    }
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
        return 500;
    }
    return 100;
}

VkSurfaceFormatKHR chooseSurfaceFormat(VkPhysicalDevice gpu, VkSurfaceKHR surface) {
    uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data());
    for (const VkSurfaceFormatKHR& f : formats) {
        if (f.format == VK_FORMAT_B8G8R8A8_UNORM &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return f;
        }
    }
    for (const VkSurfaceFormatKHR& f : formats) {
        if (f.format == VK_FORMAT_R8G8B8A8_UNORM || f.format == VK_FORMAT_B8G8R8A8_UNORM) {
            return f;
        }
    }
    return formats[0];
}

struct VulkanSwapchainContext {
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    QueueFamilySelection queueFamilies{};
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkQueue presentQueue = VK_NULL_HANDLE;

    VkSurfaceFormatKHR surfaceFormat{};
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D extent{};
    std::vector<VkImage> images;
    std::vector<VkImageView> imageViews;
    std::vector<VkFramebuffer> framebuffers;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, kFramesInFlight> commandBuffers{};
    std::array<VkSemaphore, kFramesInFlight> imageAvailable{};
    std::array<VkFence, kFramesInFlight> inFlight{};
    std::vector<VkSemaphore> renderFinished;

    ~VulkanSwapchainContext() {
        destroyAll();
    }

    bool initWithSurface(
        const char* platformSurfaceExt,
        const std::function<VkResult(VkInstance, VkSurfaceKHR*)>& createSurfaceFn,
        int width,
        int height) {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "EmberMarket";
        appInfo.apiVersion = VK_API_VERSION_1_1;

        const char* instanceExts[] = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            platformSurfaceExt
        };
        VkInstanceCreateInfo instInfo{};
        instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        instInfo.pApplicationInfo = &appInfo;
        instInfo.enabledExtensionCount = 2;
        instInfo.ppEnabledExtensionNames = instanceExts;
        if (vkCreateInstance(&instInfo, nullptr, &instance) != VK_SUCCESS) {
            return false;
        }

        if (createSurfaceFn(instance, &surface) != VK_SUCCESS) {
            return false;
        }

        uint32_t gpuCount = 0;
        vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr);
        if (gpuCount == 0) {
            return false;
        }
        std::vector<VkPhysicalDevice> gpus(gpuCount);
        vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data());

        int bestScore = -1;
        for (VkPhysicalDevice gpu : gpus) {
            const int s = scorePhysicalDevice(gpu, surface);
            if (s > bestScore) {
                bestScore = s;
                physicalDevice = gpu;
            }
        }
        if (physicalDevice == VK_NULL_HANDLE) {
            return false;
        }

        queueFamilies = findQueueFamilies(physicalDevice, surface);
        const float queuePriority = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> queueInfos;
        VkDeviceQueueCreateInfo gfxQueueInfo{};
        gfxQueueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        gfxQueueInfo.queueFamilyIndex = queueFamilies.graphics;
        gfxQueueInfo.queueCount = 1;
        gfxQueueInfo.pQueuePriorities = &queuePriority;
        queueInfos.push_back(gfxQueueInfo);
        if (queueFamilies.present != queueFamilies.graphics) {
            VkDeviceQueueCreateInfo presentQueueInfo{};
            presentQueueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            presentQueueInfo.queueFamilyIndex = queueFamilies.present;
            presentQueueInfo.queueCount = 1;
            presentQueueInfo.pQueuePriorities = &queuePriority;
            queueInfos.push_back(presentQueueInfo);
        }

        const char* deviceExts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo devInfo{};
        devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        devInfo.queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size());
        devInfo.pQueueCreateInfos = queueInfos.data();
        devInfo.enabledExtensionCount = 1;
        devInfo.ppEnabledExtensionNames = deviceExts;
        if (vkCreateDevice(physicalDevice, &devInfo, nullptr, &device) != VK_SUCCESS) {
            return false;
        }

        vkGetDeviceQueue(device, queueFamilies.graphics, 0, &graphicsQueue);
        vkGetDeviceQueue(device, queueFamilies.present, 0, &presentQueue);

        surfaceFormat = chooseSurfaceFormat(physicalDevice, surface);
        if (!createRenderPass()) {
            return false;
        }
        if (!createSyncAndCommands()) {
            return false;
        }
        return recreateSwapchain(width, height);
    }

    bool createRenderPass() {
        VkAttachmentDescription colorAtt{};
        colorAtt.format = surfaceFormat.format;
        colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorAtt.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &colorAtt;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;
        rpInfo.dependencyCount = 1;
        rpInfo.pDependencies = &dep;
        return vkCreateRenderPass(device, &rpInfo, nullptr, &renderPass) == VK_SUCCESS;
    }

    bool createSyncAndCommands() {
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = queueFamilies.graphics;
        if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
            return false;
        }

        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = kFramesInFlight;
        if (vkAllocateCommandBuffers(device, &allocInfo, commandBuffers.data()) != VK_SUCCESS) {
            return false;
        }

        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (uint32_t i = 0; i < kFramesInFlight; i++) {
            if (vkCreateSemaphore(device, &semInfo, nullptr, &imageAvailable[i]) != VK_SUCCESS ||
                vkCreateFence(device, &fenceInfo, nullptr, &inFlight[i]) != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    void destroySwapchainObjects() {
        for (VkSemaphore sem : renderFinished) {
            if (sem != VK_NULL_HANDLE) {
                vkDestroySemaphore(device, sem, nullptr);
            }
        }
        renderFinished.clear();
        for (VkFramebuffer fb : framebuffers) {
            if (fb != VK_NULL_HANDLE) {
                vkDestroyFramebuffer(device, fb, nullptr);
            }
        }
        framebuffers.clear();
        for (VkImageView view : imageViews) {
            if (view != VK_NULL_HANDLE) {
                vkDestroyImageView(device, view, nullptr);
            }
        }
        imageViews.clear();
        images.clear();
        if (swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device, swapchain, nullptr);
            swapchain = VK_NULL_HANDLE;
        }
    }

    bool recreateSwapchain(int width, int height) {
        vkDeviceWaitIdle(device);
        destroySwapchainObjects();

        VkSurfaceCapabilitiesKHR caps{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &caps) != VK_SUCCESS) {
            return false;
        }
        if (caps.currentExtent.width != UINT32_MAX) {
            extent = caps.currentExtent;
        } else {
            extent.width = std::clamp(
                static_cast<uint32_t>(std::max(1, width)),
                caps.minImageExtent.width,
                caps.maxImageExtent.width);
            extent.height = std::clamp(
                static_cast<uint32_t>(std::max(1, height)),
                caps.minImageExtent.height,
                caps.maxImageExtent.height);
        }
        if (extent.width == 0 || extent.height == 0) {
            return true;
        }

        uint32_t imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
            imageCount = caps.maxImageCount;
        }

        uint32_t queueIndices[2] = {queueFamilies.graphics, queueFamilies.present};
        VkSwapchainCreateInfoKHR scInfo{};
        scInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        scInfo.surface = surface;
        scInfo.minImageCount = imageCount;
        scInfo.imageFormat = surfaceFormat.format;
        scInfo.imageColorSpace = surfaceFormat.colorSpace;
        scInfo.imageExtent = extent;
        scInfo.imageArrayLayers = 1;
        scInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (queueFamilies.graphics != queueFamilies.present) {
            scInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            scInfo.queueFamilyIndexCount = 2;
            scInfo.pQueueFamilyIndices = queueIndices;
        } else {
            scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }
        scInfo.preTransform = caps.currentTransform;
        scInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        scInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        scInfo.clipped = VK_TRUE;
        if (vkCreateSwapchainKHR(device, &scInfo, nullptr, &swapchain) != VK_SUCCESS) {
            return false;
        }

        uint32_t actualCount = 0;
        vkGetSwapchainImagesKHR(device, swapchain, &actualCount, nullptr);
        images.resize(actualCount);
        vkGetSwapchainImagesKHR(device, swapchain, &actualCount, images.data());

        imageViews.resize(actualCount, VK_NULL_HANDLE);
        framebuffers.resize(actualCount, VK_NULL_HANDLE);
        renderFinished.resize(actualCount, VK_NULL_HANDLE);

        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        for (uint32_t i = 0; i < actualCount; i++) {
            VkImageViewCreateInfo viewInfo{};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = images[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = surfaceFormat.format;
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.layerCount = 1;
            if (vkCreateImageView(device, &viewInfo, nullptr, &imageViews[i]) != VK_SUCCESS) {
                return false;
            }

            VkFramebufferCreateInfo fbInfo{};
            fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fbInfo.renderPass = renderPass;
            fbInfo.attachmentCount = 1;
            fbInfo.pAttachments = &imageViews[i];
            fbInfo.width = extent.width;
            fbInfo.height = extent.height;
            fbInfo.layers = 1;
            if (vkCreateFramebuffer(device, &fbInfo, nullptr, &framebuffers[i]) != VK_SUCCESS) {
                return false;
            }

            if (vkCreateSemaphore(device, &semInfo, nullptr, &renderFinished[i]) != VK_SUCCESS) {
                return false;
            }
        }
        return true;
    }

    void destroyAll() {
        if (device != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(device);
            destroySwapchainObjects();
            for (uint32_t i = 0; i < kFramesInFlight; i++) {
                if (imageAvailable[i] != VK_NULL_HANDLE) {
                    vkDestroySemaphore(device, imageAvailable[i], nullptr);
                    imageAvailable[i] = VK_NULL_HANDLE;
                }
                if (inFlight[i] != VK_NULL_HANDLE) {
                    vkDestroyFence(device, inFlight[i], nullptr);
                    inFlight[i] = VK_NULL_HANDLE;
                }
            }
            if (commandPool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(device, commandPool, nullptr);
                commandPool = VK_NULL_HANDLE;
            }
            if (renderPass != VK_NULL_HANDLE) {
                vkDestroyRenderPass(device, renderPass, nullptr);
                renderPass = VK_NULL_HANDLE;
            }
            vkDestroyDevice(device, nullptr);
            device = VK_NULL_HANDLE;
        }
        if (surface != VK_NULL_HANDLE && instance != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(instance, surface, nullptr);
            surface = VK_NULL_HANDLE;
        }
        if (instance != VK_NULL_HANDLE) {
            vkDestroyInstance(instance, nullptr);
            instance = VK_NULL_HANDLE;
        }
    }
};

#if defined(_WIN32)
int runWin32VulkanShop(bool smokeTest) {
    holo_shop::ShopState state;
    holo_shop::initCatalog(state);

    holo_shop::Win32WindowHost host;
    if (!holo_shop::createShopWin32Window(
            state,
            L"HoloEmberMarketVulkanWin",
            L"Ember Market - Vulkan",
            smokeTest,
            host)) {
        return 1;
    }

    VulkanSwapchainContext vk;
    const auto createSurf = [&](VkInstance inst, VkSurfaceKHR* outSurf) {
        VkWin32SurfaceCreateInfoKHR surfInfo{};
        surfInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        surfInfo.hwnd = host.hwnd;
        surfInfo.hinstance = GetModuleHandleW(nullptr);
        return vkCreateWin32SurfaceKHR(inst, &surfInfo, nullptr, outSurf);
    };
    if (!vk.initWithSurface(VK_KHR_WIN32_SURFACE_EXTENSION_NAME, createSurf, state.width, state.height)) {
        return smokeTest ? holo_shop::runHeadlessCoreShop() : 1;
    }

    holo::Context ui;
    holo_shop::configureShopContext(ui, state, host.hwnd, smokeTest, 9230);

    holo::VulkanBackendInfo backendInfo{};
    backendInfo.physicalDevice = vk.physicalDevice;
    backendInfo.device = vk.device;
    backendInfo.graphicsQueue = vk.graphicsQueue;
    backendInfo.queueFamilyIndex = vk.queueFamilies.graphics;
    backendInfo.renderPass = vk.renderPass;
    backendInfo.colorFormat = vk.surfaceFormat.format;
    backendInfo.framesInFlight = kFramesInFlight;

    auto backend = std::make_unique<holo::VulkanBackend>(ui, backendInfo);
    if (!backend->isValid()) {
        state.ui = nullptr;
        backend.reset();
        return 1;
    }

    int exitCode = 0;
    int frames = 0;
    int dirtyFrames = 2;
    int cachedW = static_cast<int>(vk.extent.width);
    int cachedH = static_cast<int>(vk.extent.height);
    uint32_t frameSlot = 0;
    bool swapchainDirty = false;
    auto prevTime = std::chrono::steady_clock::now();

    while (state.running) {
        bool hadEvents = false;
        if (!holo_shop::pumpWin32Messages(state, &hadEvents)) {
            break;
        }
        if (hadEvents) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (state.isMinimized) {
            holo_shop::waitForShopActivity(state);
            continue;
        }
        if (swapchainDirty || state.width != cachedW || state.height != cachedH ||
            vk.swapchain == VK_NULL_HANDLE) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (!smokeTest && dirtyFrames <= 0 && !ui.needsRedraw()) {
            if (holo_shop::waitForShopActivity(state)) {
                dirtyFrames = std::max(dirtyFrames, 2);
            }
            prevTime = std::chrono::steady_clock::now();
            continue;
        }
        if (swapchainDirty || state.width != cachedW || state.height != cachedH ||
            vk.swapchain == VK_NULL_HANDLE) {
            if (!vk.recreateSwapchain(state.width, state.height)) {
                exitCode = 1;
                break;
            }
            cachedW = state.width;
            cachedH = state.height;
            swapchainDirty = false;
            if (vk.swapchain == VK_NULL_HANDLE) {
                Sleep(10);
                continue;
            }
        }

        vkWaitForFences(vk.device, 1, &vk.inFlight[frameSlot], VK_TRUE, UINT64_MAX);
        uint32_t imageIndex = 0;
        const VkResult acq = vkAcquireNextImageKHR(
            vk.device,
            vk.swapchain,
            UINT64_MAX,
            vk.imageAvailable[frameSlot],
            VK_NULL_HANDLE,
            &imageIndex);
        if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
            swapchainDirty = true;
            continue;
        }
        if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
            exitCode = 1;
            break;
        }
        vkResetFences(vk.device, 1, &vk.inFlight[frameSlot]);

        const float dt = holo_shop::stepShopDeltaTime(smokeTest, frames, prevTime);
        holo_shop::buildShopUI(ui, state, dt);

        VkCommandBuffer cmd = vk.commandBuffers[frameSlot];
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);

        backend->prepareFrame(cmd);

        VkClearValue clearColor{};
        clearColor.color = {{0.035f, 0.035f, 0.047f, 1.0f}};
        VkRenderPassBeginInfo rpBegin{};
        rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpBegin.renderPass = vk.renderPass;
        rpBegin.framebuffer = vk.framebuffers[imageIndex];
        rpBegin.renderArea.extent = vk.extent;
        rpBegin.clearValueCount = 1;
        rpBegin.pClearValues = &clearColor;

        vkCmdBeginRenderPass(cmd, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);
        backend->render(cmd);
        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &vk.imageAvailable[frameSlot];
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &vk.renderFinished[imageIndex];
        if (vkQueueSubmit(vk.graphicsQueue, 1, &submit, vk.inFlight[frameSlot]) != VK_SUCCESS) {
            exitCode = 1;
            break;
        }

        VkPresentInfoKHR present{};
        present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &vk.renderFinished[imageIndex];
        present.swapchainCount = 1;
        present.pSwapchains = &vk.swapchain;
        present.pImageIndices = &imageIndex;
        const VkResult pres = vkQueuePresentKHR(vk.presentQueue, &present);
        if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR || acq == VK_SUBOPTIMAL_KHR) {
            swapchainDirty = true;
        } else if (pres != VK_SUCCESS) {
            exitCode = 1;
            break;
        }

        frameSlot = (frameSlot + 1) % kFramesInFlight;
        frames += 1;
        if (dirtyFrames > 0) {
            dirtyFrames -= 1;
        }
        if (ui.needsRedraw()) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (smokeTest && frames >= 2) {
            break;
        }
    }

    vkDeviceWaitIdle(vk.device);
    state.ui = nullptr;
    backend.reset();
    return exitCode;
}
#endif

#if defined(__linux__)
template <typename HostType, typename CreateSurfaceFn, typename WireCallbacksFn>
int runLinuxVulkanShopWithHost(
    HostType& host,
    holo_shop::ShopState& state,
    bool smokeTest,
    const char* surfaceExt,
    CreateSurfaceFn&& createSurfaceFn,
    WireCallbacksFn&& wireCallbacksFn) {
    VulkanSwapchainContext vk;
    if (!vk.initWithSurface(surfaceExt, createSurfaceFn, state.width, state.height)) {
        return smokeTest ? holo_shop::runHeadlessCoreShop() : 1;
    }

    holo::Context ui;
    holo_shop::configureLinuxShopContext(ui, state, nullptr, smokeTest, 9230);
    if (!smokeTest) {
        wireCallbacksFn(ui);
    }

    holo::VulkanBackendInfo backendInfo{};
    backendInfo.physicalDevice = vk.physicalDevice;
    backendInfo.device = vk.device;
    backendInfo.graphicsQueue = vk.graphicsQueue;
    backendInfo.queueFamilyIndex = vk.queueFamilies.graphics;
    backendInfo.renderPass = vk.renderPass;
    backendInfo.colorFormat = vk.surfaceFormat.format;
    backendInfo.framesInFlight = kFramesInFlight;

    auto backend = std::make_unique<holo::VulkanBackend>(ui, backendInfo);
    if (!backend->isValid()) {
        state.ui = nullptr;
        backend.reset();
        return 1;
    }

    int exitCode = 0;
    int frames = 0;
    int dirtyFrames = 2;
    int cachedW = static_cast<int>(vk.extent.width);
    int cachedH = static_cast<int>(vk.extent.height);
    uint32_t frameSlot = 0;
    bool swapchainDirty = false;
    auto prevTime = std::chrono::steady_clock::now();

    while (state.running) {
        bool hadEvents = false;
        if (!host.pumpEvents(state, hadEvents)) {
            break;
        }
        if (hadEvents) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (state.isMinimized) {
            host.waitForActivity(state);
            continue;
        }
        if (swapchainDirty || state.width != cachedW || state.height != cachedH ||
            vk.swapchain == VK_NULL_HANDLE) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (!smokeTest && dirtyFrames <= 0 && !ui.needsRedraw()) {
            if (host.waitForActivity(state)) {
                dirtyFrames = std::max(dirtyFrames, 2);
            }
            prevTime = std::chrono::steady_clock::now();
            continue;
        }
        if (swapchainDirty || state.width != cachedW || state.height != cachedH ||
            vk.swapchain == VK_NULL_HANDLE) {
            if (!vk.recreateSwapchain(state.width, state.height)) {
                exitCode = 1;
                break;
            }
            cachedW = state.width;
            cachedH = state.height;
            swapchainDirty = false;
            if (vk.swapchain == VK_NULL_HANDLE) {
                host.waitForActivity(state);
                continue;
            }
        }

        vkWaitForFences(vk.device, 1, &vk.inFlight[frameSlot], VK_TRUE, UINT64_MAX);
        uint32_t imageIndex = 0;
        const VkResult acq = vkAcquireNextImageKHR(
            vk.device,
            vk.swapchain,
            UINT64_MAX,
            vk.imageAvailable[frameSlot],
            VK_NULL_HANDLE,
            &imageIndex);
        if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
            swapchainDirty = true;
            continue;
        }
        if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
            exitCode = 1;
            break;
        }
        vkResetFences(vk.device, 1, &vk.inFlight[frameSlot]);

        const float dt = holo_shop::stepLinuxDeltaTime(smokeTest, frames, prevTime);
        holo_shop::buildShopUI(ui, state, dt);

        VkCommandBuffer cmd = vk.commandBuffers[frameSlot];
        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);

        backend->prepareFrame(cmd);

        VkClearValue clearColor{};
        clearColor.color = {{0.035f, 0.035f, 0.047f, 1.0f}};
        VkRenderPassBeginInfo rpBegin{};
        rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpBegin.renderPass = vk.renderPass;
        rpBegin.framebuffer = vk.framebuffers[imageIndex];
        rpBegin.renderArea.extent = vk.extent;
        rpBegin.clearValueCount = 1;
        rpBegin.pClearValues = &clearColor;

        vkCmdBeginRenderPass(cmd, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);
        backend->render(cmd);
        vkCmdEndRenderPass(cmd);
        vkEndCommandBuffer(cmd);

        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &vk.imageAvailable[frameSlot];
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &vk.renderFinished[imageIndex];
        if (vkQueueSubmit(vk.graphicsQueue, 1, &submit, vk.inFlight[frameSlot]) != VK_SUCCESS) {
            exitCode = 1;
            break;
        }

        VkPresentInfoKHR present{};
        present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &vk.renderFinished[imageIndex];
        present.swapchainCount = 1;
        present.pSwapchains = &vk.swapchain;
        present.pImageIndices = &imageIndex;
        const VkResult pres = vkQueuePresentKHR(vk.presentQueue, &present);
        if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR || acq == VK_SUBOPTIMAL_KHR) {
            swapchainDirty = true;
        } else if (pres != VK_SUCCESS) {
            exitCode = 1;
            break;
        }

        frameSlot = (frameSlot + 1) % kFramesInFlight;
        frames += 1;
        if (dirtyFrames > 0) {
            dirtyFrames -= 1;
        }
        if (ui.needsRedraw()) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (smokeTest && frames >= 2) {
            break;
        }
    }

    vkDeviceWaitIdle(vk.device);
    state.ui = nullptr;
    backend.reset();
    return exitCode;
}

int runLinuxVulkanShop(bool smokeTest) {
    holo_shop::ShopState state;
    holo_shop::initCatalog(state);

#if defined(HOLO_HAS_WAYLAND)
    {
        holo_shop::WaylandWindowHost wlHost;
        if (wlHost.create(state, "Ember Market - Vulkan (Wayland)")) {
            auto createSurf = [&](VkInstance inst, VkSurfaceKHR* outSurf) {
                VkWaylandSurfaceCreateInfoKHR surfInfo{};
                surfInfo.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
                surfInfo.display = wlHost.display;
                surfInfo.surface = wlHost.surface;
                return vkCreateWaylandSurfaceKHR(inst, &surfInfo, nullptr, outSurf);
            };
            auto wireCb = [&](holo::Context& ui) {
                wlHost.wireWindowCallbacks(ui, state);
            };
            return runLinuxVulkanShopWithHost(
                wlHost,
                state,
                smokeTest,
                VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME,
                createSurf,
                wireCb);
        }
    }
#endif

    holo_shop::X11WindowHost x11Host;
    if (x11Host.create(state, "Ember Market - Vulkan (X11)", smokeTest)) {
        auto createSurf = [&](VkInstance inst, VkSurfaceKHR* outSurf) {
            VkXlibSurfaceCreateInfoKHR surfInfo{};
            surfInfo.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
            surfInfo.dpy = x11Host.display;
            surfInfo.window = x11Host.window;
            return vkCreateXlibSurfaceKHR(inst, &surfInfo, nullptr, outSurf);
        };
        auto wireCb = [&](holo::Context& ui) {
            x11Host.wireWindowCallbacks(ui, state);
        };
        return runLinuxVulkanShopWithHost(
            x11Host,
            state,
            smokeTest,
            VK_KHR_XLIB_SURFACE_EXTENSION_NAME,
            createSurf,
            wireCb);
    }

    return smokeTest ? holo_shop::runHeadlessCoreShop() : 1;
}
#endif
}
#endif

int main(int argc, char** argv) {
    const bool smokeTest = holo_shop::hasSmokeTestFlag(argc, argv);
#if defined(_WIN32) && defined(HOLO_HAS_VULKAN)
    return runWin32VulkanShop(smokeTest);
#elif defined(__linux__) && defined(HOLO_HAS_VULKAN)
    return runLinuxVulkanShop(smokeTest);
#else
    (void)smokeTest;
    return holo_shop::runHeadlessCoreShop();
#endif
}
