#include "Drawing/DrawList.h"

#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"

#include <algorithm>
#include <cmath>

namespace holo {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kAntialiasMargin = 2.0f;
constexpr float kShadowBlurExtentMultiplier = 1.75f;

CornerRadii adjustRadiiByDelta(const CornerRadii& radii, float delta) {
    if (radii.isZero() && delta <= 0.0f) {
        return CornerRadii();
    }
    return CornerRadii(
        radii.topLeft > 0.0f || delta > 0.0f ? std::max(0.0f, radii.topLeft + delta) : 0.0f,
        radii.topRight > 0.0f || delta > 0.0f ? std::max(0.0f, radii.topRight + delta) : 0.0f,
        radii.bottomRight > 0.0f || delta > 0.0f ? std::max(0.0f, radii.bottomRight + delta) : 0.0f,
        radii.bottomLeft > 0.0f || delta > 0.0f ? std::max(0.0f, radii.bottomLeft + delta) : 0.0f);
}

Rect expandRect(const Rect& rect, float margin) {
    return Rect(
        rect.x - margin,
        rect.y - margin,
        std::max(0.0f, rect.width + margin * 2.0f),
        std::max(0.0f, rect.height + margin * 2.0f));
}

PrimitiveMode brushToPrimitiveMode(BrushKind kind) {
    if (kind == BrushKind::LinearGradient) {
        return PrimitiveMode::RoundedLinearGradient;
    }
    if (kind == BrushKind::RadialGradient) {
        return PrimitiveMode::RoundedRadialGradient;
    }
    return PrimitiveMode::RoundedSolid;
}
}

void DrawList::clear() {
    _vertices.clear();
    _indices.clear();
    _commands.clear();
    _clipStack.clear();
    _textureStack.clear();
    _transformStack.clear();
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

void DrawList::pushTransform(const Transform2D& localTransform) {
    if (_transformStack.empty()) {
        _transformStack.push_back(localTransform);
    } else {
        _transformStack.push_back(_transformStack.back().then(localTransform));
    }
}

void DrawList::popTransform() {
    if (!_transformStack.empty()) {
        _transformStack.pop_back();
    }
}

Transform2D DrawList::currentTransform() const {
    if (_transformStack.empty()) {
        return Transform2D::identity();
    }
    return _transformStack.back();
}

void DrawList::addFilledRect(const Rect& rect, const Color& color, const CornerRadii& radii) {
    if (radii.isZero() && currentTexture() != kNoTexture) {
        addTexturedRect(rect, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), color, currentTexture());
        return;
    }
    addFilledRect(rect, Brush::solid(color), radii);
}

void DrawList::addFilledRect(const Rect& rect, const Brush& brush, const CornerRadii& radii) {
    if (rect.isEmpty() || !brush.isVisible()) {
        return;
    }

    ShapeStyle style;
    style.background = brush;
    style.radii = radii;
    addStyledBox(rect, style);
}

void DrawList::addBorderRect(
    const Rect& rect,
    float borderWidth,
    const Color& borderColor,
    const CornerRadii& radii) {
    if (rect.isEmpty() || borderWidth <= 0.0f || borderColor.a <= 0.0f) {
        return;
    }

    ShapeStyle style;
    style.radii = radii;
    style.borderWidth = borderWidth;
    style.borderColor = borderColor;
    addStyledBox(rect, style);
}

