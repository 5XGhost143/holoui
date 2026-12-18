#include "HoloUI.h"
#include "TestRegistry.h"

#include "../examples/ShopUI.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

HOLO_TEST(DebugSnapshotAndDiffJson_WhenUiRendered_ExportsTreeMetricsAndIncrementalDiff) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.setUiDevMode(true);
    ui.setScaleMode(holo::ScaleMode::ReferenceFit);
    ui.setReferenceResolution(1280.0f, 760.0f);

    float btnW = 140.0f;
    auto renderSample = [&]() {
        ui.beginFrame(2560.0f, 1520.0f, 100.0f, 80.0f, false);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).padding(16));
        holo::button("SaveJsonBtn", holo::style().width(btnW).height(36));
        holo::end();
        ui.endFrame();
    };

    renderSample();
    const std::string snap = ui.exportDebugSnapshotJson();
    HOLO_EXPECT(snap.find("\"schema\":\"holoui.debug.v1\"") != std::string::npos);
    HOLO_EXPECT(snap.find("\"effectiveScale\":2.00") != std::string::npos);
    HOLO_EXPECT(snap.find("\"SaveJsonBtn\"") != std::string::npos);
    HOLO_EXPECT(snap.find("\"tree\":[") != std::string::npos);

    holo::UiDebugSession session;
    const std::string diff1 = ui.exportDebugDiffJson(session);
    HOLO_EXPECT(diff1.find("\"schema\":\"holoui.debug.diff.v1\"") != std::string::npos);
    HOLO_EXPECT(diff1.find("\"SaveJsonBtn\"") != std::string::npos);

    renderSample();
    const std::string diffUnchanged = ui.exportDebugDiffJson(session);
    HOLO_EXPECT(diffUnchanged.find("\"changedCount\":0") != std::string::npos);

    btnW = 200.0f;
    renderSample();
    const std::string diffResized = ui.exportDebugDiffJson(session);
    HOLO_EXPECT(diffResized.find("\"changedCount\":0") == std::string::npos);
    HOLO_EXPECT(diffResized.find("\"SaveJsonBtn\"") != std::string::npos);
}

HOLO_TEST(DebugAnomalies_WhenZeroSizeOrClipped_DetectsExactIssues) {
    holo::Context ui;
    ui.setUiDevMode(true);

    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().width(800).height(600).flex(holo::Column).padding(12));
    holo::button("ZeroHeightBtn", holo::style().width(120).height(0).minHeight(0));
    holo::box(holo::style().width(40).height(24).overflow(holo::Hidden));
    holo::text("LongClippedTextLabelThatOverflowsBox", holo::style().textWrap(false).fontSize(16));
    holo::end();
    holo::end();
    ui.endFrame();

    const std::vector<holo::UiLayoutAnomaly> issues = ui.detectDebugAnomalies();
    bool foundZeroSize = false;
    bool foundClipped = false;
    for (const holo::UiLayoutAnomaly& a : issues) {
        if (a.code == "ZERO_SIZE") {
            foundZeroSize = true;
        }
        if (a.code == "OVERFLOW_CLIPPED") {
            foundClipped = true;
        }
    }
    HOLO_EXPECT(foundZeroSize);
    HOLO_EXPECT(foundClipped);
}

HOLO_TEST(ShopDemoUI_AcrossStandardResolutions_HasZeroLayoutAnomalies) {
    constexpr std::array<std::pair<int, int>, 4> kResolutions = {{
        {1280, 720},
        {1920, 1080},
        {2560, 1440},
        {3840, 2160}
    }};

    for (const auto& res : kResolutions) {
        holo_shop::ShopState state;
        holo_shop::initCatalog(state);
        state.width = res.first;
        state.height = res.second;

        holo::Context ui;
        ui.loadSystemDefaultFont();
        holo_shop::applyBlackOrangeTheme(ui);
        ui.setScaleMode(holo::ScaleMode::ReferenceFit);
        ui.setReferenceResolution(1280.0f, 720.0f);
        ui.setUiDevMode(true);
        state.ui = &ui;

        holo_shop::buildShopUI(ui, state, 1.0f / 60.0f);
        holo_shop::buildShopUI(ui, state, 1.0f / 60.0f);

        const std::vector<holo::UiLayoutAnomaly> anomalies = ui.detectDebugAnomalies();
        HOLO_EXPECT(anomalies.empty());
        HOLO_EXPECT(ui.viewportSize().x >= 1200.0f);
        HOLO_EXPECT(ui.viewportSize().y >= 700.0f);
    }
}

