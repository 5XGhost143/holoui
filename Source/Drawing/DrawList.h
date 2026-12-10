#pragma once

#include "Drawing/Color.h"
#include "Drawing/DrawCommand.h"
#include "Drawing/DrawVertex.h"
#include "Geometry/Rect.h"

#include <span>
#include <vector>

namespace holo {

class DrawList {
public:
    void clear();
    void setViewportBounds(const Rect& bounds);

    void pushClipRect(const Rect& clipRect, bool intersectWithCurrent = true);
    void popClipRect();
    Rect currentClipRect() const;

    void pushTexture(TextureId textureId);
    void popTexture();
    TextureId currentTexture() const;

    void addFilledRect(const Rect& rect, const Color& color);
    void addTexturedRect(
        const Rect& rect,
        const Vec2& uvMin,
        const Vec2& uvMax,
        const Color& tint,
        TextureId textureId);
    void addTriangle(
        const DrawVertex& first,
        const DrawVertex& second,
        const DrawVertex& third);

    std::span<const DrawVertex> vertices() const;
    std::span<const uint32_t> indices() const;
    std::span<const DrawCommand> commands() const;

    bool isEmpty() const;

private:
    void appendIndicesForCurrentBatch(uint32_t addedIndexCount);

    std::vector<DrawVertex> _vertices;
    std::vector<uint32_t> _indices;
    std::vector<DrawCommand> _commands;
    std::vector<Rect> _clipStack;
    std::vector<TextureId> _textureStack;
    Rect _viewportBounds;
};

}
