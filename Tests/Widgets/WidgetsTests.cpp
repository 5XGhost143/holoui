#include "HoloUI.h"
#include "TestRegistry.h"

#include <string>

namespace {
const holo::LayoutNode* findNodeByText(const holo::LayoutEngine& engine, std::string_view text) {
    for (const holo::LayoutNode& node : engine.nodes()) {
        if (node.textContent == text) {
            return &node;
        }
    }
    return nullptr;
}

const holo::LayoutNode* findFirstNodeOfType(
    const holo::LayoutEngine& engine,
    holo::WidgetType type) {
    for (const holo::LayoutNode& node : engine.nodes()) {
        if (node.widgetType == type) {
            return &node;
        }
    }
    return nullptr;
}
}

HOLO_TEST(ButtonCheckboxAndToggle_WhenClickedByMouse_TriggerAndMutateBoundState) {
    holo::Context ui;
    bool checked = false;
    bool toggled = false;
    int saveClicks = 0;

    auto runGui = [&](float mx, float my, bool down) {
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        holo::window("Settings");
        if (holo::button("Speichern")) {
            saveClicks += 1;
        }
        holo::checkbox("VSync", checked);
        holo::toggle("HDR", toggled);
        holo::end();
        ui.endFrame();
    };

    runGui(0.0f, 0.0f, false);

    const holo::LayoutNode* btnNode = findNodeByText(ui.layout(), "Speichern");
    HOLO_EXPECT(btnNode != nullptr);
    const holo::Vec2 btnCenter(
        btnNode->borderBox.x + btnNode->borderBox.width * 0.5f,
        btnNode->borderBox.y + btnNode->borderBox.height * 0.5f);

    runGui(btnCenter.x, btnCenter.y, true);
    HOLO_EXPECT(saveClicks == 0);
    runGui(btnCenter.x, btnCenter.y, false);
    HOLO_EXPECT(saveClicks == 1);

    const holo::LayoutNode* chkNode = findFirstNodeOfType(ui.layout(), holo::Checkbox);
    HOLO_EXPECT(chkNode != nullptr);
    const holo::Vec2 chkCenter(
        chkNode->borderBox.x + 10.0f,
        chkNode->borderBox.y + chkNode->borderBox.height * 0.5f);

    runGui(chkCenter.x, chkCenter.y, true);
    runGui(chkCenter.x, chkCenter.y, false);
    HOLO_EXPECT(checked);

    const holo::LayoutNode* togNode = findFirstNodeOfType(ui.layout(), holo::Toggle);
    HOLO_EXPECT(togNode != nullptr);
    const holo::Vec2 togCenter(
        togNode->borderBox.x + togNode->borderBox.width * 0.5f,
        togNode->borderBox.y + togNode->borderBox.height * 0.5f);

    runGui(togCenter.x, togCenter.y, true);
    runGui(togCenter.x, togCenter.y, false);
    HOLO_EXPECT(toggled);
}

HOLO_TEST(Slider_WhenDraggedAcrossTrack_UpdatesValueProportionally) {
    holo::Context ui;
    float volume = 0.2f;

    auto runGui = [&](float mx, float my, bool down) {
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        holo::window("Audio");
        holo::slider("Volume", volume, 0.0f, 100.0f);
        holo::end();
        ui.endFrame();
    };

    runGui(0.0f, 0.0f, false);

    const holo::LayoutNode* sliderWrapper = findFirstNodeOfType(ui.layout(), holo::Slider);
    HOLO_EXPECT(sliderWrapper != nullptr);
    HOLO_EXPECT(sliderWrapper->children.size() >= 2);
    const holo::LayoutNode& trackArea = ui.layout().node(sliderWrapper->children.back());
    const float threeQuarterX = trackArea.borderBox.x + trackArea.borderBox.width * 0.75f;
    const float centerY = trackArea.borderBox.y + trackArea.borderBox.height * 0.5f;

    runGui(threeQuarterX, centerY, true);
    HOLO_EXPECT_NEAR(volume, 75.0f, 1.5f);
    runGui(threeQuarterX, centerY, false);
}

HOLO_TEST(KeyboardFocusAndTextInput_WhenTabPressedAndTyped_CyclesFocusEditsUtf8AndHighlightsHasParent) {
    holo::Context ui;
    std::string username = "Max";
    int submitted = 0;

    const auto formContainerStyle = holo::style()
        .padding(12)
        .border(2, "#222222")
        .when(holo::hasFocusedChild, holo::style().borderColor("#4a8cff"));

    auto runGui = [&](float mx, float my, bool down) {
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        holo::box(formContainerStyle);
        holo::textInput("Username", username);
        if (holo::button("Submit")) {
            submitted += 1;
        }
        holo::end();
        ui.endFrame();
    };

    runGui(0.0f, 0.0f, false);
    HOLO_EXPECT(ui.focusedWidget() == 0);

    ui.setKey(holo::Key::Tab, true);
    runGui(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Tab, false);
    HOLO_EXPECT(ui.focusedWidget() != 0);

    const holo::LayoutNode& containerFocused = ui.layout().node(0);
    HOLO_EXPECT(containerFocused.flags.hasFocusedChild);
    HOLO_EXPECT(containerFocused.computed.borderColor == holo::Color::fromHex("#4a8cff"));

    ui.setKey(holo::Key::Backspace, true);
    ui.addTextInput("ja");
    runGui(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Backspace, false);
    HOLO_EXPECT(username == "Maja");

    ui.setKey(holo::Key::Tab, true);
    runGui(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Tab, false);

    ui.setKey(holo::Key::Enter, true);
    runGui(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Enter, false);
    HOLO_EXPECT(submitted == 1);
}

