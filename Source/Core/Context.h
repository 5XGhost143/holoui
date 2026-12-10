#pragma once

#include "Drawing/DrawList.h"
#include "Geometry/Vec2.h"
#include "Input/InputState.h"

#include <cstdint>
#include <string_view>

namespace holo {

class Context {
public:
    Context();
    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    void makeCurrent();

    void beginFrame(
        float width,
        float height,
        float mouseX,
        float mouseY,
        bool mouseDown,
        float deltaSeconds = 1.0f / 60.0f);
    void endFrame();

    void setMouseButton(MouseButton button, bool isDown);
    void addScroll(float scrollX, float scrollY);
    void setKey(Key key, bool isDown);
    void setModifiers(bool shiftDown, bool ctrlDown, bool altDown);
    void addTextInput(std::string_view utf8Text);

    bool isInsideFrame() const;
    uint64_t frameIndex() const;
    float deltaTime() const;
    Vec2 viewportSize() const;

    const InputState& input() const;
    DrawList& drawList();
    const DrawList& drawList() const;

private:
    InputState _input;
    DrawList _drawList;
    Vec2 _viewportSize;
    float _deltaTime = 1.0f / 60.0f;
    uint64_t _frameIndex = 0;
    bool _isInsideFrame = false;
};

Context* currentContext();
void setCurrentContext(Context* context);

}
