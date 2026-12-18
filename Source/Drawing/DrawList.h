#pragma once

#include "Drawing/Brush.h"
#include "Drawing/Color.h"
#include "Drawing/DrawCommand.h"
#include "Drawing/DrawVertex.h"
#include "Drawing/Shadow.h"
#include "Drawing/ShapeStyle.h"
#include "Geometry/CornerRadii.h"
#include "Geometry/Rect.h"
#include "Geometry/Transform2D.h"

#include <span>
#include <vector>

namespace holo {
struct TextLayoutResult;
struct TextStyle;

class DrawList {
public:
    void clear();
    void setViewportBounds(const Rect& bounds);
    void setPixelScale(float scale);
    float pixelScale() const;

    void pushClipRect(const Rect& clipRect, bool intersectWithCurrent = true);
    void popClipRect();
    Rect currentClipRect() const;

    void pushTexture(TextureId textureId);
    void popTexture();
    TextureId currentTexture() const;

    void pushTransform(const Transform2D& localTransform);
    void popTransform();
    Transform2D currentTransform() const;

    void addFilledRect(
        const Rect& rect,
        const Color& color,
        const CornerRadii& radii = CornerRadii());
    void addFilledRect(
        const Rect& rect,
        const Brush& brush,
        const CornerRadii& radii = CornerRadii());
    void addBorderRect(
        const Rect& rect,
        float borderWidth,
        const Color& borderColor,
        const CornerRadii& radii = CornerRadii());
    void addShadow(
        const Rect& rect,
        const Shadow& shadow,
        const CornerRadii& radii = CornerRadii());
    void addStyledBox(const Rect& rect, const ShapeStyle& style);
    void addBackdropBlur(
        const Rect& rect,
        float blurRadius,
        const CornerRadii& radii = CornerRadii());
    void pushEffectLayer(const LayerEffectParams& effect);
    void popEffectLayer();

    void addTexturedRect(
        const Rect& rect,
        const Vec2& uvMin,
        const Vec2& uvMax,
        const Color& tint,
        TextureId textureId,
        const CornerRadii& radii = CornerRadii());
    void addNineSlice(
        const Rect& rect,
        TextureId textureId,
        float top,
        float right,
        float bottom,
        float left,
        const Vec2& textureSize = Vec2(),
        const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f));
    void addTextLayout(
        const TextLayoutResult& layout,
        const Vec2& origin,
        const Color& color,
        const Shadow& textShadow = Shadow());
    void addTextLayout(
        const TextLayoutResult& layout,
        const Vec2& origin,
        const TextStyle& style);
    void addTriangle(
        const DrawVertex& first,
        const DrawVertex& second,
        const DrawVertex& third);
    void addPolyline(
        std::span<const Vec2> points,
        float thickness,
        const Color& color,
        bool closed = false);
    void addPolygonFill(
        std::span<const Vec2> points,
        const Color& color);
    void addArcStroke(
        const Vec2& center,
        float radius,
        float startAngleRadians,
        float sweepRadians,
        float thickness,
        const Color& color,
        int segments = 32);
    void rescaleTextureUvs(TextureId textureId, float scaleX, float scaleY);

    std::span<const DrawVertex> vertices() const;
    std::span<const uint32_t> indices() const;
    std::span<const DrawCommand> commands() const;

    uint64_t frameHash() const;
    bool isEmpty() const;

private:
    void emitQuad(
        const Rect& quadBounds,
        const Vec2& shapeCenter,
        const Vec2& uvMin,
        const Vec2& uvMax,
        const DrawVertex& prototype,
        TextureId textureId);
    void appendIndicesForCurrentBatch(uint32_t addedIndexCount, TextureId textureId);

    std::vector<DrawVertex> _vertices;
    std::vector<uint32_t> _indices;
    std::vector<DrawCommand> _commands;
    std::vector<Rect> _clipStack;
    std::vector<TextureId> _textureStack;
    std::vector<Transform2D> _transformStack;
    Rect _viewportBounds;
    float _pixelScale = 1.0f;
};
}
