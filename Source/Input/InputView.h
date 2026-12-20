#pragma once

#include "Input/InputState.h"

namespace holo {
class InputView {
public:
    explicit InputView(const InputState& state)
        : _state(state) {
    }

    Vec2 mousePosition() const {
        return _state.mousePosition();
    }

    Vec2 mouseDelta() const {
        return _state.mouseDelta();
    }

    Vec2 scrollDelta() const {
        return _state.scrollDelta();
    }

    bool isMouseDown(MouseButton button = MouseButton::Left) const {
        return _state.isMouseDown(button);
    }

    bool wasMousePressed(MouseButton button = MouseButton::Left) const {
        return _state.wasMousePressed(button);
    }

    bool wasMouseReleased(MouseButton button = MouseButton::Left) const {
        return _state.wasMouseReleased(button);
    }

    bool isKeyDown(Key key) const {
        return _state.isKeyDown(key);
    }

    bool wasKeyPressed(Key key) const {
        return _state.wasKeyPressed(key);
    }

    bool wasKeyReleased(Key key) const {
        return _state.wasKeyReleased(key);
    }

    bool isShiftDown() const {
        return _state.isShiftDown();
    }

    bool isCtrlDown() const {
        return _state.isCtrlDown();
    }

    bool isAltDown() const {
        return _state.isAltDown();
    }

    std::string_view textInput() const {
        return _state.textInput();
    }

    std::string_view compositionText() const {
        return _state.compositionText();
    }

    int compositionCursorOffset() const {
        return _state.compositionCursorOffset();
    }

    std::span<const TouchPoint> activeTouches() const {
        return _state.activeTouches();
    }

    const PinchGestureState& pinchGesture() const {
        return _state.pinchGesture();
    }

    std::span<const std::string> droppedFiles() const {
        return _state.droppedFiles();
    }

    bool hasDroppedFiles() const {
        return _state.hasDroppedFiles();
    }

private:
    const InputState& _state;
};
}
