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

    template <typename T>
    void registerDestructor(T* object) {
        if (object == nullptr) {
            return;
        }
        _destructors.push_back(DestructorEntry{
            [](void* ptr) { static_cast<T*>(ptr)->~T(); },
            object
        });
    }

    size_t bytesUsed() const;
    size_t bytesReserved() const;

private:
    struct DestructorEntry {
        void (*destroy)(void*) = nullptr;
        void* pointer = nullptr;
    };

    struct Block {
        uint8_t* data = nullptr;
        size_t capacity = 0;
        size_t used = 0;
    };

    void runDestructors();

    size_t _defaultBlockBytes = 262144;
    std::vector<Block> _blocks;
    std::vector<DestructorEntry> _destructors;
    size_t _activeBlock = 0;
};
}
