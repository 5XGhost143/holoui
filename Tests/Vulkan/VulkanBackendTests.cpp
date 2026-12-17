#include "Core/Holo.h"
#include "TestRegistry.h"

#if defined(HOLO_HAS_VULKAN)

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {
uint32_t findVkMemType(
    VkPhysicalDevice phys,
    uint32_t typeBits,
    VkMemoryPropertyFlags required) {
    VkPhysicalDeviceMemoryProperties props{};
    vkGetPhysicalDeviceMemoryProperties(phys, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; i++) {
        if ((typeBits & (1u << i)) != 0u &&
            (props.memoryTypes[i].propertyFlags & required) == required) {
            return i;
        }
    }
    return UINT32_MAX;
}

class HeadlessVulkanContext {
public:
    HeadlessVulkanContext(int width, int height)
        : _width(width), _height(height) {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "HoloUITests";
        appInfo.apiVersion = VK_API_VERSION_1_1;

        VkInstanceCreateInfo instInfo{};
        instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        instInfo.pApplicationInfo = &appInfo;
        if (vkCreateInstance(&instInfo, nullptr, &_instance) != VK_SUCCESS) {
            return;
        }

        uint32_t gpuCount = 0;
        vkEnumeratePhysicalDevices(_instance, &gpuCount, nullptr);
        if (gpuCount == 0) {
            return;
        }
        std::vector<VkPhysicalDevice> gpus(gpuCount);
        vkEnumeratePhysicalDevices(_instance, &gpuCount, gpus.data());
        _physicalDevice = gpus[0];

        uint32_t qCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(_physicalDevice, &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> qProps(qCount);
        vkGetPhysicalDeviceQueueFamilyProperties(_physicalDevice, &qCount, qProps.data());

        bool foundGraphics = false;
        for (uint32_t i = 0; i < qCount; i++) {
            if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u) {
                _queueFamily = i;
                foundGraphics = true;
                break;
            }
        }
        if (!foundGraphics) {
            return;
        }

        const float priority = 1.0f;
        VkDeviceQueueCreateInfo qCreate{};
        qCreate.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qCreate.queueFamilyIndex = _queueFamily;
        qCreate.queueCount = 1;
        qCreate.pQueuePriorities = &priority;

        VkDeviceCreateInfo devCreate{};
        devCreate.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        devCreate.queueCreateInfoCount = 1;
        devCreate.pQueueCreateInfos = &qCreate;
        if (vkCreateDevice(_physicalDevice, &devCreate, nullptr, &_device) != VK_SUCCESS) {
            return;
        }
        vkGetDeviceQueue(_device, _queueFamily, 0, &_queue);

        VkAttachmentDescription att{};
        att.format = VK_FORMAT_R8G8B8A8_UNORM;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &att;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;
        if (vkCreateRenderPass(_device, &rpInfo, nullptr, &_renderPass) != VK_SUCCESS) {
            return;
        }

        VkImageCreateInfo imgInfo{};
        imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imgInfo.imageType = VK_IMAGE_TYPE_2D;
        imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        imgInfo.extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
        imgInfo.mipLevels = 1;
        imgInfo.arrayLayers = 1;
        imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imgInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        if (vkCreateImage(_device, &imgInfo, nullptr, &_targetImage) != VK_SUCCESS) {
            return;
        }

        VkMemoryRequirements imgReq{};
        vkGetImageMemoryRequirements(_device, _targetImage, &imgReq);
        VkMemoryAllocateInfo imgAlloc{};
        imgAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        imgAlloc.allocationSize = imgReq.size;
        imgAlloc.memoryTypeIndex = findVkMemType(
            _physicalDevice,
            imgReq.memoryTypeBits,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(_device, &imgAlloc, nullptr, &_targetMemory) != VK_SUCCESS) {
            return;
        }
        vkBindImageMemory(_device, _targetImage, _targetMemory, 0);

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = _targetImage;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(_device, &viewInfo, nullptr, &_targetView) != VK_SUCCESS) {
            return;
        }

        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = _renderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &_targetView;
        fbInfo.width = static_cast<uint32_t>(width);
        fbInfo.height = static_cast<uint32_t>(height);
        fbInfo.layers = 1;
        if (vkCreateFramebuffer(_device, &fbInfo, nullptr, &_framebuffer) != VK_SUCCESS) {
            return;
        }

        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = static_cast<VkDeviceSize>(width * height * 4);
        bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (vkCreateBuffer(_device, &bufInfo, nullptr, &_readbackBuffer) != VK_SUCCESS) {
            return;
        }

        VkMemoryRequirements bufReq{};
        vkGetBufferMemoryRequirements(_device, _readbackBuffer, &bufReq);
        VkMemoryAllocateInfo bufAlloc{};
        bufAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        bufAlloc.allocationSize = bufReq.size;
        bufAlloc.memoryTypeIndex = findVkMemType(
            _physicalDevice,
            bufReq.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (vkAllocateMemory(_device, &bufAlloc, nullptr, &_readbackMemory) != VK_SUCCESS) {
            return;
        }
        vkBindBufferMemory(_device, _readbackBuffer, _readbackMemory, 0);

        VkCommandPoolCreateInfo cpInfo{};
        cpInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cpInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpInfo.queueFamilyIndex = _queueFamily;
        if (vkCreateCommandPool(_device, &cpInfo, nullptr, &_cmdPool) != VK_SUCCESS) {
            return;
        }

        VkCommandBufferAllocateInfo cbAlloc{};
        cbAlloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cbAlloc.commandPool = _cmdPool;
        cbAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbAlloc.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(_device, &cbAlloc, &_cmd) != VK_SUCCESS) {
            return;
        }

        _ready = true;
    }

    ~HeadlessVulkanContext() {
        if (_device != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(_device);
            if (_cmdPool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(_device, _cmdPool, nullptr);
            }
            if (_readbackBuffer != VK_NULL_HANDLE) {
                vkDestroyBuffer(_device, _readbackBuffer, nullptr);
            }
            if (_readbackMemory != VK_NULL_HANDLE) {
                vkFreeMemory(_device, _readbackMemory, nullptr);
            }
            if (_framebuffer != VK_NULL_HANDLE) {
                vkDestroyFramebuffer(_device, _framebuffer, nullptr);
            }
            if (_targetView != VK_NULL_HANDLE) {
                vkDestroyImageView(_device, _targetView, nullptr);
            }
            if (_targetImage != VK_NULL_HANDLE) {
                vkDestroyImage(_device, _targetImage, nullptr);
            }
            if (_targetMemory != VK_NULL_HANDLE) {
                vkFreeMemory(_device, _targetMemory, nullptr);
            }
            if (_renderPass != VK_NULL_HANDLE) {
                vkDestroyRenderPass(_device, _renderPass, nullptr);
            }
            vkDestroyDevice(_device, nullptr);
        }
        if (_instance != VK_NULL_HANDLE) {
            vkDestroyInstance(_instance, nullptr);
        }
    }

    bool isAvailable() const {
        return _ready;
    }

    VkPhysicalDevice physicalDevice() const {
        return _physicalDevice;
    }

    VkDevice device() const {
        return _device;
    }

    VkQueue queue() const {
        return _queue;
    }

    uint32_t queueFamily() const {
        return _queueFamily;
    }

    VkRenderPass renderPass() const {
        return _renderPass;
    }

    std::vector<uint8_t> executeAndReadback(holo::VulkanBackend& backend) {
        vkResetCommandBuffer(_cmd, 0);
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(_cmd, &beginInfo);

        backend.prepareFrame(_cmd);

        VkClearValue clearColor{};
        clearColor.color = {{0.0f, 0.0f, 0.0f, 1.0f}};
        VkRenderPassBeginInfo rpBegin{};
        rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpBegin.renderPass = _renderPass;
        rpBegin.framebuffer = _framebuffer;
        rpBegin.renderArea.extent = {
            static_cast<uint32_t>(_width),
            static_cast<uint32_t>(_height)
        };
        rpBegin.clearValueCount = 1;
        rpBegin.pClearValues = &clearColor;

        vkCmdBeginRenderPass(_cmd, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);
        backend.render(_cmd);
        vkCmdEndRenderPass(_cmd);

        VkImageMemoryBarrier readbackBarrier{};
        readbackBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        readbackBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        readbackBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        readbackBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        readbackBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        readbackBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        readbackBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        readbackBarrier.image = _targetImage;
        readbackBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        readbackBarrier.subresourceRange.levelCount = 1;
        readbackBarrier.subresourceRange.layerCount = 1;
        vkCmdPipelineBarrier(
            _cmd,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            0,
            0,
            nullptr,
            0,
            nullptr,
            1,
            &readbackBarrier);

        VkBufferImageCopy copyRegion{};
        copyRegion.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copyRegion.imageSubresource.layerCount = 1;
        copyRegion.imageExtent = {
            static_cast<uint32_t>(_width),
            static_cast<uint32_t>(_height),
            1
        };
        vkCmdCopyImageToBuffer(
            _cmd,
            _targetImage,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            _readbackBuffer,
            1,
            &copyRegion);

        vkEndCommandBuffer(_cmd);

        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &_cmd;
        vkQueueSubmit(_queue, 1, &submit, VK_NULL_HANDLE);
        vkQueueWaitIdle(_queue);

        std::vector<uint8_t> pixels(static_cast<size_t>(_width * _height * 4));
        void* mapped = nullptr;
        vkMapMemory(_device, _readbackMemory, 0, pixels.size(), 0, &mapped);
        std::memcpy(pixels.data(), mapped, pixels.size());
        vkUnmapMemory(_device, _readbackMemory);
        return pixels;
    }

    std::array<uint8_t, 4> pixelAt(const std::vector<uint8_t>& buf, int x, int y) const {
        const size_t idx = static_cast<size_t>((y * _width + x) * 4);
        return {buf[idx + 0], buf[idx + 1], buf[idx + 2], buf[idx + 3]};
    }

private:
    int _width = 0;
    int _height = 0;
    VkInstance _instance = VK_NULL_HANDLE;
    VkPhysicalDevice _physicalDevice = VK_NULL_HANDLE;
    VkDevice _device = VK_NULL_HANDLE;
    VkQueue _queue = VK_NULL_HANDLE;
    uint32_t _queueFamily = 0;
    VkRenderPass _renderPass = VK_NULL_HANDLE;
    VkImage _targetImage = VK_NULL_HANDLE;
    VkDeviceMemory _targetMemory = VK_NULL_HANDLE;
    VkImageView _targetView = VK_NULL_HANDLE;
    VkFramebuffer _framebuffer = VK_NULL_HANDLE;
    VkBuffer _readbackBuffer = VK_NULL_HANDLE;
    VkDeviceMemory _readbackMemory = VK_NULL_HANDLE;
    VkCommandPool _cmdPool = VK_NULL_HANDLE;
    VkCommandBuffer _cmd = VK_NULL_HANDLE;
    bool _ready = false;
};
}

