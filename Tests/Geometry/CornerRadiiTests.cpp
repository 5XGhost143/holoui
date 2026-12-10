#include "Geometry/CornerRadii.h"
#include "TestRegistry.h"

HOLO_TEST(Clamped_WhenCornerRadiiExceedRectDimensions_ScalesProportionallyLikeCss) {
    const holo::CornerRadii oversized(80.0f, 80.0f, 40.0f, 40.0f);
    const holo::CornerRadii clamped = oversized.clamped(100.0f, 60.0f);

    HOLO_EXPECT_NEAR(clamped.topLeft + clamped.topRight, 60.0f * (160.0f / 120.0f), 0.001f);
    HOLO_EXPECT(clamped.topLeft + clamped.topRight <= 100.001f);
    HOLO_EXPECT(clamped.topLeft + clamped.bottomLeft <= 60.001f);
    HOLO_EXPECT(clamped.topRight + clamped.bottomRight <= 60.001f);
}

HOLO_TEST(Clamped_WhenNegativeRadiiProvided_ClampsToZero) {
    const holo::CornerRadii negative(-10.0f, 12.0f, -4.0f, 8.0f);
    const holo::CornerRadii clamped = negative.clamped(100.0f, 100.0f);

    HOLO_EXPECT_NEAR(clamped.topLeft, 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(clamped.topRight, 12.0f, 0.001f);
    HOLO_EXPECT_NEAR(clamped.bottomRight, 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(clamped.bottomLeft, 8.0f, 0.001f);
}
