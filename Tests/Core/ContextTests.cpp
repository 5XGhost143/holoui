#include "Core/Holo.h"
#include "TestRegistry.h"

HOLO_TEST(BeginAndEndFrame_WhenExecuted_UpdatesLifecycleAndResetsDrawList) {
    holo::Context ui;
    HOLO_EXPECT(holo::currentContext() == &ui);
    HOLO_EXPECT(!ui.isInsideFrame());

    ui.beginFrame(1280.0f, 720.0f, 300.0f, 200.0f, true);
    HOLO_EXPECT(ui.isInsideFrame());
    HOLO_EXPECT(ui.frameIndex() == 1);
    HOLO_EXPECT(ui.viewportSize() == holo::Vec2(1280.0f, 720.0f));
    HOLO_EXPECT(ui.input().wasMousePressed());

    ui.drawList().addFilledRect(holo::Rect(0.0f, 0.0f, 100.0f, 40.0f), holo::Color::fromHex("#4a8cff"));
    HOLO_EXPECT(ui.drawList().indices().size() == 6);

    ui.endFrame();
    HOLO_EXPECT(!ui.isInsideFrame());
    HOLO_EXPECT(ui.drawList().indices().size() == 6);

    ui.beginFrame(1280.0f, 720.0f, 300.0f, 200.0f, false);
    HOLO_EXPECT(ui.frameIndex() == 2);
    HOLO_EXPECT(ui.drawList().isEmpty());
    ui.endFrame();
}

HOLO_TEST(PlatformCapabilities_OnActivePlatform_EnablesExpectedBackends) {
    HOLO_EXPECT(holo::PlatformCapabilities::hasOpenGL());
    HOLO_EXPECT(holo::PlatformCapabilities::hasVulkan());
#if defined(_WIN32)
    HOLO_EXPECT(holo::PlatformCapabilities::hasD3D11());
    HOLO_EXPECT(holo::PlatformCapabilities::hasD3D12());
#else
    HOLO_EXPECT(!holo::PlatformCapabilities::hasD3D11());
    HOLO_EXPECT(!holo::PlatformCapabilities::hasD3D12());
#endif
}

HOLO_TEST(HitTesting_WhenHigherZIndexPanelOverlapsButton_BlocksClicksOnCoveredButton) {
    holo::Context ui;
    int coveredClicks = 0;

    auto runGui = [&](float mx, float my, bool down, bool showOverlay) {
        ui.beginFrame(400.0f, 300.0f, mx, my, down);
        if (showOverlay) {
            holo::box(
                holo::style()
                    .position(holo::Absolute)
                    .left(0)
                    .top(0)
                    .width(250)
                    .height(200)
                    .zIndex(10)
                    .background("#1e1e2e"));
            holo::end();
        }
        if (holo::button(
                "Behind",
                holo::style()
                    .position(holo::Absolute)
                    .left(20)
                    .top(20)
                    .width(120)
                    .height(40))) {
            coveredClicks += 1;
        }
        ui.endFrame();
    };

    runGui(60.0f, 40.0f, false, true);
    runGui(60.0f, 40.0f, true, true);
    runGui(60.0f, 40.0f, false, true);
    HOLO_EXPECT(coveredClicks == 0);

    runGui(60.0f, 40.0f, false, false);
    runGui(60.0f, 40.0f, true, false);
    runGui(60.0f, 40.0f, false, false);
    HOLO_EXPECT(coveredClicks == 1);
}