HOLO_TEST(LiveDebuggerOverlay_WhenToggledByF12_RendersCleanlyAndWritesLiveJson) {
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "holo_live_dbg_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);

    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.setUiDevMode(true);
    HOLO_EXPECT(ui.enableLiveDebugger(0, tempDir.string()));

    ui.setKey(holo::Key::F12, true);
    ui.beginFrame(1280.0f, 720.0f, 200.0f, 150.0f, false);
    holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).padding(20));
    holo::button("ActionBtn", holo::style().width(140).height(36));
    holo::devDebuggerOverlay();
    holo::end();
    ui.endFrame();

    HOLO_EXPECT(ui.devToolsState().open);
    HOLO_EXPECT(ui.detectDebugAnomalies().empty());
    HOLO_EXPECT(std::filesystem::exists(tempDir / "snapshot.json"));
    HOLO_EXPECT(std::filesystem::exists(tempDir / "diff.json"));

    std::ifstream ifs(tempDir / "snapshot.json", std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    HOLO_EXPECT(content.find("ActionBtn") != std::string::npos);

    ui.disableLiveDebugger();
    std::filesystem::remove_all(tempDir, ec);
}

HOLO_TEST(ShopTitleBar_WhenControlsClicked_ActivatesSearchCartMinMaxCloseAndDrag) {
    holo_shop::ShopState state;
    holo_shop::initCatalog(state);
    state.width = 1280;
    state.height = 720;

    holo::Context ui;
    ui.loadSystemDefaultFont();
    holo_shop::applyBlackOrangeTheme(ui);
    ui.setScaleMode(holo::ScaleMode::ReferenceFit);
    ui.setReferenceResolution(1280.0f, 720.0f);
    state.ui = &ui;

    bool minCalled = false;
    bool maxCalled = false;
    bool closeCalled = false;
    bool dragCalled = false;
    ui.setWindowCallbacks({
        [&]() { minCalled = true; },
        [&]() { maxCalled = true; },
        [&]() { closeCalled = true; },
        [&]() { dragCalled = true; },
        nullptr,
        nullptr
    });

    auto pump = [&](float mx, float my, bool down) {
        state.mouseX = mx;
        state.mouseY = my;
        state.mouseDown = down;
        holo_shop::buildShopUI(ui, state, 1.0f / 60.0f);
    };

    pump(0.0f, 0.0f, false);

    holo::Rect searchRect;
    holo::Rect cartRect;
    holo::Rect minRect;
    holo::Rect maxRect;
    holo::Rect closeRect;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::TextInput && searchRect.isEmpty()) {
            searchRect = n.borderBox;
        } else if (n.widgetType == holo::Button && n.textContent == "Cart (2)") {
            cartRect = n.borderBox;
        } else if (n.windowHitZone == holo::WindowHitZone::MinimizeButton) {
            minRect = n.borderBox;
        } else if (n.windowHitZone == holo::WindowHitZone::MaximizeButton) {
            maxRect = n.borderBox;
        } else if (n.windowHitZone == holo::WindowHitZone::CloseButton) {
            closeRect = n.borderBox;
        }
    }
    HOLO_EXPECT(!searchRect.isEmpty() && !cartRect.isEmpty());
    HOLO_EXPECT(!minRect.isEmpty() && !maxRect.isEmpty() && !closeRect.isEmpty());

    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if ((n.windowHitZone == holo::WindowHitZone::MinimizeButton ||
                n.windowHitZone == holo::WindowHitZone::MaximizeButton ||
                n.windowHitZone == holo::WindowHitZone::CloseButton) &&
            !n.children.empty()) {
            const holo::LayoutNode& iconNode = ui.layout().node(n.children[0]);
            const float btnCx = n.borderBox.x + n.borderBox.width * 0.5f;
            const float btnCy = n.borderBox.y + n.borderBox.height * 0.5f;
            const float iconCx = iconNode.borderBox.x + iconNode.borderBox.width * 0.5f;
            const float iconCy = iconNode.borderBox.y + iconNode.borderBox.height * 0.5f;
            HOLO_EXPECT(std::fabs(iconCx - btnCx) <= 0.5f);
            HOLO_EXPECT(std::fabs(iconCy - btnCy) <= 0.5f);
        }
    }

    auto clickCenter = [&](const holo::Rect& r) {
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        pump(cx, cy, false);
        pump(cx, cy, true);
        pump(cx, cy, false);
    };

    clickCenter(searchRect);
    ui.addTextInput("OLED");
    pump(0.0f, 0.0f, false);
    HOLO_EXPECT(state.searchQuery == "OLED");

    clickCenter(minRect);
    HOLO_EXPECT(minCalled);

    clickCenter(maxRect);
    HOLO_EXPECT(maxCalled);

    pump(350.0f, 20.0f, true);
    pump(350.0f, 20.0f, false);
    HOLO_EXPECT(dragCalled);

    HOLO_EXPECT(!state.cartOpen);
    clickCenter(cartRect);
    HOLO_EXPECT(state.cartOpen);

    closeCalled = false;
    dragCalled = false;
    const float closeX = closeRect.x + closeRect.width * 0.5f;
    const float closeY = closeRect.y + closeRect.height * 0.5f;
    HOLO_EXPECT(ui.hitTestWindowFrame(closeX, closeY) == holo::WindowHitZone::Client);
    HOLO_EXPECT(ui.hitTestWindowFrame(350.0f, 20.0f) == holo::WindowHitZone::Client);

    clickCenter(closeRect);
    HOLO_EXPECT(!closeCalled);

    state.cartOpen = false;
    pump(0.0f, 0.0f, false);
    HOLO_EXPECT(ui.hitTestWindowFrame(closeX, closeY) == holo::WindowHitZone::CloseButton);

    clickCenter(closeRect);
    HOLO_EXPECT(closeCalled);
}

