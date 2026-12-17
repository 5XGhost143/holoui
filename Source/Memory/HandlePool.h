#pragma once

#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace holo {
template <typename T>
class HandlePool {
public:
    ~HandlePool() {
        _alive = false;
    }

    uint32_t create(T value) {
        if (!_freeList.empty()) {
            const uint32_t handle = _freeList.back();
            _freeList.pop_back();
            Slot& slot = _slots[handle - 1];
            slot.value = std::move(value);
            slot.refs = 1;
            return handle;
        }
        _slots.push_back(Slot{std::move(value), 1});
        return static_cast<uint32_t>(_slots.size());
    }

    void retain(uint32_t handle) {
        if (_alive && handle != 0 && handle <= _slots.size()) {
            _slots[handle - 1].refs += 1;
        }
    }

    void release(uint32_t handle) {
        if (!_alive || handle == 0 || handle > _slots.size()) {
            return;
        }
        Slot& slot = _slots[handle - 1];
        if (slot.refs > 0) {
            slot.refs -= 1;
        }
        if (slot.refs == 0) {
            slot.value = T{};
            _freeList.push_back(handle);
        }
    }

    const T* get(uint32_t handle) const {
        if (!_alive || handle == 0 || handle > _slots.size()) {
            return nullptr;
        }
        return &_slots[handle - 1].value;
    }

    T* getMutableIfUnique(uint32_t handle) {
        if (!_alive || handle == 0 || handle > _slots.size()) {
            return nullptr;
        }
        Slot& slot = _slots[handle - 1];
        return slot.refs == 1 ? &slot.value : nullptr;
    }

    size_t capacity() const {
        return _slots.size();
    }

    size_t freeCount() const {
        return _freeList.size();
    }

private:
    struct Slot {
        T value{};
        uint32_t refs = 0;
    };

    bool _alive = true;
    std::deque<Slot> _slots;
    std::vector<uint32_t> _freeList;
};
}