HOLO_TEST(NestedChildStyleAndDisabledButton_WhenDeclaredOnContainer_StylesButtonsAndBlocksDisabledClick) {
    holo::Context ui;
    int clicks = 0;

    const auto cardStyle = holo::style()
        .padding(16)
        .child(holo::Button, holo::style().radius(22));

    auto runGui = [&](float mx, float my, bool down) {
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        holo::box(cardStyle);
        if (holo::button("Locked", holo::Style(), false)) {
            clicks += 1;
        }
        holo::end();
        ui.endFrame();
    };

    runGui(0.0f, 0.0f, false);
    const holo::LayoutNode* btnNode = findFirstNodeOfType(ui.layout(), holo::Button);
    HOLO_EXPECT(btnNode != nullptr);
    HOLO_EXPECT_NEAR(btnNode->computed.radii.topLeft, 22.0f, 0.01f);
    HOLO_EXPECT_NEAR(btnNode->computed.opacity, 0.45f, 0.01f);

    const holo::Vec2 center(
        btnNode->borderBox.x + btnNode->borderBox.width * 0.5f,
        btnNode->borderBox.y + btnNode->borderBox.height * 0.5f);
    runGui(center.x, center.y, true);
    runGui(center.x, center.y, false);
    HOLO_EXPECT(clicks == 0);
}

HOLO_TEST(TextInputAndDisabledSlider_WhenMultibyteEditedOrDisabledDragged_DeletesCodepointAndBlocksDisabledSlider) {
    holo::Context ui;
    std::string textValue = "M\xC3\xA4";
    float lockedVolume = 25.0f;

    auto runGui = [&](float mx, float my, bool down) {
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        holo::window("Editor");
        holo::textInput("Name", textValue);
        holo::slider("LockedVol", lockedVolume, 0.0f, 100.0f, holo::Style(), false);
        holo::end();
        ui.endFrame();
    };

    runGui(0.0f, 0.0f, false);

    ui.setKey(holo::Key::Tab, true);
    runGui(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Tab, false);

    ui.setKey(holo::Key::Backspace, true);
    runGui(0.0f, 0.0f, false);
    ui.setKey(holo::Key::Backspace, false);
    HOLO_EXPECT(textValue == "M");

    ui.setModifiers(false, true, false);
    ui.addTextInput("x");
    runGui(0.0f, 0.0f, false);
    ui.setModifiers(false, false, false);
    HOLO_EXPECT(textValue == "M");

    const holo::LayoutNode* sliderWrapper = findFirstNodeOfType(ui.layout(), holo::Slider);
    HOLO_EXPECT(sliderWrapper != nullptr);
    const holo::LayoutNode& trackArea = ui.layout().node(sliderWrapper->children.back());
    const float dragX = trackArea.borderBox.x + trackArea.borderBox.width * 0.8f;
    const float dragY = trackArea.borderBox.y + trackArea.borderBox.height * 0.5f;

    runGui(dragX, dragY, true);
    runGui(dragX, dragY, false);
    HOLO_EXPECT_NEAR(lockedVolume, 25.0f, 0.001f);
}

HOLO_TEST(Skeleton_WhenRenderedInFrame_CreatesAnimatedPlaceholderBox) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false, 0.35f);
    holo::box(holo::style().width(300).padding(16));
    holo::skeleton(holo::style().width(200).height(24));
    holo::end();
    ui.endFrame();

    const holo::LayoutNode& skel = ui.layout().node(1);
    HOLO_EXPECT_NEAR(skel.borderBox.width, 200.0f, 0.01f);
    HOLO_EXPECT_NEAR(skel.borderBox.height, 24.0f, 0.01f);
    HOLO_EXPECT(skel.computed.background.kind == holo::BrushKind::LinearGradient);
}

HOLO_TEST(TextInputUndoAndSelection_WhenEditedWithClipboardAndUndo_UpdatesBufferCleanly) {
    holo::Context ui;
    std::string clipBuffer;
    ui.setClipboardCallbacks({
        [&]() { return clipBuffer; },
        [&](std::string_view val) { clipBuffer = std::string(val); }
    });

    std::string textVal = "Hello";
    auto runFrame = [&](float mx = 0.0f, float my = 0.0f, bool down = false) {
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        holo::textInput("Input", textVal);
        ui.endFrame();
    };

    runFrame();
    ui.setKey(holo::Key::Tab, true);
    runFrame();
    ui.setKey(holo::Key::Tab, false);

    ui.setModifiers(true, false, false);
    ui.setKey(holo::Key::Left, true);
    runFrame();
    ui.setKey(holo::Key::Left, false);
    ui.setKey(holo::Key::Left, true);
    runFrame();
    ui.setKey(holo::Key::Left, false);
    ui.setModifiers(false, false, false);

    ui.setModifiers(false, true, false);
    ui.setKey(holo::Key::C, true);
    runFrame();
    ui.setKey(holo::Key::C, false);
    HOLO_EXPECT(clipBuffer == "lo");

    ui.setKey(holo::Key::Backspace, false);
    ui.setModifiers(false, false, false);
    ui.setKey(holo::Key::Backspace, true);
    runFrame();
    ui.setKey(holo::Key::Backspace, false);
    HOLO_EXPECT(textVal == "Hel");

    ui.setModifiers(false, true, false);
    ui.setKey(holo::Key::Z, true);
    runFrame();
    ui.setKey(holo::Key::Z, false);
    HOLO_EXPECT(textVal == "Hello");

    ui.setKey(holo::Key::Y, true);
    runFrame();
    ui.setKey(holo::Key::Y, false);
    ui.setModifiers(false, false, false);
    HOLO_EXPECT(textVal == "Hel");
}

