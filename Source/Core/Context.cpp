#include "Core/Context.h"

namespace holo {

namespace {

thread_local Context* gCurrentContext = nullptr;
constexpr float kDefaultDeltaTime = 1.0f / 60.0f;

}

Context::Context() {
    if (gCurrentContext == nullptr) {
        gCurrentContext = this;
    }
}

Context::~Context() {
    if (gCurrentContext == this) {
        gCurrentContext = nullptr;
    }
}

void Context::makeCurrent() {
    gCurrentContext = this;
}

void Context::beginFrame(
    float width,
    float height,
    float mouseX,
    float mouseY,
    bool mouseDown,
    float deltaSeconds) {
    makeCurrent();

    const float safeWidth = width > 0.0f ? width : 0.0f;
    const float safeHeight = height > 0.0f ? height : 0.0f;
    _viewportSize = Vec2(safeWidth, safeHeight);
    _deltaTime = deltaSeconds > 0.0f ? deltaSeconds : kDefaultDeltaTime;
    _isInsideFrame = true;
    _frameIndex += 1;

    _input.beginFrame(mouseX, mouseY, mouseDown);
    _drawList.clear();
    _drawList.setViewportBounds(Rect(0.0f, 0.0f, safeWidth, safeHeight));
}

void Context::endFrame() {
    _isInsideFrame = false;
}

void Context::setMouseButton(MouseButton button, bool isDown) {
    _input.setMouseButton(button, isDown);
}

void Context::addScroll(float scrollX, float scrollY) {
    _input.addScrollDelta(scrollX, scrollY);
}

void Context::setKey(Key key, bool isDown) {
    _input.setKeyDown(key, isDown);
}

void Context::setModifiers(bool shiftDown, bool ctrlDown, bool altDown) {
    _input.setModifiers(shiftDown, ctrlDown, altDown);
}

void Context::addTextInput(std::string_view utf8Text) {
    _input.addTextInput(utf8Text);
}

bool Context::isInsideFrame() const {
    return _isInsideFrame;
}

uint64_t Context::frameIndex() const {
    return _frameIndex;
}

float Context::deltaTime() const {
    return _deltaTime;
}

Vec2 Context::viewportSize() const {
    return _viewportSize;
}

const InputState& Context::input() const {
    return _input;
}

DrawList& Context::drawList() {
    return _drawList;
}

const DrawList& Context::drawList() const {
    return _drawList;
}

Context* currentContext() {
    return gCurrentContext;
}

void setCurrentContext(Context* context) {
    gCurrentContext = context;
}

}
