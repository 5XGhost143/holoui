#include "Input/InputState.h"

namespace holo {
void InputState::beginFrame(float mouseX, float mouseY, bool leftMouseDown) {
    _previousMouseDown = _mouseDown;
    _previousKeysDown = _keysDown;

    const Vec2 nextPosition(mouseX, mouseY);
    if (!_hasMouseInitialized) {
        _previousMousePosition = nextPosition;
        _hasMouseInitialized = true;
    } else {
        _previousMousePosition = _mousePosition;
    }

    _mousePosition = nextPosition;
    _mouseDelta = _mousePosition - _previousMousePosition;

    _mouseDown = _pendingMouseDown;
    const size_t leftIdx = static_cast<size_t>(MouseButton::Left);
    if (!_hasPendingMouseButton[leftIdx]) {
        _mouseDown[leftIdx] = leftMouseDown;
    }
    for (size_t i = 0; i < kMouseButtonCount; i++) {
        _mousePressed[i] = (_mouseDown[i] && !_previousMouseDown[i]) || _pendingMousePressed[i];
        _mouseReleased[i] = (!_mouseDown[i] && _previousMouseDown[i]) || _pendingMouseReleased[i];
    }
    _hasPendingMouseButton.fill(false);
    _pendingMousePressed.fill(false);
    _pendingMouseReleased.fill(false);

    _keysDown = _pendingKeysDown;
    for (size_t i = 0; i < kKeyCount; i++) {
        _keyPressed[i] = (_keysDown[i] && !_previousKeysDown[i]) || _pendingKeyPressed[i];
        _keyReleased[i] = (!_keysDown[i] && _previousKeysDown[i]) || _pendingKeyReleased[i];
    }
    _pendingKeyPressed.fill(false);
    _pendingKeyReleased.fill(false);

    _scrollDelta = _pendingScrollDelta;
    _pendingScrollDelta = Vec2(0.0f, 0.0f);

    _textInput.clear();
    _textInput.swap(_pendingTextInput);
}

void InputState::setMouseButton(MouseButton button, bool isDown) {
    const size_t index = static_cast<size_t>(button);
    if (index < kMouseButtonCount) {
        const bool currentState = _hasPendingMouseButton[index]
            ? _pendingMouseDown[index]
            : _mouseDown[index];
        if (isDown && !currentState) {
            _pendingMousePressed[index] = true;
        } else if (!isDown && currentState) {
            _pendingMouseReleased[index] = true;
        }
        _pendingMouseDown[index] = isDown;
        _hasPendingMouseButton[index] = true;
    }
}

void InputState::addScrollDelta(float scrollX, float scrollY) {
    _pendingScrollDelta.x += scrollX;
    _pendingScrollDelta.y += scrollY;
}

void InputState::setKeyDown(Key key, bool isDown) {
    const size_t index = static_cast<size_t>(key);
    if (index < kKeyCount) {
        const bool currentState = _pendingKeysDown[index];
        if (isDown && !currentState) {
            _pendingKeyPressed[index] = true;
        } else if (!isDown && currentState) {
            _pendingKeyReleased[index] = true;
        }
        _pendingKeysDown[index] = isDown;
    }
}

void InputState::setModifiers(bool shiftDown, bool ctrlDown, bool altDown) {
    _isShiftDown = shiftDown;
    _isCtrlDown = ctrlDown;
    _isAltDown = altDown;
}

void InputState::addTextInput(std::string_view utf8Text) {
    _pendingTextInput.append(utf8Text);
}

Vec2 InputState::mousePosition() const {
    return _mousePosition;
}

Vec2 InputState::mouseDelta() const {
    return _mouseDelta;
}

Vec2 InputState::scrollDelta() const {
    return _scrollDelta;
}

bool InputState::isMouseDown(MouseButton button) const {
    const size_t index = static_cast<size_t>(button);
    return index < kMouseButtonCount ? _mouseDown[index] : false;
}

bool InputState::wasMousePressed(MouseButton button) const {
    const size_t index = static_cast<size_t>(button);
    return index < kMouseButtonCount ? _mousePressed[index] : false;
}

bool InputState::wasMouseReleased(MouseButton button) const {
    const size_t index = static_cast<size_t>(button);
    return index < kMouseButtonCount ? _mouseReleased[index] : false;
}

bool InputState::isKeyDown(Key key) const {
    const size_t index = static_cast<size_t>(key);
    return index < kKeyCount ? _keysDown[index] : false;
}

bool InputState::wasKeyPressed(Key key) const {
    const size_t index = static_cast<size_t>(key);
    return index < kKeyCount ? _keyPressed[index] : false;
}

bool InputState::wasKeyReleased(Key key) const {
    const size_t index = static_cast<size_t>(key);
    return index < kKeyCount ? _keyReleased[index] : false;
}

bool InputState::isShiftDown() const {
    return _isShiftDown;
}

bool InputState::isCtrlDown() const {
    return _isCtrlDown;
}

bool InputState::isAltDown() const {
    return _isAltDown;
}

std::string_view InputState::textInput() const {
    return _textInput;
}

void InputState::setCompositionText(std::string_view utf8Preedit, int cursorOffset) {
    _compositionText.assign(utf8Preedit);
    _compositionCursorOffset = cursorOffset;
}

std::string_view InputState::compositionText() const {
    return _compositionText;
}

int InputState::compositionCursorOffset() const {
    return _compositionCursorOffset;
}
}