HOLO_TEST(VirtualListModalTabsAndWidgets_WhenRenderedAndClosed_WorkAsExpected) {
    holo::Context ui;
    bool modalOpen = true;
    int activeTab = 0;
    int selectedRadio = 1;
    float numValue = 10.0f;
    size_t renderedCount = 0;
    std::vector<holo::TableColumn> cols{
        {"Name", 150.0f, true, true},
        {"Score", 100.0f, true, true}
    };
    holo::TableState tableState;

    ui.pushToast("Saved", "Changes applied", holo::ToastVariant::Success, 0.5f);

    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false, 0.1f);
    const std::vector<std::string_view> tabNames{"General", "Advanced"};
    holo::tabs("settingsTabs", activeTab, tabNames);
    holo::radio("Opt A", selectedRadio, 0);
    holo::radio("Opt B", selectedRadio, 1);
    holo::numberInput("Amount", numValue, 0.0f, 100.0f, 2.0f);
    holo::progressBar(0.65f);
    holo::badge("Active", holo::BadgeVariant::Success);
    holo::spinner(20.0f);

    holo::beginTable("users", cols, tableState);
    holo::beginTableRow();
    holo::tableCell("Alice", 150.0f);
    holo::tableCell("99", 100.0f);
    holo::endTableRow();
    holo::endTable();

    holo::virtualList("bigList", 100000, 32.0f, [&](size_t idx) {
        renderedCount += 1;
        holo::text(idx == 0 ? "Row 0" : "Row");
    }, holo::style().height(200));

    if (holo::beginModal("Confirm", modalOpen)) {
        holo::text("Are you sure?");
        holo::endModal();
    }
    ui.endFrame();

    HOLO_EXPECT(renderedCount > 0 && renderedCount < 25);
    HOLO_EXPECT(ui.activeToasts().size() == 1);
    HOLO_EXPECT(modalOpen);

    ui.setKey(holo::Key::Escape, true);
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false, 0.6f);
    if (holo::beginModal("Confirm", modalOpen)) {
        holo::text("Are you sure?");
        holo::endModal();
    }
    ui.endFrame();
    ui.setKey(holo::Key::Escape, false);

    HOLO_EXPECT(!modalOpen);
    HOLO_EXPECT(ui.activeToasts().empty());
}

HOLO_TEST(TextInput_WhenUserSelectDisabled_BlocksSelectionShortcuts) {
    holo::Context ui;
    std::string clipStore = "keep-me";
    ui.setClipboardCallbacks({
        [&]() { return clipStore; },
        [&](std::string_view val) { clipStore = std::string(val); }
    });
    std::string textVal = "SecretText";

    auto runFrame = [&](bool mouseDown) {
        ui.beginFrame(500.0f, 200.0f, 40.0f, 18.0f, mouseDown, 0.016f);
        holo::textInput("Field", textVal, holo::style().width(200).height(36).userSelect(false));
        ui.endFrame();
    };

    runFrame(true);
    runFrame(false);
    ui.setModifiers(false, true, false);
    ui.setKey(holo::Key::A, true);
    runFrame(false);
    ui.setKey(holo::Key::A, false);
    ui.setKey(holo::Key::C, true);
    runFrame(false);
    ui.setKey(holo::Key::C, false);
    ui.setModifiers(false, false, false);

    HOLO_EXPECT(clipStore == "keep-me");
}

HOLO_TEST(RichTextTreeViewSelectableTextAndIme_WhenExercised_WorkEndToEnd) {
    holo::Context ui;
    std::string clipStore;
    ui.setClipboardCallbacks({
        [&]() { return clipStore; },
        [&](std::string_view val) { clipStore = std::string(val); }
    });

    holo::TreeViewState treeState;
    const holo::Style treeContainer = holo::style().width(300).flex(holo::Column);
    ui.beginFrame(800.0f, 600.0f, 16.0f, 14.0f, false);
    holo::box(treeContainer);
    holo::beginTreeNode("RootFolder", treeState, true);
    holo::beginTreeNode("ChildFile", treeState, false);
    holo::endTreeNode();
    holo::endTreeNode();
    holo::end();
    ui.endFrame();

    ui.beginFrame(800.0f, 600.0f, 16.0f, 14.0f, true);
    holo::box(treeContainer);
    holo::beginTreeNode("RootFolder", treeState, true);
    holo::endTreeNode();
    holo::end();
    ui.endFrame();

    ui.beginFrame(800.0f, 600.0f, 16.0f, 14.0f, false);
    holo::box(treeContainer);
    const auto rClick = holo::beginTreeNode("RootFolder", treeState, true);
    holo::endTreeNode();
    holo::end();
    ui.endFrame();
    HOLO_EXPECT(!rClick.expanded);

    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::beginRichText(holo::style().width(240).fontSize(15.0f));
    holo::textSpan("File ");
    holo::textSpan("main.cpp", holo::style().fontWeight(700).textDecoration(holo::Underline));
    holo::textSpan(" missing.");
    holo::endRichText();
    ui.endFrame();
    HOLO_EXPECT(ui.layout().node(0).richSpans.size() == 3u);
    HOLO_EXPECT(ui.layout().node(0).borderBox.height > 10.0f);

    ui.beginFrame(800.0f, 600.0f, 10.0f, 10.0f, false);
    holo::text("CopyThisLabel", holo::style().userSelect(true));
    ui.endFrame();
    ui.beginFrame(800.0f, 600.0f, 10.0f, 10.0f, true);
    holo::text("CopyThisLabel", holo::style().userSelect(true));
    ui.endFrame();
    ui.setModifiers(false, true, false);
    ui.setKey(holo::Key::A, true);
    ui.beginFrame(800.0f, 600.0f, 10.0f, 10.0f, false);
    holo::text("CopyThisLabel", holo::style().userSelect(true));
    ui.endFrame();
    ui.setKey(holo::Key::A, false);
    ui.setKey(holo::Key::C, true);
    ui.beginFrame(800.0f, 600.0f, 10.0f, 10.0f, false);
    holo::text("CopyThisLabel", holo::style().userSelect(true));
    ui.endFrame();
    ui.setKey(holo::Key::C, false);
    ui.setModifiers(false, false, false);
    HOLO_EXPECT(clipStore == "CopyThisLabel");

    std::string imeInput = "Hello ";
    ui.beginFrame(800.0f, 600.0f, 180.0f, 18.0f, false);
    holo::textInput("IME", imeInput, holo::style().width(200).height(34));
    ui.endFrame();
    ui.beginFrame(800.0f, 600.0f, 180.0f, 18.0f, true);
    holo::textInput("IME", imeInput, holo::style().width(200).height(34));
    ui.endFrame();
    ui.setCompositionText("nihon", 5);
    ui.beginFrame(800.0f, 600.0f, 180.0f, 18.0f, false);
    holo::textInput("IME", imeInput, holo::style().width(200).height(34));
    ui.endFrame();
    HOLO_EXPECT(ui.layout().node(0).hasImeComposition);
    HOLO_EXPECT(ui.layout().node(0).textContent == "Hello nihon");
    ui.setCompositionText("");
}