HOLO_TEST(OverlayOcclusion_WhenCartOrModalCoversCloseButton_BlocksTitleBarHoverClickAndHitTest) {
    holo_shop::ShopState state;
    holo_shop::initCatalog(state);
    state.width = 1280;
    state.height = 720;
    state.cartOpen = true;

    holo::Context ui;
    ui.loadSystemDefaultFont();
    holo_shop::applyBlackOrangeTheme(ui);
    ui.setScaleMode(holo::ScaleMode::ReferenceFit);
    ui.setReferenceResolution(1280.0f, 720.0f);
    state.ui = &ui;

    bool closeCalled = false;
    bool maxCalled = false;
    bool minCalled = false;
    ui.setWindowCallbacks({
        [&]() { minCalled = true; },
        [&]() { maxCalled = true; },
        [&]() { closeCalled = true; },
        nullptr,
        nullptr,
        nullptr
    });

    auto pump = [&](float mx, float my, bool down, float dt = 1.0f / 60.0f) {
        state.mouseX = mx;
        state.mouseY = my;
        state.mouseDown = down;
        holo_shop::buildShopUI(ui, state, dt);
    };

    pump(0.0f, 0.0f, false);
    for (int i = 0; i < 20; i++) {
        pump(0.0f, 0.0f, false);
    }

    holo::Rect closeRect;
    holo::Rect maxRect;
    holo::Rect minRect;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.windowHitZone == holo::WindowHitZone::CloseButton) {
            closeRect = n.borderBox;
        } else if (n.windowHitZone == holo::WindowHitZone::MaximizeButton) {
            maxRect = n.borderBox;
        } else if (n.windowHitZone == holo::WindowHitZone::MinimizeButton) {
            minRect = n.borderBox;
        }
    }
    HOLO_EXPECT(!closeRect.isEmpty() && !maxRect.isEmpty() && !minRect.isEmpty());

    const float closeX = closeRect.x + closeRect.width * 0.5f;
    const float closeY = closeRect.y + closeRect.height * 0.5f;
    pump(closeX, closeY, false);

    bool closeNodeHovered = false;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.windowHitZone == holo::WindowHitZone::CloseButton) {
            closeNodeHovered = n.flags.hovered;
        }
    }
    HOLO_EXPECT(!closeNodeHovered);
    HOLO_EXPECT(ui.hitTestWindowFrame(closeX, closeY) == holo::WindowHitZone::Client);
    HOLO_EXPECT(ui.hitTestWindowFrame(
        maxRect.x + maxRect.width * 0.5f,
        maxRect.y + maxRect.height * 0.5f) == holo::WindowHitZone::Client);
    HOLO_EXPECT(ui.hitTestWindowFrame(
        minRect.x + minRect.width * 0.5f,
        minRect.y + minRect.height * 0.5f) == holo::WindowHitZone::Client);
    HOLO_EXPECT(ui.hitTestWindowFrame(350.0f, 20.0f) == holo::WindowHitZone::Client);

    pump(closeX, closeY, true);
    pump(closeX, closeY, false);
    HOLO_EXPECT(!closeCalled);
    HOLO_EXPECT(!maxCalled);
    HOLO_EXPECT(!minCalled);

    state.cartOpen = false;
    state.detailModalOpen = true;
    state.detailProductId = 1;
    pump(closeX, closeY, false);
    HOLO_EXPECT(ui.hitTestWindowFrame(closeX, closeY) == holo::WindowHitZone::Client);
    pump(closeX, closeY, true);
    pump(closeX, closeY, false);
    HOLO_EXPECT(!closeCalled);
}

