#include "Core/Holo.h"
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
