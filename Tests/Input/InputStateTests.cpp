#include "Core/Context.h"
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

HOLO_TEST(MultiTouchPinchAndDroppedFiles_WhenQueued_TrackGesturesAndClearPerFrame) {
    holo::InputState input;

    input.setTouchPoint(1u, 100.0f, 100.0f, holo::TouchPhase::Began);
    input.setTouchPoint(2u, 200.0f, 100.0f, holo::TouchPhase::Began);
    input.addDroppedFile("C:/tmp/sample.png");
    input.beginFrame(0.0f, 0.0f, false);

    HOLO_EXPECT(input.activeTouches().size() == 2u);
    HOLO_EXPECT(input.pinchGesture().active);
    HOLO_EXPECT_NEAR(input.pinchGesture().distance, 100.0f, 0.01f);
    HOLO_EXPECT_NEAR(input.pinchGesture().scale, 1.0f, 0.01f);
    HOLO_EXPECT(input.hasDroppedFiles());
    HOLO_EXPECT(input.droppedFiles().size() == 1u);
    HOLO_EXPECT(input.droppedFiles()[0] == "C:/tmp/sample.png");

    input.setTouchPoint(1u, 50.0f, 100.0f, holo::TouchPhase::Moved);
    input.setTouchPoint(2u, 250.0f, 100.0f, holo::TouchPhase::Moved);
    input.beginFrame(0.0f, 0.0f, false);

    HOLO_EXPECT(!input.hasDroppedFiles());
    HOLO_EXPECT(input.pinchGesture().active);
    HOLO_EXPECT_NEAR(input.pinchGesture().distance, 200.0f, 0.01f);
    HOLO_EXPECT_NEAR(input.pinchGesture().scale, 2.0f, 0.01f);
    HOLO_EXPECT_NEAR(input.pinchGesture().deltaScale, 1.0f, 0.01f);

    input.setTouchPoint(1u, 50.0f, 100.0f, holo::TouchPhase::Ended);
    input.setTouchPoint(2u, 250.0f, 100.0f, holo::TouchPhase::Ended);
    input.beginFrame(0.0f, 0.0f, false);
    input.beginFrame(0.0f, 0.0f, false);

    HOLO_EXPECT(input.activeTouches().empty());
    HOLO_EXPECT(!input.pinchGesture().active);

    input.addPinchDelta(0.25f, 320.0f, 240.0f);
    input.beginFrame(0.0f, 0.0f, false);
    HOLO_EXPECT(input.pinchGesture().active);
    HOLO_EXPECT_NEAR(input.pinchGesture().deltaScale, 0.25f, 0.01f);
    HOLO_EXPECT_NEAR(input.pinchGesture().center.x, 320.0f, 0.01f);
}

HOLO_TEST(ContextInput_ReturnsReadOnlyViewMatchingQueuedEvents) {
    holo::Context ui;
    ui.setModifiers(true, false, true);
    ui.setKey(holo::Key::Enter, true);
    ui.addTextInput("Hi");
    ui.addScroll(1.0f, -2.0f);
    ui.beginFrame(800.0f, 600.0f, 120.0f, 80.0f, true);

    const holo::InputView view = ui.input();
    HOLO_EXPECT(view.isMouseDown());
    HOLO_EXPECT(view.wasMousePressed());
    HOLO_EXPECT(view.isKeyDown(holo::Key::Enter));
    HOLO_EXPECT(view.wasKeyPressed(holo::Key::Enter));
    HOLO_EXPECT(view.isShiftDown());
    HOLO_EXPECT(!view.isCtrlDown());
    HOLO_EXPECT(view.isAltDown());
    HOLO_EXPECT(view.textInput() == "Hi");
    HOLO_EXPECT_NEAR(view.scrollDelta().x, 1.0f, 0.001f);
    HOLO_EXPECT_NEAR(view.scrollDelta().y, -2.0f, 0.001f);
    ui.endFrame();
}
