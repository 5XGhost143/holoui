#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace holo {
template <typename Key, typename Value>
class FlatMap {
public:
    struct Entry {
        Key key{};
        Value value{};
    };

    Value* find(const Key& key) {
        if (_mask == 0) {
            return nullptr;
        }
        size_t idx = hashKey(key) & _mask;
        while (_states[idx] != SlotState::Empty) {
            if (_states[idx] == SlotState::Occupied && _entries[idx].key == key) {
                return &_entries[idx].value;
            }
            idx = (idx + 1) & _mask;
        }
        return nullptr;
    }

    const Value* find(const Key& key) const {
        if (_mask == 0) {
            return nullptr;
        }
        size_t idx = hashKey(key) & _mask;
        while (_states[idx] != SlotState::Empty) {
            if (_states[idx] == SlotState::Occupied && _entries[idx].key == key) {
                return &_entries[idx].value;
            }
            idx = (idx + 1) & _mask;
        }
        return nullptr;
    }

    Value& operator[](const Key& key) {
        ensureCapacityForInsert();
        size_t idx = hashKey(key) & _mask;
        size_t firstTombstone = static_cast<size_t>(-1);
        while (_states[idx] != SlotState::Empty) {
            if (_states[idx] == SlotState::Occupied && _entries[idx].key == key) {
                return _entries[idx].value;
            }
            if (_states[idx] == SlotState::Tombstone && firstTombstone == static_cast<size_t>(-1)) {
                firstTombstone = idx;
            }
            idx = (idx + 1) & _mask;
        }
        const size_t targetIdx = firstTombstone != static_cast<size_t>(-1) ? firstTombstone : idx;
        if (_states[targetIdx] == SlotState::Empty) {
            _usedOrTombstone += 1;
        }
        _states[targetIdx] = SlotState::Occupied;
        _entries[targetIdx].key = key;
        _entries[targetIdx].value = Value{};
        _count += 1;
        return _entries[targetIdx].value;
    }

    bool erase(const Key& key) {
        if (_mask == 0) {
            return false;
        }
        size_t idx = hashKey(key) & _mask;
        while (_states[idx] != SlotState::Empty) {
            if (_states[idx] == SlotState::Occupied && _entries[idx].key == key) {
                _states[idx] = SlotState::Tombstone;
                _entries[idx] = Entry{};
                _count -= 1;
                return true;
            }
            idx = (idx + 1) & _mask;
        }
        return false;
    }

    template <typename Predicate>
    void eraseIf(Predicate&& pred) {
        for (size_t i = 0; i < _states.size(); i++) {
            if (_states[i] == SlotState::Occupied && pred(_entries[i].key, _entries[i].value)) {
                _states[i] = SlotState::Tombstone;
                _entries[i] = Entry{};
                _count -= 1;
            }
        }
    }

    void clear() {
        _states.clear();
        _entries.clear();
        _mask = 0;
        _count = 0;
        _usedOrTombstone = 0;
    }

    void reset() {
        if (!_states.empty()) {
            std::fill(_states.begin(), _states.end(), SlotState::Empty);
        }
        _count = 0;
        _usedOrTombstone = 0;
    }

    size_t size() const {
        return _count;
    }

    bool empty() const {
        return _count == 0;
    }

    template <typename Fn>
    void forEach(Fn&& fn) const {
        for (size_t i = 0; i < _states.size(); i++) {
            if (_states[i] == SlotState::Occupied) {
                fn(_entries[i].key, _entries[i].value);
            }
        }
    }

private:
    enum class SlotState : uint8_t {
        Empty = 0,
        Occupied = 1,
        Tombstone = 2
    };

    static size_t hashKey(uint64_t k) {
        k ^= k >> 33u;
        k *= 0xff51afd7ed558ccdULL;
        k ^= k >> 33u;
        k *= 0xc4ceb9fe1a85ec53ULL;
        k ^= k >> 33u;
        return static_cast<size_t>(k);
    }

    void ensureCapacityForInsert() {
        if (_entries.empty()) {
            rehash(32);
            return;
        }
        if ((_usedOrTombstone + 1) * 10 >= _entries.size() * 7) {
            const size_t nextCap = _count * 2 >= _entries.size() ? _entries.size() * 2 : _entries.size();
            rehash(nextCap);
        }
    }

    void rehash(size_t newCapacity) {
        std::vector<SlotState> oldStates = std::move(_states);
        std::vector<Entry> oldEntries = std::move(_entries);

        _states.assign(newCapacity, SlotState::Empty);
        _entries.resize(newCapacity);
        _mask = newCapacity - 1;
        _count = 0;
        _usedOrTombstone = 0;

        for (size_t i = 0; i < oldStates.size(); i++) {
            if (oldStates[i] == SlotState::Occupied) {
                size_t idx = hashKey(oldEntries[i].key) & _mask;
                while (_states[idx] == SlotState::Occupied) {
                    idx = (idx + 1) & _mask;
                }
                _states[idx] = SlotState::Occupied;
                _entries[idx] = std::move(oldEntries[i]);
                _count += 1;
                _usedOrTombstone += 1;
            }
        }
    }

    std::vector<SlotState> _states;
    std::vector<Entry> _entries;
    size_t _mask = 0;
    size_t _count = 0;
    size_t _usedOrTombstone = 0;
};
}