HOLO_TEST(VulkanRender_WhenRoundedGradientTextAndOpacityGroupDrawn_MatchesExpectedPixels) {
    constexpr int kWidth = 200;
    constexpr int kHeight = 160;
    HeadlessVulkanContext vk(kWidth, kHeight);
    if (!vk.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::VulkanBackend backend(
        ui,
        vk.physicalDevice(),
        vk.device(),
        vk.queue(),
        vk.queueFamily(),
        vk.renderPass());
    HOLO_EXPECT(backend.isValid());

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(20)
            .top(20)
            .width(100)
            .height(100)
            .radius(24)
            .border(6, holo::rgb(0, 255, 0))
            .background(holo::linearGradient(90.0f, holo::rgb(255, 0, 0), holo::rgb(0, 0, 255))));
    holo::end();

    holo::text(
        "VK",
        holo::style()
            .position(holo::Absolute)
            .left(134)
            .top(24)
            .fontSize(26)
            .fontWeight(700)
            .color(holo::rgb(255, 220, 40)));

    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(130)
            .top(80)
            .width(60)
            .height(60)
            .opacity(0.5f));
    holo::box(
        holo::style().position(holo::Absolute).left(0).top(0).width(40).height(40).background("#ffffff"));
    holo::end();
    holo::box(
        holo::style().position(holo::Absolute).left(15).top(15).width(40).height(40).background("#ffffff"));
    holo::end();
    holo::end();

    ui.endFrame();

    const std::vector<uint8_t> pixels = vk.executeAndReadback(backend);

    const auto corner = vk.pixelAt(pixels, 22, 22);
    HOLO_EXPECT(corner[0] == 0 && corner[1] == 0 && corner[2] == 0);

    const auto borderTop = vk.pixelAt(pixels, 70, 23);
    HOLO_EXPECT(borderTop[1] >= 245 && borderTop[0] <= 10 && borderTop[2] <= 10);

    const auto gradLeft = vk.pixelAt(pixels, 34, 70);
    const auto gradRight = vk.pixelAt(pixels, 106, 70);
    HOLO_EXPECT(gradLeft[0] > gradLeft[2] + 100);
    HOLO_EXPECT(gradRight[2] > gradRight[0] + 100);

    int textPixels = 0;
    for (int y = 24; y < 62; y++) {
        for (int x = 134; x < 195; x++) {
            const auto px = vk.pixelAt(pixels, x, y);
            if (px[0] > 120 && px[1] > 90) {
                textPixels += 1;
            }
        }
    }
    HOLO_EXPECT(textPixels > 15);

    const auto groupOverlap = vk.pixelAt(pixels, 155, 105);
    HOLO_EXPECT(groupOverlap[0] >= 120 && groupOverlap[0] <= 136);
}

