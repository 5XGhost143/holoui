#include "Memory/FrameArena.h"

#include <algorithm>
#include <cstdlib>

namespace holo {
FrameArena::FrameArena(size_t defaultBlockBytes)
    : _defaultBlockBytes(defaultBlockBytes > 4096 ? defaultBlockBytes : 4096) {
}

FrameArena::~FrameArena() {
    runDestructors();
    for (Block& block : _blocks) {
        std::free(block.data);
    }
    _blocks.clear();
}

void FrameArena::runDestructors() {
    for (size_t i = _destructors.size(); i > 0;) {
        i -= 1;
        const DestructorEntry& entry = _destructors[i];
        if (entry.destroy != nullptr && entry.pointer != nullptr) {
            entry.destroy(entry.pointer);
        }
    }
    _destructors.clear();
}

void FrameArena::reset() {
    runDestructors();
    for (Block& block : _blocks) {
        block.used = 0;
    }
    _activeBlock = 0;
}

void* FrameArena::allocateBytes(size_t bytes, size_t alignment) {
    if (bytes == 0) {
        return nullptr;
    }
    const size_t safeAlign = alignment > 0 ? alignment : 1;

    while (_activeBlock < _blocks.size()) {
        Block& block = _blocks[_activeBlock];
        const uintptr_t baseAddr = reinterpret_cast<uintptr_t>(block.data);
        const uintptr_t curAddr = baseAddr + block.used;
        const uintptr_t alignedAddr = (curAddr + safeAlign - 1) & ~(safeAlign - 1);
        const size_t endOffset = static_cast<size_t>(alignedAddr - baseAddr) + bytes;
        if (endOffset <= block.capacity) {
            block.used = endOffset;
            return reinterpret_cast<void*>(alignedAddr);
        }
        _activeBlock += 1;
    }

    const size_t blockSize = std::max(_defaultBlockBytes, bytes + safeAlign);
    Block newBlock;
    newBlock.data = static_cast<uint8_t*>(std::malloc(blockSize));
    newBlock.capacity = blockSize;
    newBlock.used = 0;
    if (newBlock.data == nullptr) {
        return nullptr;
    }
    _blocks.push_back(newBlock);
    _activeBlock = _blocks.size() - 1;

    Block& active = _blocks[_activeBlock];
    const uintptr_t baseAddr = reinterpret_cast<uintptr_t>(active.data);
    const uintptr_t alignedAddr = (baseAddr + safeAlign - 1) & ~(safeAlign - 1);
    active.used = static_cast<size_t>(alignedAddr - baseAddr) + bytes;
    return reinterpret_cast<void*>(alignedAddr);
}

size_t FrameArena::bytesUsed() const {
    size_t total = 0;
    for (const Block& block : _blocks) {
        total += block.used;
    }
    return total;
}

size_t FrameArena::bytesReserved() const {
    size_t total = 0;
    for (const Block& block : _blocks) {
        total += block.capacity;
    }
    return total;
}
}
