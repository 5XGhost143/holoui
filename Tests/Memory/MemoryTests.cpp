#include "Memory/EpochCache.h"
#include "Memory/FlatMap.h"
#include "Memory/FrameArena.h"
#include "Memory/HandlePool.h"
#include "TestRegistry.h"

#include <cstdint>

namespace {
struct TestPayload {
    int a = 0;
    float b = 0.0f;
};
}

HOLO_TEST(FrameArena_WhenAllocatingAndResetting_ReusesMemoryWithoutLeaks) {
    holo::FrameArena arena(128);
    int* arr = arena.allocateArray<int>(16);
    HOLO_EXPECT(arr != nullptr);
    for (int i = 0; i < 16; i++) {
        arr[i] = i * 3;
    }

    uint8_t* large = static_cast<uint8_t*>(arena.allocateBytes(512, 16));
    HOLO_EXPECT(large != nullptr);
    HOLO_EXPECT((reinterpret_cast<uintptr_t>(large) & 15u) == 0u);
    HOLO_EXPECT(arena.bytesUsed() >= 512u);

    arena.reset();
    HOLO_EXPECT(arena.bytesUsed() == 0u);
    int* reused = arena.allocateArray<int>(4);
    HOLO_EXPECT(reused == arr);
}

HOLO_TEST(HandlePool_WhenRetainedAndReleased_ManagesLifetimeWithoutAtomics) {
    holo::HandlePool<TestPayload> pool;
    const uint32_t h1 = pool.create(TestPayload{42, 3.5f});
    HOLO_EXPECT(h1 != 0u);
    HOLO_EXPECT(pool.get(h1)->a == 42);
    HOLO_EXPECT(pool.freeCount() == 0u);

    pool.retain(h1);
    pool.release(h1);
    HOLO_EXPECT(pool.freeCount() == 0u);
    pool.release(h1);
    HOLO_EXPECT(pool.freeCount() == 1u);

    const uint32_t h2 = pool.create(TestPayload{99, 1.0f});
    HOLO_EXPECT(h2 == h1);
    HOLO_EXPECT(pool.freeCount() == 0u);
    HOLO_EXPECT(pool.get(h2)->a == 99);
    pool.release(h2);
    HOLO_EXPECT(pool.freeCount() == 1u);
}

HOLO_TEST(FlatMap_WhenInsertedErasedAndGrown_MaintainsExactLookups) {
    holo::FlatMap<uint64_t, int> map;
    for (uint64_t i = 1; i <= 40; i++) {
        map[i * 17u] = static_cast<int>(i);
    }
    HOLO_EXPECT(map.size() == 40u);

    for (uint64_t i = 1; i <= 40; i++) {
        int* val = map.find(i * 17u);
        HOLO_EXPECT(val != nullptr && *val == static_cast<int>(i));
    }

    map.eraseIf([](uint64_t key, int) {
        return (key % 2u) == 0u;
    });
    for (uint64_t i = 1; i <= 40; i++) {
        const uint64_t k = i * 17u;
        int* val = map.find(k);
        if ((k % 2u) == 0u) {
            HOLO_EXPECT(val == nullptr);
        } else {
            HOLO_EXPECT(val != nullptr && *val == static_cast<int>(i));
        }
    }
}

HOLO_TEST(EpochCache_WhenEntriesExpire_SweepsStaleEntriesCleanly) {
    holo::EpochCache<uint64_t, int> cache;
    cache.insert(1u, 100, 10u, 8u);
    cache.insert(2u, 200, 15u, 8u);
    HOLO_EXPECT(cache.size() == 2u);

    int* refreshed = cache.find(2u, 50u);
    HOLO_EXPECT(refreshed != nullptr && *refreshed == 200);

    cache.sweep(55u, 20u);
    HOLO_EXPECT(cache.find(1u, 55u) == nullptr);
    HOLO_EXPECT(cache.find(2u, 55u) != nullptr);
}