void DrawList::addShadow(const Rect& rect, const Shadow& shadow, const CornerRadii& radii) {
    if (rect.isEmpty() || !shadow.isVisible()) {
        return;
    }

    const float blur = std::max(0.0f, shadow.blur);
    if (!shadow.inset) {
        const Rect spreadBox(
            rect.x + shadow.offset.x - shadow.spread,
            rect.y + shadow.offset.y - shadow.spread,
            rect.width + shadow.spread * 2.0f,
            rect.height + shadow.spread * 2.0f);
        if (spreadBox.isEmpty()) {
            return;
        }

        const CornerRadii adjustedRadii = adjustRadiiByDelta(radii, shadow.spread)
            .clamped(spreadBox.width, spreadBox.height);
        const float margin = blur * kShadowBlurExtentMultiplier + kAntialiasMargin;
        const Rect quadBounds = expandRect(spreadBox, margin);
        const Vec2 center(
            spreadBox.x + spreadBox.width * 0.5f,
            spreadBox.y + spreadBox.height * 0.5f);

        DrawVertex prototype;
        prototype.primaryColor = shadow.color;
        prototype.rectHalfSize = Vec2(spreadBox.width * 0.5f, spreadBox.height * 0.5f);
        prototype.cornerRadii = adjustedRadii;
        prototype.shadowSoftness = blur;
        prototype.mode = static_cast<float>(PrimitiveMode::OuterShadow);

        emitQuad(quadBounds, center, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), prototype, kNoTexture);
        return;
    }

    const CornerRadii clampedOuterRadii = radii.clamped(rect.width, rect.height);
    const Rect quadBounds = expandRect(rect, kAntialiasMargin);
    const Vec2 center(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f);

    DrawVertex prototype;
    prototype.primaryColor = shadow.color;
    prototype.secondaryColor = Color(shadow.offset.x, shadow.offset.y, shadow.spread, 0.0f);
    prototype.rectHalfSize = Vec2(rect.width * 0.5f, rect.height * 0.5f);
    prototype.cornerRadii = clampedOuterRadii;
    prototype.shadowSoftness = blur;
    prototype.mode = static_cast<float>(PrimitiveMode::InsetShadow);

    emitQuad(quadBounds, center, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), prototype, kNoTexture);
}

void DrawList::addStyledBox(const Rect& rect, const ShapeStyle& style) {
    if (rect.isEmpty() || style.opacity <= 0.0f) {
        return;
    }

    const float opacity = std::clamp(style.opacity, 0.0f, 1.0f);

    if (style.outerShadow.isVisible()) {
        Shadow outer = style.outerShadow;
        outer.inset = false;
        outer.color = outer.color.withOpacity(opacity);
        addShadow(rect, outer, style.radii);
    }

    const Brush fill = style.background.withOpacity(opacity);
    const Color border = style.borderColor.withOpacity(opacity);
    const float borderWidth = std::max(0.0f, style.borderWidth);
    const bool hasFill = fill.isVisible();
    const bool hasBorder = borderWidth > 0.0f && border.a > 0.0f;

    if (hasFill || hasBorder) {
        const CornerRadii clampedRadii = style.radii.clamped(rect.width, rect.height);
        const Rect quadBounds = expandRect(rect, kAntialiasMargin);
        const Vec2 center(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f);

        DrawVertex prototype;
        if (hasFill) {
            prototype.primaryColor = fill.startColor;
            prototype.secondaryColor = fill.endColor;
            prototype.mode = static_cast<float>(brushToPrimitiveMode(fill.kind));
            prototype.gradientAngleRadians = fill.angleDegrees * (kPi / 180.0f);
        } else {
            prototype.primaryColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
            prototype.secondaryColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
            prototype.mode = static_cast<float>(PrimitiveMode::RoundedSolid);
        }

        prototype.borderColor = hasBorder ? border : Color(0.0f, 0.0f, 0.0f, 0.0f);
        prototype.borderWidth = hasBorder ? borderWidth : 0.0f;
        prototype.rectHalfSize = Vec2(rect.width * 0.5f, rect.height * 0.5f);
        prototype.cornerRadii = clampedRadii;

        emitQuad(quadBounds, center, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), prototype, kNoTexture);
    }

    if (style.insetShadow.isVisible()) {
        Shadow inset = style.insetShadow;
        inset.inset = true;
        inset.color = inset.color.withOpacity(opacity);
        const float insetExtent = hasBorder ? borderWidth : 0.0f;
        const Rect innerRect(
            rect.x + insetExtent,
            rect.y + insetExtent,
            std::max(0.0f, rect.width - insetExtent * 2.0f),
            std::max(0.0f, rect.height - insetExtent * 2.0f));
        if (!innerRect.isEmpty()) {
            const CornerRadii innerRadii = adjustRadiiByDelta(style.radii, -insetExtent);
            addShadow(innerRect, inset, innerRadii);
        }
    }
}