HOLO_TEST(VulkanRender_WhenMultipleBackdropBlursAndNestedOpacityLayersDrawn_IsolatesBlursAndCompositesNested) {
    constexpr int kWidth = 200;
    constexpr int kHeight = 120;
    HeadlessVulkanContext vk(kWidth, kHeight);
    if (!vk.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::VulkanBackend backend(
        ui,
        vk.physicalDevice(),
        vk.device(),
        vk.queue(),
        vk.queueFamily(),
        vk.renderPass());
    HOLO_EXPECT(backend.isValid());

    std::vector<uint8_t> backdropPixels(static_cast<size_t>(kWidth * kHeight * 4), 0u);
    for (int y = 0; y < kHeight; y++) {
        for (int x = 0; x < kWidth; x++) {
            const size_t idx = static_cast<size_t>((y * kWidth + x) * 4);
            if (x < 40) {
                backdropPixels[idx + 0] = 255u;
            } else if (x >= 100 && x < 140) {
                backdropPixels[idx + 1] = 255u;
            } else if (x >= 140) {
                backdropPixels[idx + 2] = 255u;
            }
            backdropPixels[idx + 3] = 255u;
        }
    }
    const holo::TextureId backdropTex = backend.createTextureRgba8(kWidth, kHeight, backdropPixels.data());
    HOLO_EXPECT(backdropTex != holo::kNoTexture);
    backend.setBackdropTexture(backdropTex);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);

    holo::box(
        holo::style().position(holo::Absolute).left(10).top(10).width(60).height(40).backdropBlur(10.0f));
    holo::end();

    holo::box(
        holo::style().position(holo::Absolute).left(110).top(10).width(60).height(40).backdropBlur(10.0f));
    holo::end();

    holo::box(
        holo::style().position(holo::Absolute).left(20).top(70).width(120).height(40).opacity(0.5f));
    holo::box(
        holo::style().position(holo::Absolute).left(0).top(0).width(50).height(40).background("#ffffff"));
    holo::end();
    holo::box(
        holo::style().position(holo::Absolute).left(60).top(0).width(50).height(40).opacity(0.5f));
    holo::box(
        holo::style().position(holo::Absolute).left(0).top(0).width(50).height(40).background("#ffffff"));
    holo::end();
    holo::end();
    holo::end();

    ui.endFrame();

    const std::vector<uint8_t> pixels = vk.executeAndReadback(backend);

    const auto firstBlurSeam = vk.pixelAt(pixels, 38, 30);
    const auto secondBlurSeam = vk.pixelAt(pixels, 138, 30);
    HOLO_EXPECT(firstBlurSeam[0] > 60 && firstBlurSeam[1] <= 10 && firstBlurSeam[2] <= 10);
    HOLO_EXPECT(secondBlurSeam[1] > 40 && secondBlurSeam[2] > 40 && secondBlurSeam[0] <= 10);

    const auto outerLayerPx = vk.pixelAt(pixels, 35, 90);
    const auto nestedLayerPx = vk.pixelAt(pixels, 95, 90);
    HOLO_EXPECT(outerLayerPx[0] >= 118 && outerLayerPx[0] <= 138);
    HOLO_EXPECT(nestedLayerPx[0] >= 54 && nestedLayerPx[0] <= 74);

    backend.destroyTexture(backdropTex);
}