HOLO_TEST(MenuBarDockspaceVirtualTableAndQoL_WhenExercised_WorkEndToEnd) {
    holo::Context ui;
    bool checkFlag = false;
    bool fileOpened = false;

    for (int f = 0; f < 4; f++) {
        const float mx = f == 0 ? 0.0f : (f <= 2 ? 25.0f : 40.0f);
        const float my = f == 0 ? 0.0f : (f <= 2 ? 15.0f : 45.0f);
        const bool down = (f == 1);
        ui.beginFrame(800.0f, 600.0f, mx, my, down);
        if (holo::beginMenuBar()) {
            if (holo::beginMenu("File")) {
                if (holo::menuItem("Open", "Ctrl+O")) {
                    fileOpened = true;
                }
                holo::menuSeparator();
                holo::menuItem("Snap Grid", "", &checkFlag);
                if (holo::beginSubMenu("Recent")) {
                    holo::menuItem("scene.holo");
                    holo::endSubMenu();
                }
                holo::endMenu();
            }
            holo::endMenuBar();
        }
        ui.endFrame();
    }
    HOLO_EXPECT(ui.drawList().commands().size() > 0u);
    (void)fileOpened;

    holo::DockspaceState dock;
    const int rootIdx = dock.addPanelToRoot("Assets", "Assets");
    dock.splitNode(rootIdx, false, 0.3f, "Inspector", "Inspector", true);
    const std::string savedDock = dock.serializeLayout();
    HOLO_EXPECT(!savedDock.empty());
    holo::DockspaceState restored;
    HOLO_EXPECT(restored.deserializeLayout(savedDock));
    HOLO_EXPECT(restored.nodes.size() == dock.nodes.size());

    bool drewAssets = false;
    bool drewInspector = false;
    for (int f = 0; f < 2; f++) {
        ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
        holo::beginDockspace("MainDock", dock, holo::style().width(800).height(400));
        if (holo::beginDockPanel("Assets", "Assets")) {
            holo::text("Asset List");
            drewAssets = true;
        }
        holo::endDockPanel();
        if (holo::beginDockPanel("Inspector", "Inspector")) {
            holo::text("Props");
            drewInspector = true;
        }
        holo::endDockPanel();
        holo::endDockspace();
        ui.endFrame();
    }
    HOLO_EXPECT(drewAssets);
    HOLO_EXPECT(drewInspector);

    holo::TableState tableState;
    const std::vector<holo::TableColumn> cols = {
        {"Name", 160.0f, true, true},
        {"Type", 120.0f, false, true}
    };
    size_t renderedRows = 0;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::virtualTable(
        "VT",
        cols,
        tableState,
        5000u,
        28.0f,
        [&](size_t idx, bool) {
            renderedRows += 1;
            holo::tableCell(std::to_string(idx), 160.0f);
            holo::tableCell("Asset", 120.0f);
        },
        holo::style().width(400).height(240));
    ui.endFrame();
    HOLO_EXPECT(renderedRows > 0u);
    HOLO_EXPECT(renderedRows < 50u);

    tableState.selectRow(10, false, false);
    tableState.selectRow(12, false, true);
    HOLO_EXPECT(tableState.isRowSelected(10));
    HOLO_EXPECT(tableState.isRowSelected(11));
    HOLO_EXPECT(tableState.isRowSelected(12));

    bool disabledPressed = false;
    ui.beginFrame(800.0f, 600.0f, 20.0f, 16.0f, false);
    holo::pushDisabled(true);
    if (holo::button("BlockedBtn", holo::style().width(100).height(32))) {
        disabledPressed = true;
    }
    holo::popDisabled();
    ui.endFrame();
    HOLO_EXPECT(ui.layout().node(0).flags.disabled);
    HOLO_EXPECT(!disabledPressed);

    std::string areaText = "LineOne\nLineTwo\nLineThree";
    ui.beginFrame(800.0f, 600.0f, 20.0f, 20.0f, false);
    holo::textArea("Multi", areaText, holo::style().width(240).height(100));
    ui.endFrame();
    ui.beginFrame(800.0f, 600.0f, 20.0f, 20.0f, true);
    holo::textArea("Multi", areaText, holo::style().width(240).height(100));
    ui.endFrame();
    ui.setKey(holo::Key::Down, true);
    ui.beginFrame(800.0f, 600.0f, 20.0f, 20.0f, false);
    holo::textArea("Multi", areaText, holo::style().width(240).height(100));
    ui.endFrame();
    ui.setKey(holo::Key::Down, false);
    HOLO_EXPECT(ui.layout().node(0).hasExplicitCaretY);

    holo::Vec2 v2(1.0f, 2.0f);
    float vx = 1.0f;
    float vy = 2.0f;
    float vz = 3.0f;
    int year = 2026;
    int month = 12;
    int day = 18;
    int crumb = -1;
    int page = 2;
    const std::vector<std::string_view> crumbItems = {"Root", "Assets", "Textures"};
    const std::vector<std::string_view> steps = {"Init", "Build", "Done"};
    bool linkClicked = false;
    for (int f = 0; f < 3; f++) {
        ui.beginFrame(800.0f, 600.0f, 20.0f, 10.0f, f == 1);
        holo::beginRichText(holo::style().width(300));
        holo::textSpan("See ");
        if (holo::textLink("Docs")) {
            linkClicked = true;
        }
        holo::endRichText();
        holo::vec2Input("Pos2", v2);
        holo::vec3Input("Pos3", vx, vy, vz);
        holo::breadcrumbs(crumbItems, crumb);
        holo::pagination("Pg", page, 5);
        (void)holo::stepper("St", steps, 1);
        (void)holo::calendar("Cal", year, month, day);
        ui.endFrame();
    }
    (void)linkClicked;
    HOLO_EXPECT(ui.drawList().commands().size() > 0u);
}