void DrawList::addBackdropBlur(const Rect& rect, float blurRadius, const CornerRadii& radii) {
    if (rect.isEmpty() || blurRadius <= 0.01f) {
        return;
    }

    const Transform2D xform = currentTransform();
    const Rect worldRect = xform.transformBoundingBox(rect);
    const Rect clip = currentClipRect();
    if (clip.intersect(worldRect).isEmpty()) {
        return;
    }

    DrawCommand command;
    command.kind = DrawCommandKind::BackdropBlur;
    command.clipRect = clip;
    command.effect.bounds = worldRect;
    command.effect.radii = radii.clamped(worldRect.width, worldRect.height);
    command.effect.blurRadius = blurRadius;
    _commands.push_back(command);
}

void DrawList::pushEffectLayer(const LayerEffectParams& effect) {
    const Transform2D xform = currentTransform();
    const float blurMargin = std::ceil(effect.blurRadius * 2.0f);
    const Rect padded(
        effect.bounds.x - blurMargin,
        effect.bounds.y - blurMargin,
        effect.bounds.width + blurMargin * 2.0f,
        effect.bounds.height + blurMargin * 2.0f);
    const Rect worldBounds = xform.transformBoundingBox(padded).intersect(_viewportBounds);

    DrawCommand command;
    command.kind = DrawCommandKind::PushLayer;
    command.clipRect = currentClipRect();
    command.effect = effect;
    command.effect.bounds = worldBounds;
    _commands.push_back(command);
}

void DrawList::popEffectLayer() {
    DrawCommand command;
    command.kind = DrawCommandKind::PopLayer;
    command.clipRect = currentClipRect();
    _commands.push_back(command);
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

    DrawVertex prototype;
    prototype.primaryColor = tint;
    prototype.mode = static_cast<float>(PrimitiveMode::TexturedQuad);
    const Vec2 center(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f);
    emitQuad(rect, center, uvMin, uvMax, prototype, textureId);
}

void DrawList::addTextLayout(
    const TextLayoutResult& layout,
    const Vec2& origin,
    const Color& color,
    const Shadow& textShadow) {
    if (layout.glyphs.empty()) {
        return;
    }

    if (textShadow.isVisible()) {
        for (const PositionedGlyph& glyph : layout.glyphs) {
            if (!glyph.hasGeometry) {
                continue;
            }
            const Rect shadowQuad(
                origin.x + glyph.quad.x + textShadow.offset.x,
                origin.y + glyph.quad.y + textShadow.offset.y,
                glyph.quad.width,
                glyph.quad.height);
            addTexturedRect(
                shadowQuad,
                glyph.uvMin,
                glyph.uvMax,
                textShadow.color,
                kFontAtlasTexture);
        }
    }

    if (color.a <= 0.0f) {
        return;
    }

    for (const PositionedGlyph& glyph : layout.glyphs) {
        if (!glyph.hasGeometry) {
            continue;
        }
        const Rect glyphQuad(
            origin.x + glyph.quad.x,
            origin.y + glyph.quad.y,
            glyph.quad.width,
            glyph.quad.height);
        addTexturedRect(glyphQuad, glyph.uvMin, glyph.uvMax, color, kFontAtlasTexture);
    }
}

void DrawList::addTriangle(
    const DrawVertex& first,
    const DrawVertex& second,
    const DrawVertex& third) {
    const Rect clip = currentClipRect();
    if (clip.isEmpty()) {
        return;
    }

    const Transform2D xform = currentTransform();
    DrawVertex t0 = first;
    DrawVertex t1 = second;
    DrawVertex t2 = third;
    if (!xform.isIdentity()) {
        t0.position = xform.apply(first.position);
        t1.position = xform.apply(second.position);
        t2.position = xform.apply(third.position);
    }

    const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());
    _vertices.push_back(t0);
    _vertices.push_back(t1);
    _vertices.push_back(t2);

    _indices.push_back(baseVertex + 0);
    _indices.push_back(baseVertex + 1);
    _indices.push_back(baseVertex + 2);

    appendIndicesForCurrentBatch(3, currentTexture());
}

