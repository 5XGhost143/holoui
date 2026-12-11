#include "Input/InputState.h"
#include "TestRegistry.h"

HOLO_TEST(BeginFrame_WhenMouseTransitions_TracksPressedHeldAndReleased) {
    holo::InputState input;

    input.beginFrame(100.0f, 50.0f, false);
    HOLO_EXPECT(!input.isMouseDown());
    HOLO_EXPECT(!input.wasMousePressed());
    HOLO_EXPECT(input.mouseDelta() == holo::Vec2(0.0f, 0.0f));

    input.beginFrame(120.0f, 65.0f, true);
    HOLO_EXPECT(input.isMouseDown());
    HOLO_EXPECT(input.wasMousePressed());
    HOLO_EXPECT(!input.wasMouseReleased());
    HOLO_EXPECT(input.mouseDelta() == holo::Vec2(20.0f, 15.0f));

    input.beginFrame(120.0f, 65.0f, true);
    HOLO_EXPECT(input.isMouseDown());
    HOLO_EXPECT(!input.wasMousePressed());

    input.beginFrame(125.0f, 70.0f, false);
    HOLO_EXPECT(!input.isMouseDown());
    HOLO_EXPECT(input.wasMouseReleased());
}

HOLO_TEST(BeginFrame_WhenScrollAndTextQueued_ExposesForOneFrameOnly) {
    holo::InputState input;
    input.addScrollDelta(0.0f, -3.0f);
    input.addTextInput("Hallo");
    input.setKeyDown(holo::Key::Tab, true);

    input.beginFrame(0.0f, 0.0f, false);
    HOLO_EXPECT(input.scrollDelta() == holo::Vec2(0.0f, -3.0f));
    HOLO_EXPECT(input.textInput() == "Hallo");
    HOLO_EXPECT(input.wasKeyPressed(holo::Key::Tab));

    input.beginFrame(0.0f, 0.0f, false);
    HOLO_EXPECT(input.scrollDelta() == holo::Vec2(0.0f, 0.0f));
    HOLO_EXPECT(input.textInput().empty());
    HOLO_EXPECT(input.isKeyDown(holo::Key::Tab));
    HOLO_EXPECT(!input.wasKeyPressed(holo::Key::Tab));
}

HOLO_TEST(BeginFrame_WhenSubFramePressAndReleaseQueued_LatchesBothPressedAndReleasedInNextFrame) {
    holo::InputState input;
    input.beginFrame(10.0f, 10.0f, false);

    input.setMouseButton(holo::MouseButton::Right, true);
    input.setMouseButton(holo::MouseButton::Right, false);
    input.setKeyDown(holo::Key::Enter, true);
    input.setKeyDown(holo::Key::Enter, false);

    input.beginFrame(10.0f, 10.0f, false);
    HOLO_EXPECT(!input.isMouseDown(holo::MouseButton::Right));
    HOLO_EXPECT(input.wasMousePressed(holo::MouseButton::Right));
    HOLO_EXPECT(input.wasMouseReleased(holo::MouseButton::Right));
    HOLO_EXPECT(!input.isKeyDown(holo::Key::Enter));
    HOLO_EXPECT(input.wasKeyPressed(holo::Key::Enter));
    HOLO_EXPECT(input.wasKeyReleased(holo::Key::Enter));

    input.beginFrame(10.0f, 10.0f, false);
    HOLO_EXPECT(!input.wasMousePressed(holo::MouseButton::Right));
    HOLO_EXPECT(!input.wasMouseReleased(holo::MouseButton::Right));
    HOLO_EXPECT(!input.wasKeyPressed(holo::Key::Enter));
    HOLO_EXPECT(!input.wasKeyReleased(holo::Key::Enter));
}