HOLO_TEST(Toast_WhenCloseButtonClicked_DismissesImmediately) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.pushToast("Saved", "Changes applied", holo::ToastVariant::Success, 4.0f);

    ui.beginFrame(1280.0f, 720.0f, 0.0f, 0.0f, false, 0.016f);
    holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)));
    holo::end();
    ui.endFrame();

    HOLO_EXPECT(ui.activeToasts().size() == 1);
    holo::Rect closeRect;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button &&
            n.overlay == holo::NodeVisualOverlay::Icon &&
            n.iconKind == holo::IconKind::Close) {
            closeRect = n.borderBox;
        }
    }
    HOLO_EXPECT(!closeRect.isEmpty());

    const float cx = closeRect.x + closeRect.width * 0.5f;
    const float cy = closeRect.y + closeRect.height * 0.5f;
    for (int f = 0; f < 3; f++) {
        ui.beginFrame(1280.0f, 720.0f, cx, cy, f == 1, 0.016f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)));
        holo::end();
        ui.endFrame();
    }

    HOLO_EXPECT(ui.activeToasts().empty());
}

HOLO_TEST(ScrollArea_DrawsVisibleScrollbarAtViewportRightEdgeAboveChildren) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    ui.beginFrame(800.0f, 400.0f, 0.0f, 0.0f, false, 0.016f);
    holo::scrollArea(holo::style().width(400).height(200).scrollbarWidth(10.0f));
    for (int i = 0; i < 20; i++) {
        holo::box(holo::style()
            .width(holo::percent(100))
            .height(40)
            .background(holo::Color::fromHex("#ff6a00")));
        holo::end();
    }
    holo::end();
    ui.endFrame();

    size_t lastChildQuadIdx = 0;
    size_t thumbQuadIdx = 0;
    bool foundThumb = false;
    const auto verts = ui.drawList().vertices();
    for (size_t i = 0; i + 3 < verts.size(); i += 4) {
        const holo::DrawVertex& v0 = verts[i];
        const float w = v0.rectHalfSize.x * 2.0f;
        const float h = v0.rectHalfSize.y * 2.0f;
        const uint32_t alpha = (v0.primaryColor >> 24) & 0xFFu;
        if (w >= 390.0f && h >= 38.0f && h <= 42.0f) {
            lastChildQuadIdx = i;
        }
        if (w >= 9.0f &&
            w <= 11.0f &&
            v0.position.x >= 385.0f &&
            h >= 28.0f &&
            h < 180.0f &&
            alpha >= 120u) {
            thumbQuadIdx = i;
            foundThumb = true;
        }
    }
    HOLO_EXPECT(foundThumb);
    HOLO_EXPECT(thumbQuadIdx > lastChildQuadIdx);
}

