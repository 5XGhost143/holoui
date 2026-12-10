#include "Drawing/DrawList.h"

namespace holo {

void DrawList::clear() {
    _vertices.clear();
    _indices.clear();
    _commands.clear();
    _clipStack.clear();
    _textureStack.clear();
}

void DrawList::setViewportBounds(const Rect& bounds) {
    _viewportBounds = bounds;
    _clipStack.clear();
    _clipStack.push_back(bounds);
}

void DrawList::pushClipRect(const Rect& clipRect, bool intersectWithCurrent) {
    if (intersectWithCurrent && !_clipStack.empty()) {
        _clipStack.push_back(_clipStack.back().intersect(clipRect));
    } else {
        _clipStack.push_back(clipRect);
    }
}

void DrawList::popClipRect() {
    if (_clipStack.size() > 1) {
        _clipStack.pop_back();
    }
}

Rect DrawList::currentClipRect() const {
    if (_clipStack.empty()) {
        return _viewportBounds;
    }
    return _clipStack.back();
}

void DrawList::pushTexture(TextureId textureId) {
    _textureStack.push_back(textureId);
}

void DrawList::popTexture() {
    if (!_textureStack.empty()) {
        _textureStack.pop_back();
    }
}

TextureId DrawList::currentTexture() const {
    if (_textureStack.empty()) {
        return kNoTexture;
    }
    return _textureStack.back();
}

void DrawList::addFilledRect(const Rect& rect, const Color& color) {
    addTexturedRect(rect, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), color, currentTexture());
}

void DrawList::addTexturedRect(
    const Rect& rect,
    const Vec2& uvMin,
    const Vec2& uvMax,
    const Color& tint,
    TextureId textureId) {
    if (rect.isEmpty() || tint.a <= 0.0f) {
        return;
    }

    const Rect clip = currentClipRect();
    if (clip.intersect(rect).isEmpty()) {
        return;
    }

    pushTexture(textureId);

    const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());
    const float right = rect.right();
    const float bottom = rect.bottom();

    _vertices.push_back(DrawVertex{Vec2(rect.x, rect.y), Vec2(uvMin.x, uvMin.y), tint});
    _vertices.push_back(DrawVertex{Vec2(right, rect.y), Vec2(uvMax.x, uvMin.y), tint});
    _vertices.push_back(DrawVertex{Vec2(right, bottom), Vec2(uvMax.x, uvMax.y), tint});
    _vertices.push_back(DrawVertex{Vec2(rect.x, bottom), Vec2(uvMin.x, uvMax.y), tint});

    _indices.push_back(baseVertex + 0);
    _indices.push_back(baseVertex + 1);
    _indices.push_back(baseVertex + 2);
    _indices.push_back(baseVertex + 0);
    _indices.push_back(baseVertex + 2);
    _indices.push_back(baseVertex + 3);

    appendIndicesForCurrentBatch(6);
    popTexture();
}

void DrawList::addTriangle(
    const DrawVertex& first,
    const DrawVertex& second,
    const DrawVertex& third) {
    const Rect clip = currentClipRect();
    if (clip.isEmpty()) {
        return;
    }

    const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());
    _vertices.push_back(first);
    _vertices.push_back(second);
    _vertices.push_back(third);

    _indices.push_back(baseVertex + 0);
    _indices.push_back(baseVertex + 1);
    _indices.push_back(baseVertex + 2);

    appendIndicesForCurrentBatch(3);
}

std::span<const DrawVertex> DrawList::vertices() const {
    return _vertices;
}

std::span<const uint32_t> DrawList::indices() const {
    return _indices;
}

std::span<const DrawCommand> DrawList::commands() const {
    return _commands;
}

bool DrawList::isEmpty() const {
    return _indices.empty();
}

void DrawList::appendIndicesForCurrentBatch(uint32_t addedIndexCount) {
    const Rect clip = currentClipRect();
    const TextureId texture = currentTexture();

    if (!_commands.empty()) {
        DrawCommand& previous = _commands.back();
        if (previous.clipRect == clip && previous.textureId == texture) {
            previous.indexCount += addedIndexCount;
            return;
        }
    }

    DrawCommand command;
    command.indexOffset = static_cast<uint32_t>(_indices.size()) - addedIndexCount;
    command.indexCount = addedIndexCount;
    command.vertexOffset = 0;
    command.clipRect = clip;
    command.textureId = texture;
    _commands.push_back(command);
}

}
