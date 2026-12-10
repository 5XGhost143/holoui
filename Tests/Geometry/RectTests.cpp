#include "Geometry/Rect.h"
#include "TestRegistry.h"

HOLO_TEST(Intersect_WhenRectsOverlap_ReturnsOverlappingArea) {
    const holo::Rect first(10.0f, 20.0f, 100.0f, 80.0f);
    const holo::Rect second(50.0f, 40.0f, 120.0f, 100.0f);
    const holo::Rect result = first.intersect(second);

    HOLO_EXPECT(result == holo::Rect(50.0f, 40.0f, 60.0f, 60.0f));
}

HOLO_TEST(Intersect_WhenRectsAreDisjoint_ReturnsEmptyRect) {
    const holo::Rect first(0.0f, 0.0f, 20.0f, 20.0f);
    const holo::Rect second(30.0f, 30.0f, 20.0f, 20.0f);
    const holo::Rect result = first.intersect(second);

    HOLO_EXPECT(result.isEmpty());
}

HOLO_TEST(Contains_WhenPointIsOnTopLeft_ReturnsTrueAndExcludesBottomRight) {
    const holo::Rect bounds(10.0f, 20.0f, 30.0f, 40.0f);

    HOLO_EXPECT(bounds.contains(holo::Vec2(10.0f, 20.0f)));
    HOLO_EXPECT(bounds.contains(holo::Vec2(39.9f, 59.9f)));
    HOLO_EXPECT(!bounds.contains(holo::Vec2(40.0f, 60.0f)));
}
