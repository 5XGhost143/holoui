#include "HoloUI.h"
#include "TestRegistry.h"

#include <array>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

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

HOLO_TEST(WindowFrameAndUiDevMode_WhenDefaultOffOrEnabled_GatesDevToolsAndHitsTitleBar) {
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
    HOLO_EXPECT(ui.hitTestWindowFrame(780.0f, 18.0f) == holo::WindowHitZone::CloseButton);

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

HOLO_TEST(HorizontalScrollbarAndPerspective_WhenScrolledOrRotated_ScrollsHorizontallyAndAppliesPerspective) {
    holo::Context ui;
    auto runFrame = [&](float mx, float my, bool down) {
        ui.beginFrame(400.0f, 200.0f, mx, my, down, 0.016f);
        holo::box(holo::style().width(200).height(100).overflow(holo::Scroll).scrollbarWidth(10.0f));
        holo::box(holo::style().width(500).height(40).background(holo::Color::fromHex("#334455")));
        holo::end();
        holo::end();
        holo::box(holo::style().width(100).height(50).rotateY(45.0f).perspective(150.0f)
            .background(holo::Color::fromHex("#556677")));
        holo::end();
        ui.endFrame();
    };

    runFrame(100.0f, 94.0f, false);
    runFrame(100.0f, 94.0f, true);
    runFrame(180.0f, 94.0f, true);
    HOLO_EXPECT(ui.layout().node(0).scrollOffset.x > 100.0f);

    const size_t rotVertStart = ui.drawList().vertices().size();
    HOLO_EXPECT(rotVertStart >= 8);
    ui.beginFrame(400.0f, 200.0f, 0.0f, 0.0f, false, 0.016f);
    holo::box(holo::style().width(100).height(50).rotateY(45.0f).perspective(150.0f)
        .background(holo::Color::fromHex("#556677")));
    holo::end();
    ui.endFrame();
    const float withPerspWidth = ui.drawList().vertices()[2].position.x -
        ui.drawList().vertices()[0].position.x;

    ui.beginFrame(400.0f, 200.0f, 0.0f, 0.0f, false, 0.016f);
    holo::box(holo::style().width(100).height(50).rotateY(45.0f).background(holo::Color::fromHex("#556677")));
    holo::end();
    ui.endFrame();
    const float orthoWidth = ui.drawList().vertices()[2].position.x -
        ui.drawList().vertices()[0].position.x;

    HOLO_EXPECT(withPerspWidth < orthoWidth - 2.0f);
}

HOLO_TEST(WindowAndPlatformApis_WhenConfigured_DispatchCallbacksAndPopupsCleanly) {
    holo::Context ui;
    ui.makeCurrent();

    bool minimized = false;
    bool maximized = false;
    bool closed = false;
    bool dragged = false;
    bool titleVisible = true;
    holo::WindowBackdrop lastBackdrop = holo::WindowBackdrop::None;

    holo::setWindowCallbacks({
        [&]() { minimized = true; },
        [&]() { maximized = true; },
        [&]() { closed = true; },
        [&]() { dragged = true; },
        [&](bool vis) { titleVisible = vis; },
        [&](const holo::WindowAppearance& app) { lastBackdrop = app.backdrop; }
    });

    holo::Rect imeRect;
    holo::PlatformCallbacks platCb;
    platCb.detectSystemTheme = []() { return holo::Theme::Light; };
    platCb.detectReducedMotion = []() { return true; };
    platCb.getDpiScale = []() { return 1.5f; };
    platCb.setImeCursorRect = [&](const holo::Rect& r) { imeRect = r; };
    platCb.openFileDialog = [](std::string_view, std::string_view, std::string_view) {
        return std::string("picked.png");
    };
    holo::setPlatformCallbacks(std::move(platCb));
    HOLO_EXPECT(holo::openFileDialog() == "picked.png");

    int popupCreates = 0;
    int popupUpdates = 0;
    int popupDestroys = 0;
    holo::setPopupWindowCallbacks({
        [&](const holo::Rect&) -> uint64_t {
            popupCreates += 1;
            return 42u;
        },
        [&](uint64_t handle, const holo::Rect&) {
            if (handle == 42u) {
                popupUpdates += 1;
            }
        },
        [&](uint64_t handle) {
            if (handle == 42u) {
                popupDestroys += 1;
            }
        }
    });

    holo::setTitleBarVisible(false);
    HOLO_EXPECT(!holo::isTitleBarVisible());
    HOLO_EXPECT(!titleVisible);

    holo::setWindowAppearance(holo::WindowBackdrop::Acrylic, true, true);
    HOLO_EXPECT(lastBackdrop == holo::WindowBackdrop::Acrylic);
    HOLO_EXPECT(ui.windowAppearance().backdrop == holo::WindowBackdrop::Acrylic);

    ui.syncWithSystemSettings();
    HOLO_EXPECT(ui.theme() == holo::Theme::Light);
    HOLO_EXPECT(ui.prefersReducedMotion());
    HOLO_EXPECT_NEAR(ui.platformDpiScale(), 1.5f, 0.001f);

    holo::minimizeWindow();
    holo::toggleMaximizeWindow();
    holo::closeWindow();
    holo::startWindowDrag();
    HOLO_EXPECT(minimized && maximized && closed && dragged);

    ui.setImeCursorRect(holo::Rect(12.0f, 34.0f, 2.0f, 18.0f));
    HOLO_EXPECT_NEAR(imeRect.x, 12.0f, 0.001f);
    HOLO_EXPECT_NEAR(imeRect.y, 34.0f, 0.001f);

    ui.beginFrame(400.0f, 200.0f, 0.0f, 0.0f, false);
    const uint64_t h1 = ui.syncExternalPopupWindow(77u, holo::Rect(10.0f, 20.0f, 120.0f, 80.0f));
    const uint64_t h2 = ui.syncExternalPopupWindow(77u, holo::Rect(15.0f, 25.0f, 120.0f, 80.0f));
    ui.endFrame();
    HOLO_EXPECT(h1 == 42u && h2 == 42u);
    HOLO_EXPECT(popupCreates == 1);
    HOLO_EXPECT(popupUpdates == 1);
    HOLO_EXPECT(popupDestroys == 0);

    ui.beginFrame(400.0f, 200.0f, 0.0f, 0.0f, false);
    ui.endFrame();
    HOLO_EXPECT(popupDestroys == 1);

    int64_t ncResult = -1;
    int fakeHwnd = 1;
    const bool handledCalc = holo::Win32Platform::handleWindowMessage(
        &fakeHwnd,
        0x0083u,
        1u,
        0,
        ui,
        ncResult);
#if defined(_WIN32)
    HOLO_EXPECT(handledCalc);
    HOLO_EXPECT(ncResult == 0);
#else
    HOLO_EXPECT(!handledCalc);
#endif

    ui.setViewportScale(1.25f);
    HOLO_EXPECT_NEAR(ui.viewportScale(), 1.25f, 0.001f);
    const bool loadedSys = ui.loadSystemDefaultFont();
#if defined(_WIN32)
    HOLO_EXPECT(loadedSys);
#else
    (void)loadedSys;
#endif
}

HOLO_TEST(AccessibilityTreeThemeJsonAndLayoutDump_WhenQueried_ProduceAccurateData) {
    holo::Context ui;
    size_t treeNodeCount = 0;
    uint64_t focusedA11yId = 0;
    holo::AccessibilityCallbacks a11yCb;
    a11yCb.onTreeUpdated = [&](std::span<const holo::AccessibleNode> tree) {
        treeNodeCount = tree.size();
    };
    a11yCb.onFocusChanged = [&](const holo::AccessibleNode& n) {
        focusedA11yId = n.id;
    };
    ui.setAccessibilityCallbacks(std::move(a11yCb));

    ui.beginFrame(640.0f, 480.0f, 0.0f, 0.0f, false);
    holo::window("A11yWin", holo::style().padding(8));
    holo::button("SaveBtn", holo::style().width(100).height(32));
    holo::end();
    ui.endFrame();

    holo::Vec2 btnCenter(40.0f, 55.0f);
    for (const holo::AccessibleNode& an : ui.accessibleNodes()) {
        if (an.role == holo::AccessibleRole::Button && an.name == "SaveBtn") {
            btnCenter = holo::Vec2(an.bounds.x + 10.0f, an.bounds.y + 10.0f);
            break;
        }
    }

    ui.beginFrame(640.0f, 480.0f, btnCenter.x, btnCenter.y, true);
    holo::window("A11yWin", holo::style().padding(8));
    holo::button("SaveBtn", holo::style().width(100).height(32));
    holo::end();
    ui.endFrame();

    HOLO_EXPECT(treeNodeCount >= 2u);
    HOLO_EXPECT(!ui.accessibleNodes().empty());
    HOLO_EXPECT(focusedA11yId != 0u);

    const std::string dump = ui.dumpLayoutSummary();
    HOLO_EXPECT(dump.find("SaveBtn") != std::string::npos);

    ui.setVar("accent", "#123456");
    const std::string json = ui.styleStore().exportThemeJson();
    HOLO_EXPECT(json.find("#123456") != std::string::npos);

    holo::StyleStore imported;
    HOLO_EXPECT(imported.importThemeJson(json));
    HOLO_EXPECT(imported.resolveColorVar("accent") == holo::Color::fromHex("#123456"));
}

HOLO_TEST(ScaleModesAndHiDpiFontRaster_WhenScaledAcrossResolutions_WorkConsistently) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    holo::PlatformCallbacks platCb;
    platCb.getDpiScale = []() { return 2.0f; };
    ui.setPlatformCallbacks(std::move(platCb));
    ui.setScaleMode(holo::ScaleMode::DpiAware);

    bool clicked = false;
    auto runScaledFrame = [&](float mx, float my, bool down) {
        ui.beginFrame(1920.0f, 1080.0f, mx, my, down);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).padding(20));
        if (holo::button("ScaledBtn", holo::style().width(100).height(40))) {
            clicked = true;
        }
        holo::end();
        ui.endFrame();
    };

    runScaledFrame(140.0f, 80.0f, false);
    HOLO_EXPECT_NEAR(ui.effectiveScale(), 2.0f, 0.001f);
    HOLO_EXPECT_NEAR(ui.viewportSize().x, 960.0f, 0.1f);
    HOLO_EXPECT_NEAR(ui.viewportSize().y, 540.0f, 0.1f);
    HOLO_EXPECT_NEAR(ui.framebufferSize().x, 1920.0f, 0.1f);
    HOLO_EXPECT_NEAR(ui.fontAtlas().rasterScale(), 2.0f, 0.001f);

    runScaledFrame(140.0f, 80.0f, true);
    runScaledFrame(140.0f, 80.0f, false);
    HOLO_EXPECT(clicked);

    holo::RenderPlan plan;
    holo::RenderPlannerOptions opts;
    opts.framebufferWidth = 1920;
    opts.framebufferHeight = 1080;
    holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), opts, plan);
    HOLO_EXPECT(plan.viewportWidth == 1920);
    HOLO_EXPECT(plan.viewportHeight == 1080);
    HOLO_EXPECT_NEAR(plan.logicalViewport.x, 960.0f, 0.1f);
    HOLO_EXPECT_NEAR(plan.logicalViewport.y, 540.0f, 0.1f);

    ui.setScaleMode(holo::ScaleMode::ReferenceFit);
    ui.setReferenceResolution(1280.0f, 760.0f);
    ui.beginFrame(2560.0f, 1520.0f, 0.0f, 0.0f, false);
    ui.endFrame();
    HOLO_EXPECT_NEAR(ui.effectiveScale(), 2.0f, 0.001f);
    HOLO_EXPECT_NEAR(ui.viewportSize().x, 1280.0f, 0.1f);
    HOLO_EXPECT_NEAR(ui.viewportSize().y, 760.0f, 0.1f);
}