HOLO_TEST(SelectDropdown_WhenMouseWheelUsedInsideMenu_ScrollsOrBouncesWithoutSelecting) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    static constexpr std::string_view kSortModes[] = {
        "Featured", "Price: Low to High", "Price: High to Low", "Top Rated"
    };
    int sortMode = 0;
    uint64_t bgScrollKey = 0;

    auto pump = [&](float mx, float my, bool down, float wheelY = 0.0f) {
        if (wheelY != 0.0f) {
            ui.addScroll(0.0f, wheelY);
        }
        ui.beginFrame(800.0f, 600.0f, mx, my, down, 0.016f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).flex(holo::Column));
        holo::select("Sort", sortMode, kSortModes, holo::style().width(180).height(32));
        holo::scrollArea(holo::style().width(holo::percent(100)).grow(1.0f));
        bgScrollKey = ui.layout().nodes().back().stableKey;
        for (int i = 0; i < 30; i++) {
            holo::box(holo::style().width(holo::percent(100)).height(48));
            holo::end();
        }
        holo::end();
        holo::end();
        ui.endFrame();
    };

    pump(0.0f, 0.0f, false);
    holo::Rect triggerRect;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button) {
            triggerRect = n.borderBox;
            break;
        }
    }
    HOLO_EXPECT(!triggerRect.isEmpty());

    const float tx = triggerRect.x + triggerRect.width * 0.5f;
    const float ty = triggerRect.y + triggerRect.height * 0.5f;
    pump(tx, ty, false);
    pump(tx, ty, true);
    pump(tx, ty, false);

    holo::Rect menuRect;
    float baseBounce = 0.0f;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Box &&
            n.computed.rare->overflow == holo::OverflowMode::Scroll) {
            menuRect = n.borderBox;
        }
        if (n.widgetType == holo::WidgetType::Box &&
            !n.children.empty() &&
            n.computed.translate.y != 0.0f) {
            baseBounce = n.computed.translate.y;
        }
    }
    HOLO_EXPECT(!menuRect.isEmpty());
    HOLO_EXPECT(baseBounce == 0.0f);

    const float mx = menuRect.x + menuRect.width * 0.5f;
    const float my = menuRect.y + menuRect.height * 0.5f;
    pump(mx, my, false, -1.0f);
    HOLO_EXPECT(sortMode == 0);
    float downBounce = 0.0f;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Box &&
            !n.children.empty() &&
            n.computed.translate.y < -0.5f) {
            downBounce = n.computed.translate.y;
        }
    }
    HOLO_EXPECT(downBounce < -1.0f);

    pump(mx, my, false, 1.0f);
    pump(mx, my, false, 1.0f);
    HOLO_EXPECT(sortMode == 0);
    HOLO_EXPECT(ui.scrollOffsetFor(bgScrollKey).y == 0.0f);
}

HOLO_TEST(DockspaceAndSplitPane_DragDropSplitsAndDividerResizes) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    holo::DockspaceState dock;
    dock.addPanelToRoot("Scene", "Scene");
    dock.addPanelToRoot("Inspector", "Inspector");

    auto pumpDock = [&](float mx, float my, bool down) {
        ui.beginFrame(800.0f, 400.0f, mx, my, down, 0.016f);
        holo::beginDockspace("Dock", dock);
        if (holo::beginDockPanel("Scene", "Scene")) {
            holo::text("Scene view");
            holo::endDockPanel();
        }
        if (holo::beginDockPanel("Inspector", "Inspector")) {
            holo::text("Inspector view");
            holo::endDockPanel();
        }
        holo::endDockspace();
        ui.endFrame();
    };

    pumpDock(0.0f, 0.0f, false);
    holo::Rect inspTab;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button && !n.children.empty()) {
            const holo::LayoutNode& lbl = ui.layout().node(n.children[0]);
            if (lbl.textContent == "Inspector") {
                inspTab = n.borderBox;
            }
        }
    }
    HOLO_EXPECT(!inspTab.isEmpty());

    pumpDock(inspTab.x + inspTab.width * 0.5f, inspTab.y + inspTab.height * 0.5f, true);
    pumpDock(760.0f, 200.0f, true);
    pumpDock(760.0f, 200.0f, false);
    HOLO_EXPECT(dock.nodes.size() >= 3u);
    HOLO_EXPECT(dock.nodes[static_cast<size_t>(dock.rootIndex)].isSplit);

    float splitRatio = 0.5f;
    auto pumpSplit = [&](float mx, float my, bool down) {
        ui.beginFrame(400.0f, 200.0f, mx, my, down, 0.016f);
        holo::beginSplitPane("Sp", splitRatio, false, holo::style().width(400).height(200));
        holo::text("Left");
        holo::splitPaneNext();
        holo::text("Right");
        holo::endSplitPane();
        ui.endFrame();
    };
    pumpSplit(0.0f, 0.0f, false);
    pumpSplit(202.0f, 50.0f, true);
    pumpSplit(282.0f, 50.0f, true);
    pumpSplit(282.0f, 50.0f, false);
    HOLO_EXPECT(splitRatio > 0.6f);
}