HOLO_TEST(VulkanBackend_BlockAllocatorAndDynamicRenderingConfig_BehavesPredictably) {
    constexpr int kWidth = 64;
    constexpr int kHeight = 64;
    HeadlessVulkanContext vk(kWidth, kHeight);
    if (!vk.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::VulkanBackend backend(
        ui,
        vk.physicalDevice(),
        vk.device(),
        vk.queue(),
        vk.queueFamily(),
        vk.renderPass());
    HOLO_EXPECT(backend.isValid());

    std::vector<uint8_t> bluePx(8u * 8u * 4u, 0u);
    for (size_t i = 0; i < bluePx.size(); i += 4) {
        bluePx[i + 2] = 245u;
        bluePx[i + 3] = 255u;
    }
    const holo::TextureId t1 = backend.createTextureRgba8(8, 8, bluePx.data());
    const holo::TextureId t2 = backend.createTextureRgba8(8, 8, bluePx.data());
    HOLO_EXPECT(t1 != holo::kNoTexture && t2 != holo::kNoTexture);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    holo::image(
        t1,
        holo::Vec2(24.0f, 24.0f),
        holo::style().position(holo::Absolute).left(8.0f).top(8.0f));
    ui.endFrame();

    const std::vector<uint8_t> pixels = vk.executeAndReadback(backend);
    const auto centerPx = vk.pixelAt(pixels, 18, 18);
    HOLO_EXPECT(centerPx[0] <= 5 && centerPx[1] <= 5 && centerPx[2] >= 230);
    HOLO_EXPECT(backend.allocatedMemoryBlockCount() <= 4u);

    backend.destroyTexture(t1);
    backend.destroyTexture(t2);

    holo::VulkanBackendInfo badDynInfo;
    badDynInfo.physicalDevice = vk.physicalDevice();
    badDynInfo.device = vk.device();
    badDynInfo.useDynamicRendering = true;
    badDynInfo.colorFormat = VK_FORMAT_UNDEFINED;
    holo::VulkanBackend invalidDynBackend(ui, badDynInfo);
    HOLO_EXPECT(!invalidDynBackend.isValid());

    holo::VulkanBackendInfo goodDynInfo;
    goodDynInfo.physicalDevice = vk.physicalDevice();
    goodDynInfo.device = vk.device();
    goodDynInfo.useDynamicRendering = true;
    goodDynInfo.colorFormat = VK_FORMAT_B8G8R8A8_UNORM;
    holo::VulkanBackend dynamicBackend(ui, goodDynInfo);
    HOLO_EXPECT(dynamicBackend.isValid());
}

#endif