HOLO_TEST(DevDebuggerOverlay_WhenCoveringUnderlyingButton_BlocksUnderlyingHoverAndClick) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.setUiDevMode(true);
    ui.devToolsState().open = true;

    bool underlyingClicked = false;
    auto pump = [&](float mx, float my, bool down) {
        ui.beginFrame(1280.0f, 720.0f, mx, my, down, 1.0f / 60.0f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)));
        if (holo::button("BehindDebugger", holo::style()
                .position(holo::Absolute)
                .left(920)
                .top(120)
                .width(240)
                .height(60))) {
            underlyingClicked = true;
        }
        holo::devDebuggerOverlay();
        holo::end();
        ui.endFrame();
    };

    pump(0.0f, 0.0f, false);
    const float testX = 1000.0f;
    const float testY = 145.0f;
    pump(testX, testY, false);
    pump(testX, testY, true);
    pump(testX, testY, false);
    HOLO_EXPECT(!underlyingClicked);
}

HOLO_TEST(UiDebugJson_WhenLongUtf8TextTruncated_RespectsCodepointBoundary) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    std::string longUtf8(60, 'a');
    longUtf8.append("\xC3\xA9");
    longUtf8.append("tail_extra_text");

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false);
    holo::text(longUtf8);
    ui.endFrame();

    const std::string json = holo::UiDebugJson::exportSnapshot(ui);
    const size_t pos = json.find("...\"");
    HOLO_EXPECT(pos != std::string::npos);
    HOLO_EXPECT(static_cast<uint8_t>(json[pos - 1]) != 0xC3u);
}