HOLO_TEST(PasswordChipTableVirtualListAndTextArea_HandleChildInputsAndScroll) {
    holo::Context ui;
    ui.loadSystemDefaultFont();

    std::string pwd = "SuperSecretPassword1234567890";
    bool chipClicked = false;
    bool chipRemoved = false;
    holo::TableState tbl;
    static constexpr holo::TableColumn kCols[] = {
        {"ColA", 120.0f, true, true},
        {"ColB", 120.0f, false, false}
    };
    std::string areaVal = "abc\ndef";
    size_t minRendered = 9999u;
    size_t maxRendered = 0u;

    auto pump = [&](float mx, float my, bool down, float wheelY = 0.0f) {
        if (wheelY != 0.0f) {
            ui.addScroll(0.0f, wheelY);
        }
        ui.beginFrame(800.0f, 700.0f, mx, my, down, 0.016f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)).flex(holo::Column).gap(8));
        holo::passwordInput("Pwd", pwd, holo::style().width(140).height(36));
        if (holo::chip("Tag", chipRemoved)) {
            chipClicked = true;
        }
        holo::beginTable("Tbl", kCols, tbl, holo::style().width(300).height(80));
        holo::endTable();
        holo::textArea("Notes", areaVal, holo::style().width(200).height(80));
        minRendered = 9999u;
        maxRendered = 0u;
        holo::virtualList("VList", 100, 30.0f, [&](size_t idx) {
            minRendered = std::min(minRendered, idx);
            maxRendered = std::max(maxRendered, idx);
            holo::box(holo::style().width(holo::percent(100)).height(30));
            holo::end();
        }, holo::style().width(200).height(150));
        holo::end();
        ui.endFrame();
    };

    pump(0.0f, 0.0f, false);
    holo::Rect eyeRect;
    holo::Rect chipCloseRect;
    holo::Rect resizeRect;
    holo::Rect areaRect;
    holo::Rect vlistRect;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button &&
            n.overlay == holo::NodeVisualOverlay::Icon &&
            n.iconKind == holo::IconKind::Eye) {
            eyeRect = n.borderBox;
        } else if (n.widgetType == holo::WidgetType::Button &&
            !n.children.empty() &&
            ui.layout().node(n.children[0]).iconKind == holo::IconKind::Close &&
            n.borderBox.width <= 20.0f) {
            chipCloseRect = n.borderBox;
        } else if (n.widgetType == holo::WidgetType::Box && n.borderBox.width == 6.0f &&
            n.borderBox.height == 18.0f) {
            resizeRect = n.borderBox;
        } else if (n.widgetType == holo::TextInput && n.textContent == areaVal) {
            areaRect = n.borderBox;
        } else if (n.widgetType == holo::ScrollArea && n.borderBox.height > 140.0f) {
            vlistRect = n.borderBox;
        }
    }
    HOLO_EXPECT(!eyeRect.isEmpty() && !chipCloseRect.isEmpty());
    HOLO_EXPECT(!resizeRect.isEmpty() && !areaRect.isEmpty() && !vlistRect.isEmpty());

    auto click = [&](const holo::Rect& r) {
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        pump(cx, cy, false);
        pump(cx, cy, true);
        pump(cx, cy, false);
    };

    click(eyeRect);
    bool revealed = false;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::TextInput && n.textContent == pwd) {
            revealed = true;
        }
    }
    HOLO_EXPECT(revealed);

    click(holo::Rect(eyeRect.x - 40.0f, eyeRect.y, 10.0f, eyeRect.height));
    ui.setKey(holo::Key::End, true);
    pump(0.0f, 0.0f, false);
    ui.setKey(holo::Key::End, false);
    bool scrolledHorizontally = false;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::TextInput && n.textContent == pwd && n.scrollOffset.x > 0.0f) {
            scrolledHorizontally = true;
        }
    }
    HOLO_EXPECT(scrolledHorizontally);

    click(chipCloseRect);
    HOLO_EXPECT(chipRemoved);
    HOLO_EXPECT(!chipClicked);

    pump(resizeRect.x + 3.0f, resizeRect.y + 9.0f, true);
    pump(resizeRect.x + 43.0f, resizeRect.y + 9.0f, true);
    pump(resizeRect.x + 43.0f, resizeRect.y + 9.0f, false);
    HOLO_EXPECT_NEAR(tbl.columnWidths[0], 160.0f, 1.0f);
    HOLO_EXPECT(tbl.sortColumn == -1);

    pump(areaRect.x + 5.0f, areaRect.y + 10.0f, false);
    pump(areaRect.x + 5.0f, areaRect.y + 10.0f, true);
    pump(areaRect.x + 5.0f, areaRect.y + 10.0f, false);
    ui.addTextInput("X");
    pump(0.0f, 0.0f, false);
    HOLO_EXPECT(areaVal.find("X") != std::string::npos);
    HOLO_EXPECT(areaVal != "abc\ndefX");

    for (int s = 0; s < 15; s++) {
        pump(vlistRect.x + 20.0f, vlistRect.y + 20.0f, false, -5.0f);
    }
    HOLO_EXPECT(minRendered > 10u);
}

