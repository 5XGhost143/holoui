#pragma once

#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace holo {
template <typename T>
class SlabPool {
public:
    class Ptr {
    public:
        Ptr() = default;

        Ptr(const Ptr& other)
            : _pool(other._pool), _node(other._node) {
            retain();
        }

        Ptr(Ptr&& other) noexcept
            : _pool(other._pool), _node(other._node) {
            other._pool = nullptr;
            other._node = nullptr;
        }

        ~Ptr() {
            release();
        }

        Ptr& operator=(const Ptr& other) {
            if (this != &other) {
                release();
                _pool = other._pool;
                _node = other._node;
                retain();
            }
            return *this;
        }

        Ptr& operator=(Ptr&& other) noexcept {
            if (this != &other) {
                release();
                _pool = other._pool;
                _node = other._node;
                other._pool = nullptr;
                other._node = nullptr;
            }
            return *this;
        }

        const T* get() const {
            return _node != nullptr ? &_node->value : nullptr;
        }

        const T& operator*() const {
            return _node->value;
        }

        const T* operator->() const {
            return &_node->value;
        }

        bool operator==(std::nullptr_t) const {
            return _node == nullptr;
        }

        bool operator!=(std::nullptr_t) const {
            return _node != nullptr;
        }

        explicit operator bool() const {
            return _node != nullptr;
        }

    private:
        friend class SlabPool<T>;

        struct Node {
            T value{};
            uint32_t refs = 0;
        };

        Ptr(SlabPool<T>* pool, Node* node)
            : _pool(pool), _node(node) {
            retain();
        }

        void retain() {
            if (_node != nullptr) {
                _node->refs += 1;
            }
        }

        void release() {
            if (_node != nullptr) {
                if (_pool != nullptr && _pool->_alive) {
                    if (_node->refs > 0) {
                        _node->refs -= 1;
                    }
                    if (_node->refs == 0) {
                        _pool->recycle(_node);
                    }
                }
                _pool = nullptr;
                _node = nullptr;
            }
        }

        SlabPool<T>* _pool = nullptr;
        Node* _node = nullptr;
    };

    ~SlabPool() {
        _alive = false;
    }

    using Node = typename Ptr::Node;

    Ptr create(T value) {
        Node* node = nullptr;
        if (!_freeList.empty()) {
            node = _freeList.back();
            _freeList.pop_back();
            node->value = std::move(value);
            node->refs = 0;
        } else {
            _storage.push_back(Node{std::move(value), 0});
            node = &_storage.back();
        }
        return Ptr(this, node);
    }

    size_t capacity() const {
        return _storage.size();
    }

    size_t freeCount() const {
        return _freeList.size();
    }

private:
    void recycle(Node* node) {
        node->value = T{};
        _freeList.push_back(node);
    }

    bool _alive = true;
    std::deque<Node> _storage;
    std::vector<Node*> _freeList;
};
}