void DrawList::rescaleTextureUvs(TextureId textureId, float scaleX, float scaleY) {
    if ((scaleX == 1.0f && scaleY == 1.0f) || _commands.empty()) {
        return;
    }

    std::vector<uint8_t> visited(_vertices.size(), 0u);
    for (const DrawCommand& cmd : _commands) {
        if (cmd.kind != DrawCommandKind::Triangles || cmd.textureId != textureId) {
            continue;
        }
        const size_t endIdx = static_cast<size_t>(cmd.indexOffset) + static_cast<size_t>(cmd.indexCount);
        for (size_t i = cmd.indexOffset; i < endIdx && i < _indices.size(); i++) {
            const size_t vIdx = static_cast<size_t>(_indices[i]) +
                static_cast<size_t>(cmd.vertexOffset);
            if (vIdx < _vertices.size() && visited[vIdx] == 0u) {
                visited[vIdx] = 1u;
                _vertices[vIdx].uv.x *= scaleX;
                _vertices[vIdx].uv.y *= scaleY;
            }
        }
    }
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
    return _commands.empty();
}

void DrawList::emitQuad(
    const Rect& quadBounds,
    const Vec2& shapeCenter,
    const Vec2& uvMin,
    const Vec2& uvMax,
    const DrawVertex& prototype,
    TextureId textureId) {
    const Transform2D xform = currentTransform();
    const Rect worldAabb = xform.transformBoundingBox(quadBounds);
    const Rect clip = currentClipRect();
    if (clip.intersect(worldAabb).isEmpty()) {
        return;
    }

    const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());
    const float right = quadBounds.right();
    const float bottom = quadBounds.bottom();

    const Vec2 p0(quadBounds.x, quadBounds.y);
    const Vec2 p1(right, quadBounds.y);
    const Vec2 p2(right, bottom);
    const Vec2 p3(quadBounds.x, bottom);

    DrawVertex topLeft = prototype;
    topLeft.position = xform.apply(p0);
    topLeft.localPosition = p0 - shapeCenter;
    topLeft.uv = Vec2(uvMin.x, uvMin.y);

    DrawVertex topRight = prototype;
    topRight.position = xform.apply(p1);
    topRight.localPosition = p1 - shapeCenter;
    topRight.uv = Vec2(uvMax.x, uvMin.y);

    DrawVertex bottomRight = prototype;
    bottomRight.position = xform.apply(p2);
    bottomRight.localPosition = p2 - shapeCenter;
    bottomRight.uv = Vec2(uvMax.x, uvMax.y);

    DrawVertex bottomLeft = prototype;
    bottomLeft.position = xform.apply(p3);
    bottomLeft.localPosition = p3 - shapeCenter;
    bottomLeft.uv = Vec2(uvMin.x, uvMax.y);

    _vertices.push_back(topLeft);
    _vertices.push_back(topRight);
    _vertices.push_back(bottomRight);
    _vertices.push_back(bottomLeft);

    _indices.push_back(baseVertex + 0);
    _indices.push_back(baseVertex + 1);
    _indices.push_back(baseVertex + 2);
    _indices.push_back(baseVertex + 0);
    _indices.push_back(baseVertex + 2);
    _indices.push_back(baseVertex + 3);

    appendIndicesForCurrentBatch(6, textureId);
}

void DrawList::appendIndicesForCurrentBatch(uint32_t addedIndexCount, TextureId textureId) {
    const Rect clip = currentClipRect();

    if (!_commands.empty()) {
        DrawCommand& previous = _commands.back();
        if (previous.kind == DrawCommandKind::Triangles &&
            previous.clipRect == clip &&
            previous.textureId == textureId) {
            previous.indexCount += addedIndexCount;
            return;
        }
    }

    DrawCommand command;
    command.kind = DrawCommandKind::Triangles;
    command.indexOffset = static_cast<uint32_t>(_indices.size()) - addedIndexCount;
    command.indexCount = addedIndexCount;
    command.vertexOffset = 0;
    command.clipRect = clip;
    command.textureId = textureId;
    _commands.push_back(command);
}
}
