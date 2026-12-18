#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"
#include "Rendering/RenderPlanner.h"
#include "Vulkan/VulkanBlockAllocator.h"

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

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
    void renderPlan(VkCommandBuffer commandBuffer, const RenderPlan& plan);

    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(VkImageView imageView, VkSampler sampler = VK_NULL_HANDLE);
    void destroyTexture(TextureId textureId);

    size_t allocatedMemoryBlockCount() const;

private:
    struct BufferResource {
        VkBuffer buffer = VK_NULL_HANDLE;
        VulkanMemoryAllocation allocation;
        VkDeviceSize capacity = 0;
    };

    struct TextureResource {
        VkImage image = VK_NULL_HANDLE;
        VulkanMemoryAllocation allocation;
        VkImageView view = VK_NULL_HANDLE;
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
        int width = 0;
        int height = 0;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
        bool ownsImage = true;
    };

    struct OffscreenTarget {
        TextureResource color;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
    };

    struct PendingTextureUpload {
        TextureId textureId = kNoTexture;
        BufferResource staging;
    };

    bool initializeResources();
    void releaseResources();
    void flushRetiredSlot(size_t slot);
    void recordMainSteps(
        VkCommandBuffer commandBuffer,
        const RenderPlan& plan,
        const Vec2& viewport,
        bool usePreparedBuffers);

    bool ensureBufferCapacity(
        BufferResource& resource,
        VkDeviceSize requiredBytes,
        VkBufferUsageFlags usage,
        bool deferDestroy = true);
    void destroyBuffer(BufferResource& resource);
    void retireBuffer(BufferResource& resource);

    bool createOwnedTexture(
        TextureResource& outTex,
        int width,
        int height,
        VkFormat format,
        VkImageUsageFlags extraUsage,
        bool deferDestroy = true);
    void destroyTextureResource(TextureResource& tex);
    void retireTextureResource(TextureResource& tex);
    VkDescriptorSet allocateTextureDescriptor(VkImageView view, VkSampler sampler);

    bool uploadTexturePixels(
        VkCommandBuffer cmd,
        TextureResource& target,
        int width,
        int height,
        VkFormat format,
        const uint8_t* pixels,
        BufferResource& staging,
        bool deferDestroy = true);
    void flushPendingUploads(VkCommandBuffer cmd);
    bool executeImmediateCommands(void (*recordFn)(VkCommandBuffer, void*), void* userData);

    void syncFontAtlas(VkCommandBuffer cmd, BufferResource& staging);
    bool ensureOffscreenTargets();
    bool ensureOffscreenTarget(OffscreenTarget& target, int width, int height);
    void destroyOffscreenTarget(OffscreenTarget& target);
    void retireOffscreenTarget(OffscreenTarget& target);

    void recordOffscreenSteps(VkCommandBuffer cmd);

    Context& _context;
    VulkanBackendInfo _info;
    VulkanBlockAllocator _allocator;

    VkDescriptorPool _descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSetLayout _textureSetLayout = VK_NULL_HANDLE;
    VkSampler _linearSampler = VK_NULL_HANDLE;
    VkPipelineLayout _uiPipelineLayout = VK_NULL_HANDLE;
    VkPipeline _uiPipeline = VK_NULL_HANDLE;

    VkRenderPass _offscreenRenderPass = VK_NULL_HANDLE;
    VkRenderPass _offscreenLoadRenderPass = VK_NULL_HANDLE;
    VkPipeline _offscreenUiPipeline = VK_NULL_HANDLE;
    VkPipelineLayout _effectPipelineLayout = VK_NULL_HANDLE;
    VkPipeline _effectBlurPipeline = VK_NULL_HANDLE;
    VkPipeline _effectCompositeMainPipeline = VK_NULL_HANDLE;
    VkPipeline _effectBlendMainPipeline = VK_NULL_HANDLE;
    VkPipeline _effectCompositeOffscreenPipeline = VK_NULL_HANDLE;

    VkCommandPool _internalCmdPool = VK_NULL_HANDLE;

    std::vector<BufferResource> _vertexBuffers;
    std::vector<BufferResource> _indexBuffers;
    std::vector<BufferResource> _planVertexBuffers;
    std::vector<BufferResource> _planIndexBuffers;
    std::vector<uint64_t> _vertexBufferHashes;
    std::vector<BufferResource> _effectQuadBuffers;
    std::vector<BufferResource> _stagingBuffers;
    std::vector<std::vector<BufferResource>> _retiredBuffers;
    std::vector<std::vector<TextureResource>> _retiredTextures;
    std::vector<std::vector<VkFramebuffer>> _retiredFramebuffers;
    BufferResource _whiteStagingBuffer{};
    size_t _frameSlot = 0;

    TextureResource _whiteTexture;
    TextureResource _fontAtlasTexture;
    uint64_t _uploadedAtlasRevision = 0;

    TextureId _nextTextureId = 100;
    std::unordered_map<TextureId, TextureResource> _userTextures;
    std::vector<PendingTextureUpload> _pendingUploads;
    TextureId _backdropTextureId = kNoTexture;

    std::vector<OffscreenTarget> _offscreenTargets;
    RenderPlan _renderPlan;
    uint64_t _preparedFrameIndex = 0;

    bool _isInitialized = false;
};
}
