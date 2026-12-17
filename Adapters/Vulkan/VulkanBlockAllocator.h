#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace holo {
struct VulkanMemoryAllocation {
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
    uint32_t blockIndex = UINT32_MAX;
};

class VulkanBlockAllocator {
public:
    VulkanBlockAllocator() = default;
    ~VulkanBlockAllocator();

    VulkanBlockAllocator(const VulkanBlockAllocator&) = delete;
    VulkanBlockAllocator& operator=(const VulkanBlockAllocator&) = delete;

    void initialize(VkPhysicalDevice physicalDevice, VkDevice device);
    void destroyAll();

    bool allocate(
        const VkMemoryRequirements& requirements,
        VkMemoryPropertyFlags properties,
        bool mapMemory,
        VulkanMemoryAllocation& outAllocation);
    void free(VulkanMemoryAllocation& allocation);

    size_t blockCount() const;
    size_t activeAllocationCount() const;

private:
    static constexpr VkDeviceSize kDefaultBlockSize = 4u * 1024u * 1024u;

    struct FreeRange {
        VkDeviceSize offset = 0;
        VkDeviceSize size = 0;
    };

    struct MemoryBlock {
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize size = 0;
        uint32_t memoryTypeIndex = 0;
        void* mapped = nullptr;
        bool isDedicated = false;
        std::vector<FreeRange> freeRanges;
        size_t liveAllocations = 0;
    };

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;
    bool allocateFromBlock(
        size_t blockIndex,
        VkDeviceSize size,
        VkDeviceSize alignment,
        VulkanMemoryAllocation& outAllocation);

    VkPhysicalDevice _physicalDevice = VK_NULL_HANDLE;
    VkDevice _device = VK_NULL_HANDLE;
    std::vector<MemoryBlock> _blocks;
    size_t _activeAllocations = 0;
};
}
