#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace holo {
class FrameArena {
public:
    explicit FrameArena(size_t defaultBlockBytes = 262144);
    ~FrameArena();

    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;

    void reset();
    void* allocateBytes(size_t bytes, size_t alignment = alignof(std::max_align_t));

    template <typename T>
    T* allocateArray(size_t count) {
        if (count == 0) {
            return nullptr;
        }
        return static_cast<T*>(allocateBytes(sizeof(T) * count, alignof(T)));
    }

    size_t bytesUsed() const;
    size_t bytesReserved() const;

private:
    struct Block {
        uint8_t* data = nullptr;
        size_t capacity = 0;
        size_t used = 0;
    };

    size_t _defaultBlockBytes = 262144;
    std::vector<Block> _blocks;
    size_t _activeBlock = 0;
};
}
