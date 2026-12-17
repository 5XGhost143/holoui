#pragma once

#include "Memory/FlatMap.h"

#include <cstdint>
#include <utility>

namespace holo {
template <typename Key, typename Value>
class EpochCache {
public:
    Value* find(const Key& key, uint64_t currentFrame) {
        TimedEntry* entry = _map.find(key);
        if (entry == nullptr) {
            return nullptr;
        }
        entry->lastUsedFrame = currentFrame;
        return &entry->value;
    }

    Value& insert(const Key& key, Value value, uint64_t currentFrame, size_t maxEntries = 512) {
        if (_map.size() >= maxEntries && _map.find(key) == nullptr) {
            sweep(currentFrame, 4);
            if (_map.size() >= maxEntries) {
                _map.clear();
            }
        }
        TimedEntry& entry = _map[key];
        entry.value = std::move(value);
        entry.lastUsedFrame = currentFrame;
        return entry.value;
    }

    void sweep(uint64_t currentFrame, uint64_t ttlFrames = 60) {
        _map.eraseIf([&](const Key&, const TimedEntry& entry) {
            return currentFrame > entry.lastUsedFrame + ttlFrames;
        });
    }

    void clear() {
        _map.clear();
    }

    size_t size() const {
        return _map.size();
    }

private:
    struct TimedEntry {
        Value value{};
        uint64_t lastUsedFrame = 0;
    };

    FlatMap<Key, TimedEntry> _map;
};
}
