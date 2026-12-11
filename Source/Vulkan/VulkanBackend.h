#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"

#include <vulkan/vulkan.h>

#include <array>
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

private:
    static constexpr size_t kFramesInFlight = 3;
    static constexpr size_t kInvalidSlot = static_cast<size_t>(-1);

    struct BufferResource {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
        VkDeviceSize capacity = 0;
    };

    struct TextureResource {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
        int width = 0;
        int height = 0;
        bool ownsImage = true;
    };

    struct OffscreenTarget {
        TextureResource color;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
    };

    struct PreparedPopLayer {
        VkDescriptorSet descriptor = VK_NULL_HANDLE;
        LayerEffectParams params;
    };

    bool initializeResources();
    void releaseResources();
    void flushRetiredSlot(size_t slot);

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;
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
        const uint8_t* pixels,
        BufferResource& staging,
        bool deferDestroy = true);
    bool executeImmediateCommands(void (*recordFn)(VkCommandBuffer, void*), void* userData);

    void syncFontAtlas(VkCommandBuffer cmd, BufferResource& staging);
    bool ensureOffscreenTarget(OffscreenTarget& target, int width, int height);
    void destroyOffscreenTarget(OffscreenTarget& target);
    void retireOffscreenTarget(OffscreenTarget& target);
    size_t acquireLayerTarget(int width, int height);
    OffscreenTarget* acquireBlurOutputTarget(int width, int height);

    void recordOffscreenPasses(VkCommandBuffer cmd);
    VkDescriptorSet recordTwoPassBlur(
        VkCommandBuffer cmd,
        VkDescriptorSet sourceDesc,
        const Rect& region,
        float blurRadius,
        int viewportWidth,
        int viewportHeight,
        BufferResource& quadVerts,
        VkDeviceSize& ioQuadByteOffset);
    void recordDrawBatch(
        VkCommandBuffer cmd,
        const DrawCommand& command,
        int viewportWidth,
        int viewportHeight,
        VkBuffer vertexBuffer,
        VkBuffer indexBuffer);

    Context& _context;
    VulkanBackendInfo _info;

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
    VkPipeline _effectCompositeOffscreenPipeline = VK_NULL_HANDLE;

    VkCommandPool _internalCmdPool = VK_NULL_HANDLE;

    std::array<BufferResource, kFramesInFlight> _vertexBuffers{};
    std::array<BufferResource, kFramesInFlight> _indexBuffers{};
    std::array<BufferResource, kFramesInFlight> _effectQuadBuffers{};
    std::array<BufferResource, kFramesInFlight> _stagingBuffers{};
    std::array<std::vector<BufferResource>, kFramesInFlight> _retiredBuffers{};
    std::array<std::vector<TextureResource>, kFramesInFlight> _retiredTextures{};
    std::array<std::vector<VkFramebuffer>, kFramesInFlight> _retiredFramebuffers{};
    BufferResource _whiteStagingBuffer{};
    size_t _frameSlot = 0;

    TextureResource _whiteTexture;
    TextureResource _fontAtlasTexture;
    uint64_t _uploadedAtlasRevision = 0;

    TextureId _nextTextureId = 100;
    std::unordered_map<TextureId, TextureResource> _userTextures;
    TextureId _backdropTextureId = kNoTexture;

    OffscreenTarget _blurPing;
    std::vector<OffscreenTarget> _blurOutputs;
    size_t _blurOutputCursor = 0;
    std::vector<OffscreenTarget> _layerPool;
    std::vector<bool> _layerInUse;
    std::vector<PreparedPopLayer> _preparedPopLayers;
    std::vector<VkDescriptorSet> _preparedBackdropDescriptors;
    uint64_t _preparedFrameIndex = 0;

    bool _isInitialized = false;
};
}
