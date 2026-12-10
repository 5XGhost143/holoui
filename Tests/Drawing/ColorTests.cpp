#include "Drawing/Color.h"
#include "TestRegistry.h"

HOLO_TEST(FromHex_WhenSixDigitHexProvided_ParsesChannelsAccurately) {
    const holo::Color color = holo::Color::fromHex("#4a8cff");

    HOLO_EXPECT_NEAR(color.r, 74.0f / 255.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.g, 140.0f / 255.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.b, 1.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.a, 1.0f, 0.001f);
}

HOLO_TEST(FromHex_WhenShortAndAlphaHexProvided_ExpandsNibbles) {
    const holo::Color color = holo::Color::fromHex("#0f88");

    HOLO_EXPECT_NEAR(color.r, 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.g, 1.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.b, 136.0f / 255.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.a, 136.0f / 255.0f, 0.001f);
}

HOLO_TEST(Hsl_WhenPrimaryRedHueProvided_ProducesPureRed) {
    const holo::Color color = holo::hsl(0.0f, 100.0f, 50.0f);

    HOLO_EXPECT_NEAR(color.r, 1.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.g, 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.b, 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(color.a, 1.0f, 0.001f);
}
