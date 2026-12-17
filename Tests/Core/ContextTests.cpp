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
#if defined(HOLO_HAS_VULKAN)
    HOLO_EXPECT(holo::PlatformCapabilities::hasVulkan());
#else
    HOLO_EXPECT(!holo::PlatformCapabilities::hasVulkan());
#endif
#if defined(HOLO_HAS_D3D11)
    HOLO_EXPECT(holo::PlatformCapabilities::hasD3D11());
#else
    HOLO_EXPECT(!holo::PlatformCapabilities::hasD3D11());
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

HOLO_TEST(PointerEvents_WhenDisabledOnOverlay_AllowsClicksOnUnderlyingButton) {
    holo::Context ui;
    int clicks = 0;

    auto runGui = [&](float mx, float my, bool down) {
        ui.beginFrame(400.0f, 300.0f, mx, my, down);
        if (holo::button(
                "Target",
                holo::style()
                    .position(holo::Absolute)
                    .left(20)
                    .top(20)
                    .width(120)
                    .height(40))) {
            clicks += 1;
        }
        holo::box(
            holo::style()
                .position(holo::Absolute)
                .left(0)
                .top(0)
                .width(250)
                .height(200)
                .zIndex(20)
                .pointerEvents(false)
                .background(holo::rgba(0, 0, 0, 0.1f)));
        holo::end();
        ui.endFrame();
    };

    runGui(60.0f, 40.0f, false);
    runGui(60.0f, 40.0f, true);
    runGui(60.0f, 40.0f, false);
    HOLO_EXPECT(clicks == 1);
}

HOLO_TEST(IdScopesClipboardAndShortcuts_WhenScopedAndTyping_IsolatesIdsAndProtectsInput) {
    holo::Context ui;
    std::string clipStore = "pasted";
    ui.setClipboardCallbacks({
        [&]() { return clipStore; },
        [&](std::string_view textVal) { clipStore = std::string(textVal); }
    });

    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::pushId(1);
    const uint64_t idA = ui.nextWidgetId("Delete##row");
    holo::popId();
    holo::pushId(2);
    const uint64_t idB = ui.nextWidgetId("Delete##row");
    holo::popId();
    HOLO_EXPECT(idA != idB);
    HOLO_EXPECT(ui.visibleLabel("Delete##row") == "Delete");

    ui.writeClipboard("clipboard-ok");
    HOLO_EXPECT(ui.readClipboard() == "clipboard-ok");
    ui.endFrame();

    ui.setModifiers(false, true, false);
    ui.setKey(holo::Key::K, true);
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    HOLO_EXPECT(holo::shortcut(holo::Key::K, true));
    HOLO_EXPECT(!holo::shortcut(holo::Key::K, false));
    ui.endFrame();
    ui.setKey(holo::Key::K, false);
    ui.setModifiers(false, false, false);
}

HOLO_TEST(WindowChromeAndUiDevMode_WhenDefaultOffOrEnabled_GatesDevToolsAndHitsTitleBar) {
    holo::Context ui;
    HOLO_EXPECT(!ui.uiDevMode());

    ui.beginFrame(800.0f, 600.0f, 100.0f, 18.0f, false);
    const holo::TitleBarActions actions = holo::titleBar("Holo App");
    HOLO_EXPECT(!actions.closeClicked);
    holo::showInspector();
    holo::debugMetrics();
    holo::devThemeEditor();
    ui.endFrame();

    const size_t baseNodeCount = ui.layout().nodes().size();
    HOLO_EXPECT(ui.wantsWindowDrag(100.0f, 18.0f));
    HOLO_EXPECT(ui.hitTestWindowChrome(780.0f, 18.0f) == holo::WindowHitZone::CloseButton);

    ui.setUiDevMode(true);
    HOLO_EXPECT(ui.uiDevMode());
    ui.beginFrame(800.0f, 600.0f, 100.0f, 18.0f, false);
    holo::titleBar("Holo App");
    holo::showInspector();
    holo::debugMetrics();
    holo::devThemeEditor();
    ui.endFrame();

    HOLO_EXPECT(ui.layout().nodes().size() > baseNodeCount + 5);

    ui.setTheme(holo::Nord);
    HOLO_EXPECT(ui.styleStore().resolveColorVar("bg") == holo::Color::fromHex("#2e3440"));
}
