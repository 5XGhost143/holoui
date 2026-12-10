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
