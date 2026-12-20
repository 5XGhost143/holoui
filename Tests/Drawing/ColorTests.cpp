#include "Drawing/Color.h"
#include "TestRegistry.h"

#include <limits>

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

HOLO_TEST(FromHexAndPackRgba8_WhenCaseInsensitiveTransparentOrNanProvided_HandlesSafely) {
    const holo::Color transparent = holo::Color::fromHex("TRANSPARENT");
    HOLO_EXPECT_NEAR(transparent.a, 0.0f, 0.001f);

    const float nanValue = std::numeric_limits<float>::quiet_NaN();
    const holo::Color withNan(nanValue, 1.0f, -0.5f, 1.0f);
    const uint32_t packed = withNan.toRgba8();
    HOLO_EXPECT((packed & 0xFFu) == 0u);
    HOLO_EXPECT(((packed >> 8u) & 0xFFu) == 255u);
    HOLO_EXPECT(((packed >> 16u) & 0xFFu) == 0u);
    HOLO_EXPECT(((packed >> 24u) & 0xFFu) == 255u);
}

HOLO_TEST(OklchAndColorMix_WhenValidInputsProvided_ProducesExpectedPerceptualColors) {
    const holo::Color green = holo::oklch(0.72f, 0.16f, 145.0f, 0.85f);
    HOLO_EXPECT(green.g > green.r);
    HOLO_EXPECT(green.g > green.b);
    HOLO_EXPECT_NEAR(green.a, 0.85f, 0.001f);

    const holo::Color red = holo::Color::fromHex("#ff0000");
    const holo::Color blue = holo::Color::fromHex("#0000ff");
    const holo::Color mid = holo::colorMix(red, blue, 0.5f);
    HOLO_EXPECT(mid.r > 0.2f && mid.b > 0.2f);
    HOLO_EXPECT_NEAR(mid.withAlpha(0.3f).a, 0.3f, 0.001f);
}

HOLO_TEST(ColorStaticHelpers_MatchFreeFunctions) {
    HOLO_EXPECT(holo::Color::rgb(12, 34, 56) == holo::rgb(12, 34, 56));
    HOLO_EXPECT(holo::Color::rgba(255, 106, 0, 0.5f) == holo::rgba(255, 106, 0, 0.5f));
    HOLO_EXPECT(holo::Color::hsl(210.0f, 80.0f, 50.0f, 0.75f) == holo::hsl(210.0f, 80.0f, 50.0f, 0.75f));
    HOLO_EXPECT(holo::Color::oklch(0.7f, 0.15f, 120.0f, 0.9f) == holo::oklch(0.7f, 0.15f, 120.0f, 0.9f));
}