HOLO_TEST(ModalAndFocusTrap_BlockBackgroundScrollAndOccludedButtonFocus) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    bool modalOpen = false;
    bool openBtnTriggered = false;
    uint64_t bgScrollKey = 0;

    auto pump = [&](float mx, float my, bool down, float wheelY = 0.0f) {
        if (wheelY != 0.0f) {
            ui.addScroll(0.0f, wheelY);
        }
        ui.beginFrame(800.0f, 600.0f, mx, my, down, 0.016f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).flex(holo::Column));
        if (holo::button("OpenModal", holo::style().width(160).height(40))) {
            openBtnTriggered = true;
            modalOpen = true;
        }
        holo::scrollArea(holo::style().width(holo::percent(100)).grow(1.0f));
        bgScrollKey = ui.layout().nodes().back().stableKey;
        for (int i = 0; i < 30; i++) {
            holo::box(holo::style().width(holo::percent(100)).height(50));
            holo::end();
        }
        holo::end();
        if (holo::beginModal("TrapTest", modalOpen)) {
            holo::text("Inside modal");
            holo::endModal();
        }
        holo::end();
        ui.endFrame();
    };

    pump(0.0f, 0.0f, false);
    pump(50.0f, 20.0f, false);
    pump(50.0f, 20.0f, true);
    pump(50.0f, 20.0f, false);
    HOLO_EXPECT(modalOpen);
    HOLO_EXPECT(openBtnTriggered);

    openBtnTriggered = false;
    pump(300.0f, 300.0f, false, -2.0f);
    HOLO_EXPECT(ui.scrollOffsetFor(bgScrollKey).y == 0.0f);

    ui.setKey(holo::Key::Enter, true);
    pump(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Enter, false);
    HOLO_EXPECT(!openBtnTriggered);
}

