#include "Vulkan/VulkanBlockAllocator.h"

#include <algorithm>

namespace holo {
namespace {
VkDeviceSize alignUp(VkDeviceSize value, VkDeviceSize alignment) {
    if (alignment <= 1u) {
        return value;
    }
    return (value + alignment - 1u) & ~(alignment - 1u);
}
}

VulkanBlockAllocator::~VulkanBlockAllocator() {
    destroyAll();
}

void VulkanBlockAllocator::initialize(VkPhysicalDevice physicalDevice, VkDevice device) {
    _physicalDevice = physicalDevice;
    _device = device;
}

void VulkanBlockAllocator::destroyAll() {
    if (_device == VK_NULL_HANDLE) {
        _blocks.clear();
        _activeAllocations = 0;
        return;
    }
    for (MemoryBlock& block : _blocks) {
        if (block.memory != VK_NULL_HANDLE) {
            if (block.mapped != nullptr) {
                vkUnmapMemory(_device, block.memory);
                block.mapped = nullptr;
            }
            vkFreeMemory(_device, block.memory, nullptr);
            block.memory = VK_NULL_HANDLE;
        }
    }
    _blocks.clear();
    _activeAllocations = 0;
}

bool VulkanBlockAllocator::allocate(
    const VkMemoryRequirements& requirements,
    VkMemoryPropertyFlags properties,
    bool mapMemory,
    VulkanMemoryAllocation& outAllocation) {
    outAllocation = VulkanMemoryAllocation{};
    if (_physicalDevice == VK_NULL_HANDLE || _device == VK_NULL_HANDLE || requirements.size == 0) {
        return false;
    }

    const uint32_t memType = findMemoryType(requirements.memoryTypeBits, properties);
    if (memType == UINT32_MAX) {
        return false;
    }

    const VkDeviceSize align = std::max<VkDeviceSize>(requirements.alignment, 1u);
    const bool needsDedicated = requirements.size > kDefaultBlockSize / 2u;

    if (!needsDedicated) {
        for (size_t i = 0; i < _blocks.size(); i++) {
            MemoryBlock& block = _blocks[i];
            if (block.memory == VK_NULL_HANDLE || block.isDedicated || block.memoryTypeIndex != memType) {
                continue;
            }
            if (mapMemory && block.mapped == nullptr) {
                continue;
            }
            if (allocateFromBlock(i, requirements.size, align, outAllocation)) {
                return true;
            }
        }
    }

    const VkDeviceSize blockSize = needsDedicated ? requirements.size : kDefaultBlockSize;
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = blockSize;
    allocInfo.memoryTypeIndex = memType;

    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (vkAllocateMemory(_device, &allocInfo, nullptr, &mem) != VK_SUCCESS) {
        return false;
    }

    void* mapped = nullptr;
    if (mapMemory) {
        if (vkMapMemory(_device, mem, 0, blockSize, 0, &mapped) != VK_SUCCESS) {
            vkFreeMemory(_device, mem, nullptr);
            return false;
        }
    }

    MemoryBlock created;
    created.memory = mem;
    created.size = blockSize;
    created.memoryTypeIndex = memType;
    created.mapped = mapped;
    created.isDedicated = needsDedicated;
    if (!needsDedicated) {
        created.freeRanges.push_back(FreeRange{0u, blockSize});
    }

    size_t targetIndex = _blocks.size();
    for (size_t i = 0; i < _blocks.size(); i++) {
        if (_blocks[i].memory == VK_NULL_HANDLE) {
            targetIndex = i;
            _blocks[i] = std::move(created);
            break;
        }
    }
    if (targetIndex == _blocks.size()) {
        _blocks.push_back(std::move(created));
    }

    if (needsDedicated) {
        _blocks[targetIndex].liveAllocations = 1;
        _activeAllocations += 1;
        outAllocation.memory = mem;
        outAllocation.offset = 0;
        outAllocation.size = blockSize;
        outAllocation.mapped = mapped;
        outAllocation.blockIndex = static_cast<uint32_t>(targetIndex);
        return true;
    }

    return allocateFromBlock(targetIndex, requirements.size, align, outAllocation);
}

void VulkanBlockAllocator::free(VulkanMemoryAllocation& allocation) {
    if (allocation.blockIndex >= _blocks.size() || allocation.size == 0) {
        allocation = VulkanMemoryAllocation{};
        return;
    }

    MemoryBlock& block = _blocks[allocation.blockIndex];
    if (block.liveAllocations > 0) {
        block.liveAllocations -= 1;
    }
    if (_activeAllocations > 0) {
        _activeAllocations -= 1;
    }

    if (block.isDedicated || block.liveAllocations == 0) {
        if (block.memory != VK_NULL_HANDLE) {
            if (block.mapped != nullptr) {
                vkUnmapMemory(_device, block.memory);
                block.mapped = nullptr;
            }
            vkFreeMemory(_device, block.memory, nullptr);
            block.memory = VK_NULL_HANDLE;
        }
        block.freeRanges.clear();
        block.size = 0;
        allocation = VulkanMemoryAllocation{};
        return;
    }

    block.freeRanges.push_back(FreeRange{allocation.offset, allocation.size});
    std::sort(
        block.freeRanges.begin(),
        block.freeRanges.end(),
        [](const FreeRange& a, const FreeRange& b) {
            return a.offset < b.offset;
        });

    size_t write = 0;
    for (size_t read = 0; read < block.freeRanges.size(); read++) {
        if (write > 0 &&
            block.freeRanges[write - 1].offset + block.freeRanges[write - 1].size ==
                block.freeRanges[read].offset) {
            block.freeRanges[write - 1].size += block.freeRanges[read].size;
        } else {
            block.freeRanges[write] = block.freeRanges[read];
            write += 1;
        }
    }
    block.freeRanges.resize(write);
    allocation = VulkanMemoryAllocation{};
}

size_t VulkanBlockAllocator::blockCount() const {
    size_t count = 0;
    for (const MemoryBlock& block : _blocks) {
        if (block.memory != VK_NULL_HANDLE) {
            count += 1;
        }
    }
    return count;
}

size_t VulkanBlockAllocator::activeAllocationCount() const {
    return _activeAllocations;
}

uint32_t VulkanBlockAllocator::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(_physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((typeFilter & (1u << i)) != 0u &&
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool VulkanBlockAllocator::allocateFromBlock(
    size_t blockIndex,
    VkDeviceSize size,
    VkDeviceSize alignment,
    VulkanMemoryAllocation& outAllocation) {
    MemoryBlock& block = _blocks[blockIndex];
    for (size_t i = 0; i < block.freeRanges.size(); i++) {
        const FreeRange range = block.freeRanges[i];
        const VkDeviceSize alignedOffset = alignUp(range.offset, alignment);
        const VkDeviceSize padding = alignedOffset - range.offset;
        if (padding > range.size || range.size - padding < size) {
            continue;
        }

        const VkDeviceSize remainder = (range.size - padding) - size;
        if (padding > 0 && remainder > 0) {
            block.freeRanges[i] = FreeRange{range.offset, padding};
            block.freeRanges.insert(
                block.freeRanges.begin() + static_cast<std::ptrdiff_t>(i + 1),
                FreeRange{alignedOffset + size, remainder});
        } else if (padding > 0) {
            block.freeRanges[i] = FreeRange{range.offset, padding};
        } else if (remainder > 0) {
            block.freeRanges[i] = FreeRange{alignedOffset + size, remainder};
        } else {
            block.freeRanges.erase(block.freeRanges.begin() + static_cast<std::ptrdiff_t>(i));
        }

        block.liveAllocations += 1;
        _activeAllocations += 1;
        outAllocation.memory = block.memory;
        outAllocation.offset = alignedOffset;
        outAllocation.size = size;
        outAllocation.mapped = block.mapped != nullptr
            ? static_cast<uint8_t*>(block.mapped) + alignedOffset
            : nullptr;
        outAllocation.blockIndex = static_cast<uint32_t>(blockIndex);
        return true;
    }
    return false;
}
}
