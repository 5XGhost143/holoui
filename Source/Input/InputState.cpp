#include "Input/InputState.h"

#include <algorithm>
#include <cmath>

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

    _droppedFiles.clear();
    _droppedFiles.swap(_pendingDroppedFiles);

    _activeTouches.clear();
    for (size_t i = 0; i < _pendingTouches.size(); i++) {
        const TouchPoint& pt = _pendingTouches[i];
        _activeTouches.push_back(pt);
    }
    size_t writeIdx = 0;
    for (size_t i = 0; i < _pendingTouches.size(); i++) {
        if (_pendingTouches[i].phase != TouchPhase::Ended &&
            _pendingTouches[i].phase != TouchPhase::Cancelled) {
            _pendingTouches[writeIdx] = _pendingTouches[i];
            _pendingTouches[writeIdx].phase = TouchPhase::Moved;
            writeIdx += 1u;
        }
    }
    _pendingTouches.resize(writeIdx);

    if (_activeTouches.size() >= 2u) {
        const Vec2 p0 = _activeTouches[0].position;
        const Vec2 p1 = _activeTouches[1].position;
        const float dx = p1.x - p0.x;
        const float dy = p1.y - p0.y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        const Vec2 center((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
        if (!_hasTwoFingerBaseline || _pinchBaselineDistance <= 0.001f) {
            _hasTwoFingerBaseline = true;
            _pinchBaselineDistance = dist;
            _previousPinchScale = 1.0f;
            _pinchGesture.scale = 1.0f;
            _pinchGesture.deltaScale = 0.0f;
        } else {
            const float nextScale = dist / _pinchBaselineDistance;
            _pinchGesture.deltaScale = nextScale - _previousPinchScale;
            _pinchGesture.scale = nextScale;
            _previousPinchScale = nextScale;
        }
        _pinchGesture.active = true;
        _pinchGesture.center = center;
        _pinchGesture.distance = dist;
    } else if (_hasPendingPinchDelta) {
        _pinchGesture.active = true;
        _pinchGesture.center = _pendingPinchCenter;
        _pinchGesture.deltaScale = _pendingPinchDelta;
        _pinchGesture.scale = std::max(0.05f, _pinchGesture.scale + _pendingPinchDelta);
        _pinchGesture.distance = 0.0f;
        _hasTwoFingerBaseline = false;
    } else {
        _pinchGesture.active = false;
        _pinchGesture.deltaScale = 0.0f;
        _pinchGesture.scale = 1.0f;
        _pinchGesture.distance = 0.0f;
        _hasTwoFingerBaseline = false;
        _previousPinchScale = 1.0f;
    }
    _pendingPinchDelta = 0.0f;
    _hasPendingPinchDelta = false;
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

void InputState::setTouchPoint(uint64_t touchId, float x, float y, TouchPhase phase) {
    for (TouchPoint& existing : _pendingTouches) {
        if (existing.id == touchId) {
            existing.position = Vec2(x, y);
            existing.phase = phase;
            return;
        }
    }
    _pendingTouches.push_back(TouchPoint{touchId, Vec2(x, y), phase});
}

void InputState::addPinchDelta(float deltaScale, float centerX, float centerY) {
    _pendingPinchDelta += deltaScale;
    _pendingPinchCenter = Vec2(centerX, centerY);
    _hasPendingPinchDelta = true;
}

void InputState::addDroppedFile(std::string_view filePath) {
    if (!filePath.empty()) {
        _pendingDroppedFiles.emplace_back(filePath);
    }
}

void InputState::addDroppedFiles(std::span<const std::string> filePaths) {
    for (const std::string& p : filePaths) {
        if (!p.empty()) {
            _pendingDroppedFiles.push_back(p);
        }
    }
}

std::span<const TouchPoint> InputState::activeTouches() const {
    return _activeTouches;
}

const PinchGestureState& InputState::pinchGesture() const {
    return _pinchGesture;
}

std::span<const std::string> InputState::droppedFiles() const {
    return _droppedFiles;
}

bool InputState::hasDroppedFiles() const {
    return !_droppedFiles.empty();
}
}