HOLO_TEST(Accessibility_WidgetRolesRangesAndActionQueueExecution) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.setAccessibilityEnabled(true);

    bool buttonClicked = false;
    bool checkState = false;
    float sliderVal = 20.0f;
    std::string textVal = "hello";
    std::string pwdVal = "secret";
    int selectIdx = 0;
    int tabIdx = 0;
    bool modalOpen = true;
    const std::array<std::string_view, 2> options = {"Alpha", "Beta"};
    const std::array<std::string_view, 2> tabNames = {"First", "Second"};

    uint64_t btnId = 0;
    uint64_t chkId = 0;
    uint64_t sldId = 0;
    uint64_t txtId = 0;
    uint64_t selId = 0;

    auto drawUi = [&]() {
        ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false, 0.016f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).flex(holo::Column).gap(8));
        if (holo::button("ActionBtn")) {
            buttonClicked = true;
        }
        if (holo::checkbox("AgreeChk", checkState)) {
        }
        holo::slider("Volume", sliderVal, 0.0f, 100.0f);
        holo::textInput("Search", textVal);
        holo::passwordInput("Pass", pwdVal);
        holo::select("Choices", selectIdx, options);
        holo::tabs("NavTabs", tabIdx, tabNames);
        holo::progressBar(0.45f);
        if (holo::beginModal("ConfirmDialog", modalOpen)) {
            holo::text("ModalBody");
            holo::endModal();
        }
        holo::end();
        ui.endFrame();
    };

    drawUi();

    bool foundBtn = false;
    bool foundChk = false;
    bool foundSld = false;
    bool foundTxt = false;
    bool foundPwd = false;
    bool foundSel = false;
    bool foundTab = false;
    bool foundProg = false;
    bool foundDlg = false;
    bool anyChildren = false;

    for (const holo::AccessibleNode& n : ui.accessibleNodes()) {
        if (!n.childIndices.empty()) {
            anyChildren = true;
        }
        if (n.role == holo::AccessibleRole::Button && n.name == "ActionBtn") {
            foundBtn = true;
            btnId = n.id;
        } else if (n.role == holo::AccessibleRole::CheckBox && n.name == "AgreeChk") {
            foundChk = true;
            chkId = n.id;
            HOLO_EXPECT(n.hasToggleState);
        } else if (n.role == holo::AccessibleRole::Slider) {
            foundSld = true;
            sldId = n.id;
            HOLO_EXPECT(n.hasRangeValue);
            HOLO_EXPECT_NEAR(static_cast<float>(n.minValue), 0.0f, 0.001f);
            HOLO_EXPECT_NEAR(static_cast<float>(n.maxValue), 100.0f, 0.001f);
            HOLO_EXPECT_NEAR(static_cast<float>(n.numericValue), 20.0f, 0.001f);
        } else if (n.role == holo::AccessibleRole::TextBox && n.isPassword) {
            foundPwd = true;
            HOLO_EXPECT(n.value.empty());
            HOLO_EXPECT(n.name.find("secret") == std::string::npos);
        } else if (n.role == holo::AccessibleRole::TextBox && n.value == "hello") {
            foundTxt = true;
            txtId = n.id;
        } else if (n.role == holo::AccessibleRole::ComboBox) {
            foundSel = true;
            selId = n.id;
            HOLO_EXPECT(n.hasExpandState);
            HOLO_EXPECT(!n.expanded);
        } else if (n.role == holo::AccessibleRole::Tab) {
            foundTab = true;
        } else if (n.role == holo::AccessibleRole::ProgressBar) {
            foundProg = true;
            HOLO_EXPECT(n.hasRangeValue);
            HOLO_EXPECT_NEAR(static_cast<float>(n.numericValue), 0.45f, 0.01f);
        } else if (n.role == holo::AccessibleRole::Dialog) {
            foundDlg = true;
        }
    }

    HOLO_EXPECT(anyChildren);
    HOLO_EXPECT(foundBtn);
    HOLO_EXPECT(foundChk);
    HOLO_EXPECT(foundSld);
    HOLO_EXPECT(foundTxt);
    HOLO_EXPECT(foundPwd);
    HOLO_EXPECT(foundSel);
    HOLO_EXPECT(foundTab);
    HOLO_EXPECT(foundProg);
    HOLO_EXPECT(foundDlg);

    ui.queueAccessibleAction(btnId, holo::AccessibleAction::Invoke);
    ui.queueAccessibleAction(chkId, holo::AccessibleAction::Toggle);
    ui.queueAccessibleAction(sldId, holo::AccessibleAction::SetNumericValue, std::string_view(), 75.0);
    ui.queueAccessibleAction(txtId, holo::AccessibleAction::SetValue, "updated");
    ui.queueAccessibleAction(selId, holo::AccessibleAction::Expand);

    drawUi();

    HOLO_EXPECT(buttonClicked);
    HOLO_EXPECT(checkState);
    HOLO_EXPECT_NEAR(sliderVal, 75.0f, 0.01f);
    HOLO_EXPECT(textVal == "updated");

    bool expandedAfter = false;
    for (const holo::AccessibleNode& n : ui.accessibleNodes()) {
        if (n.id == selId) {
            expandedAfter = n.expanded;
        }
    }
    HOLO_EXPECT(expandedAfter);
}

