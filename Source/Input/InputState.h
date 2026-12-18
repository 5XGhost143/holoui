#pragma once

#include "Geometry/Vec2.h"
#include "Input/Key.h"

#include <array>
#include <string>
#include <string_view>

namespace holo {
class InputState {
public:
    void beginFrame(float mouseX, float mouseY, bool leftMouseDown);
    void setMouseButton(MouseButton button, bool isDown);
    void addScrollDelta(float scrollX, float scrollY);
    void setKeyDown(Key key, bool isDown);
    void setModifiers(bool shiftDown, bool ctrlDown, bool altDown);
    void addTextInput(std::string_view utf8Text);
    void setCompositionText(std::string_view utf8Preedit, int cursorOffset = -1);

    Vec2 mousePosition() const;
    Vec2 mouseDelta() const;
    Vec2 scrollDelta() const;

    bool isMouseDown(MouseButton button = MouseButton::Left) const;
    bool wasMousePressed(MouseButton button = MouseButton::Left) const;
    bool wasMouseReleased(MouseButton button = MouseButton::Left) const;

    bool isKeyDown(Key key) const;
    bool wasKeyPressed(Key key) const;
    bool wasKeyReleased(Key key) const;

    bool isShiftDown() const;
    bool isCtrlDown() const;
    bool isAltDown() const;

    std::string_view textInput() const;
    std::string_view compositionText() const;
    int compositionCursorOffset() const;

private:
    static constexpr size_t kMouseButtonCount = 3;
    static constexpr size_t kKeyCount = 64;
    static_assert(static_cast<size_t>(MouseButton::Middle) < kMouseButtonCount);
    static_assert(static_cast<size_t>(Key::F12) < kKeyCount);

    Vec2 _mousePosition;
    Vec2 _previousMousePosition;
    Vec2 _mouseDelta;
    Vec2 _scrollDelta;
    Vec2 _pendingScrollDelta;

    std::array<bool, kMouseButtonCount> _mouseDown{};
    std::array<bool, kMouseButtonCount> _previousMouseDown{};
    std::array<bool, kMouseButtonCount> _pendingMouseDown{};
    std::array<bool, kMouseButtonCount> _hasPendingMouseButton{};
    std::array<bool, kMouseButtonCount> _mousePressed{};
    std::array<bool, kMouseButtonCount> _mouseReleased{};
    std::array<bool, kMouseButtonCount> _pendingMousePressed{};
    std::array<bool, kMouseButtonCount> _pendingMouseReleased{};

    std::array<bool, kKeyCount> _keysDown{};
    std::array<bool, kKeyCount> _previousKeysDown{};
    std::array<bool, kKeyCount> _pendingKeysDown{};
    std::array<bool, kKeyCount> _keyPressed{};
    std::array<bool, kKeyCount> _keyReleased{};
    std::array<bool, kKeyCount> _pendingKeyPressed{};
    std::array<bool, kKeyCount> _pendingKeyReleased{};

    bool _isShiftDown = false;
    bool _isCtrlDown = false;
    bool _isAltDown = false;
    bool _hasMouseInitialized = false;

    std::string _textInput;
    std::string _pendingTextInput;
    std::string _compositionText;
    int _compositionCursorOffset = -1;
};
}