HOLO_TEST(ModalChildSelectContextSubMenuAndCombobox_WorkWithoutPrematureClose) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    bool modalOpen = true;
    int selectedIdx = 0;
    int comboIdx = 0;
    std::string comboFilter = "Ch";
    static constexpr std::string_view kOpts[] = {"Alpha", "Beta", "Gamma", "Delta"};
    static constexpr std::string_view kCombo[] = {"Apple", "Banana", "Cherry"};
    bool subItemClicked = false;

    auto pump = [&](float mx, float my, bool leftDown, bool rightDown) {
        ui.setMouseButton(holo::MouseButton::Right, rightDown);
        ui.beginFrame(800.0f, 600.0f, mx, my, leftDown, 0.016f);
        holo::box(holo::style().width(holo::percent(100)).height(holo::percent(100)));
        holo::box(holo::style().width(200).height(80));
        holo::end();
        if (holo::beginContextMenu("Ctx")) {
            if (holo::beginSubMenu("More")) {
                if (holo::menuItem("Action")) {
                    subItemClicked = true;
                }
                holo::endSubMenu();
            }
            holo::endContextMenu();
        }
        if (modalOpen && holo::beginModal("M", modalOpen, holo::style().width(260).height(120))) {
            holo::select("Pick", selectedIdx, kOpts, holo::style().width(180));
            holo::endModal();
        }
        holo::combobox("Fruit", comboIdx, kCombo, comboFilter, holo::style().width(180));
        holo::end();
        ui.endFrame();
    };

    pump(0.0f, 0.0f, false, false);
    holo::Rect selectTrigger;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button && !n.children.empty() &&
            ui.layout().node(n.children[0]).textContent == "Alpha") {
            selectTrigger = n.borderBox;
        }
    }
    HOLO_EXPECT(!selectTrigger.isEmpty());
    pump(selectTrigger.x + 20.0f, selectTrigger.y + 10.0f, false, false);
    pump(selectTrigger.x + 20.0f, selectTrigger.y + 10.0f, true, false);
    pump(selectTrigger.x + 20.0f, selectTrigger.y + 10.0f, false, false);

    holo::Rect deltaBtn;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button && !n.children.empty() &&
            ui.layout().node(n.children[0]).textContent == "Delta") {
            deltaBtn = n.borderBox;
        }
    }
    HOLO_EXPECT(!deltaBtn.isEmpty());
    pump(deltaBtn.x + 20.0f, deltaBtn.y + 10.0f, false, false);
    pump(deltaBtn.x + 20.0f, deltaBtn.y + 10.0f, true, false);
    pump(deltaBtn.x + 20.0f, deltaBtn.y + 10.0f, false, false);
    HOLO_EXPECT(selectedIdx == 3);
    HOLO_EXPECT(modalOpen);

    modalOpen = false;
    pump(0.0f, 0.0f, false, false);
    pump(40.0f, 40.0f, false, true);
    pump(40.0f, 40.0f, false, false);

    holo::Rect moreBtn;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button && !n.children.empty() &&
            ui.layout().node(n.children[0]).textContent == "More") {
            moreBtn = n.borderBox;
        }
    }
    HOLO_EXPECT(!moreBtn.isEmpty());
    pump(moreBtn.x + 20.0f, moreBtn.y + 10.0f, false, false);
    pump(moreBtn.x + 20.0f, moreBtn.y + 10.0f, false, false);

    holo::Rect actionBtn;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::WidgetType::Button && !n.children.empty()) {
            const holo::LayoutNode& rowBox = ui.layout().node(n.children[0]);
            if (!rowBox.children.empty() && ui.layout().node(rowBox.children[0]).textContent == "Action") {
                actionBtn = n.borderBox;
            }
        }
    }
    HOLO_EXPECT(!actionBtn.isEmpty());
    pump(actionBtn.x + 20.0f, actionBtn.y + 10.0f, true, false);
    pump(actionBtn.x + 20.0f, actionBtn.y + 10.0f, false, false);
    HOLO_EXPECT(subItemClicked);
}

HOLO_TEST(Button_WithExplicitHeightAndZeroVerticalPadding_CentersTextVertically) {
    auto measureGlyphYRange = [](holo::AlignMode alignMode, bool useDefaultAlign) {
        holo::Context ui;
        ui.beginFrame(400.0f, 200.0f, 0.0f, 0.0f, false);
        holo::Style btnStyle = holo::style().width(160).height(48).padding(0, 18);
        if (!useDefaultAlign) {
            btnStyle = btnStyle.align(alignMode);
        }
        holo::button("Play", btnStyle);
        ui.endFrame();

        float minY = 100000.0f;
        float maxY = -100000.0f;
        const auto& verts = ui.drawList().vertices();
        const auto& indices = ui.drawList().indices();
        for (const holo::DrawCommand& cmd : ui.drawList().commands()) {
            if (cmd.textureId != holo::kFontAtlasTexture) {
                continue;
            }
            for (uint32_t i = 0; i < cmd.indexCount; i++) {
                const uint32_t idx = indices[static_cast<size_t>(cmd.indexOffset + i)];
                const float y = verts[static_cast<size_t>(cmd.vertexOffset + idx)].position.y;
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
        HOLO_EXPECT(maxY > minY);
        return std::pair<float, float>(minY, maxY);
    };

    const auto topRange = measureGlyphYRange(holo::AlignMode::Start, false);
    const auto centerRange = measureGlyphYRange(holo::AlignMode::Center, true);
    const auto endRange = measureGlyphYRange(holo::AlignMode::End, false);

    HOLO_EXPECT(centerRange.first > topRange.first + 5.0f);
    HOLO_EXPECT(endRange.first > centerRange.first + 5.0f);

    const float centerMid = (centerRange.first + centerRange.second) * 0.5f;
    HOLO_EXPECT(centerMid > 18.0f && centerMid < 30.0f);
}

HOLO_TEST(TextInput_WithExplicitHeight_CentersSingleLineTextVertically) {
    auto measureFirstGlyphY = [](holo::AlignMode alignMode) {
        holo::Context ui;
        std::string value = "Hello";
        ui.beginFrame(400.0f, 200.0f, 0.0f, 0.0f, false);
        holo::textInput(
            "Hint",
            value,
            holo::style().width(200).height(52).padding(0, 12).align(alignMode));
        ui.endFrame();

        float minY = 100000.0f;
        const auto& verts = ui.drawList().vertices();
        const auto& indices = ui.drawList().indices();
        for (const holo::DrawCommand& cmd : ui.drawList().commands()) {
            if (cmd.textureId != holo::kFontAtlasTexture) {
                continue;
            }
            for (uint32_t i = 0; i < cmd.indexCount; i++) {
                const uint32_t idx = indices[static_cast<size_t>(cmd.indexOffset + i)];
                const float y = verts[static_cast<size_t>(cmd.vertexOffset + idx)].position.y;
                minY = std::min(minY, y);
            }
        }
        return minY;
    };

    const float topY = measureFirstGlyphY(holo::AlignMode::Start);
    const float defaultY = measureFirstGlyphY(holo::AlignMode::Stretch);
    HOLO_EXPECT(defaultY > topY + 6.0f);
}