#if defined(_WIN32)
HOLO_TEST(Win32Accessibility_UiaGetObjectReturnsProvider) {
    HWND msgHwnd = CreateWindowExW(
        0,
        L"STATIC",
        L"HoloA11yTest",
        0,
        0,
        0,
        100,
        100,
        HWND_MESSAGE,
        nullptr,
        GetModuleHandleW(nullptr),
        nullptr);
    HOLO_EXPECT(msgHwnd != nullptr);

    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.bindNativeWindow(msgHwnd, true);
    HOLO_EXPECT(ui.accessibilityEnabled());

    ui.beginFrame(640.0f, 480.0f, 0.0f, 0.0f, false, 0.016f);
    holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)));
    holo::button("UiaButton");
    holo::end();
    ui.endFrame();

    int64_t getObjResult = 0;
    const bool handled = holo::Win32Platform::handleWindowMessage(
        msgHwnd,
        WM_GETOBJECT,
        0,
        static_cast<int64_t>(-25),
        ui,
        getObjResult);
    HOLO_EXPECT(handled);
    HOLO_EXPECT(getObjResult != 0);

    holo::Win32Platform::detachWindowHook(msgHwnd);
    DestroyWindow(msgHwnd);
}
#endif

HOLO_TEST(ContextNeedsRedraw_ReflectsIdleToastsAndActiveTransitions) {
    holo::Context ui;
    auto runFrame = [&](float mx, float my, float dt) {
        ui.beginFrame(400.0f, 300.0f, mx, my, false, dt);
        holo::button(
            "IdleBtn",
            holo::style()
                .width(120)
                .height(40)
                .background("#202028")
                .transition(0.2f, holo::EaseOut)
                .hover(holo::style().background("#ff6a00")));
        ui.endFrame();
    };

    runFrame(300.0f, 250.0f, 0.016f);
    runFrame(300.0f, 250.0f, 0.016f);
    HOLO_EXPECT(!ui.needsRedraw());

    runFrame(20.0f, 20.0f, 0.016f);
    runFrame(20.0f, 20.0f, 0.016f);
    HOLO_EXPECT(ui.needsRedraw());

    for (int i = 0; i < 20; i++) {
        runFrame(20.0f, 20.0f, 0.05f);
    }
    HOLO_EXPECT(!ui.needsRedraw());

    holo::toastInfo("Notice", "Short toast", 0.2f);
    runFrame(20.0f, 20.0f, 0.05f);
    HOLO_EXPECT(ui.needsRedraw());
    for (int i = 0; i < 6; i++) {
        runFrame(20.0f, 20.0f, 0.05f);
    }
    HOLO_EXPECT(!ui.needsRedraw());
}
