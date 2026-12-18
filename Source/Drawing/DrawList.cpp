#include "Drawing/DrawList.h"

#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace holo {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kAntialiasMargin = 2.0f;
constexpr float kShadowBlurExtentMultiplier = 1.75f;
constexpr uint64_t kHashOffset = 14695981039346656037ULL;
constexpr uint64_t kHashPrime = 1099511628211ULL;

uint64_t hashBytes(uint64_t seed, const void* data, size_t byteCount) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint64_t h = seed;
    size_t i = 0;
    while (i + sizeof(uint64_t) <= byteCount) {
        uint64_t word = 0;
        std::memcpy(&word, bytes + i, sizeof(word));
        h ^= word;
        h *= kHashPrime;
        i += sizeof(uint64_t);
    }
    while (i < byteCount) {
        h ^= bytes[i];
        h *= kHashPrime;
        i += 1;
    }
    return h;
}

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
    if (kind == BrushKind::ConicGradient) {
        return PrimitiveMode::RoundedConicGradient;
    }
    return PrimitiveMode::RoundedSolid;
}

Color evaluateTextGradientColor(const Brush& gradient, float factor) {
    const float t = std::clamp(factor, 0.0f, 1.0f);
    if (!gradient.hasMidStop) {
        return Color(
            gradient.startColor.r + (gradient.endColor.r - gradient.startColor.r) * t,
            gradient.startColor.g + (gradient.endColor.g - gradient.startColor.g) * t,
            gradient.startColor.b + (gradient.endColor.b - gradient.startColor.b) * t,
            gradient.startColor.a + (gradient.endColor.a - gradient.startColor.a) * t);
    }
    const float mid = std::clamp(gradient.midStop, 0.01f, 0.99f);
    if (t <= mid) {
        const float local = t / mid;
        return Color(
            gradient.startColor.r + (gradient.midColor.r - gradient.startColor.r) * local,
            gradient.startColor.g + (gradient.midColor.g - gradient.startColor.g) * local,
            gradient.startColor.b + (gradient.midColor.b - gradient.startColor.b) * local,
            gradient.startColor.a + (gradient.midColor.a - gradient.startColor.a) * local);
    }
    const float local = (t - mid) / (1.0f - mid);
    return Color(
        gradient.midColor.r + (gradient.endColor.r - gradient.midColor.r) * local,
        gradient.midColor.g + (gradient.endColor.g - gradient.midColor.g) * local,
        gradient.midColor.b + (gradient.endColor.b - gradient.midColor.b) * local,
        gradient.midColor.a + (gradient.endColor.a - gradient.midColor.a) * local);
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

void DrawList::setPixelScale(float scale) {
    _pixelScale = std::clamp(scale, 0.5f, 4.0f);
}

float DrawList::pixelScale() const {
    return _pixelScale;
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
        prototype.primaryColor = shadow.color.toRgba8();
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
    prototype.primaryColor = shadow.color.toRgba8();
    prototype.borderWidth = shadow.offset.x;
    prototype.gradientAngleRadians = shadow.offset.y;
    prototype.repeatPeriod = shadow.spread;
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

    if (style.secondaryShadow.isVisible()) {
        Shadow secondary = style.secondaryShadow;
        secondary.inset = false;
        secondary.color = secondary.color.withOpacity(opacity);
        addShadow(rect, secondary, style.radii);
    }

    if (style.outerShadow.isVisible()) {
        Shadow outer = style.outerShadow;
        outer.inset = false;
        outer.color = outer.color.withOpacity(opacity);
        addShadow(rect, outer, style.radii);
    }

    const Brush fill = style.background.withOpacity(opacity);
    const Color border = style.borderColor.withOpacity(opacity);
    const float borderTop = style.hasPerSideBorder
        ? std::max(0.0f, style.borderTop)
        : std::max(0.0f, style.borderWidth);
    const float borderRight = style.hasPerSideBorder
        ? std::max(0.0f, style.borderRight)
        : std::max(0.0f, style.borderWidth);
    const float borderBottom = style.hasPerSideBorder
        ? std::max(0.0f, style.borderBottom)
        : std::max(0.0f, style.borderWidth);
    const float borderLeft = style.hasPerSideBorder
        ? std::max(0.0f, style.borderLeft)
        : std::max(0.0f, style.borderWidth);
    const float borderWidth = std::max(
        std::max(borderTop, borderRight),
        std::max(borderBottom, borderLeft));
    const bool hasFill = fill.isVisible();
    const bool hasBorder = borderWidth > 0.0f && border.a > 0.0f;

    if (hasFill || hasBorder) {
        const CornerRadii clampedRadii = style.radii.clamped(rect.width, rect.height);
        const Rect quadBounds = expandRect(rect, kAntialiasMargin);
        const Vec2 center(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f);

        DrawVertex prototype;
        if (hasFill) {
            prototype.primaryColor = fill.startColor.toRgba8();
            prototype.midColor = fill.midColor.toRgba8();
            prototype.stop3Color = fill.stop3Color.toRgba8();
            prototype.stop4Color = fill.stop4Color.toRgba8();
            prototype.secondaryColor = fill.endColor.toRgba8();
            prototype.mode = static_cast<float>(brushToPrimitiveMode(fill.kind));
            prototype.gradientAngleRadians = fill.angleDegrees * (kPi / 180.0f);
            prototype.repeatPeriod = fill.repeating ? fill.repeatPeriod : 1.0f;
            prototype.gradientMidStop = fill.hasMidStop
                ? std::clamp(fill.midStop, 0.01f, 0.98f)
                : -1.0f;
            prototype.gradientStop3 = fill.stop3;
            prototype.gradientStop4 = fill.stop4;
        } else {
            prototype.primaryColor = 0u;
            prototype.midColor = 0u;
            prototype.stop3Color = 0u;
            prototype.stop4Color = 0u;
            prototype.secondaryColor = 0u;
            prototype.mode = static_cast<float>(PrimitiveMode::RoundedSolid);
            prototype.repeatPeriod = 1.0f;
            prototype.gradientMidStop = -1.0f;
            prototype.gradientStop3 = -1.0f;
            prototype.gradientStop4 = -1.0f;
        }

        prototype.borderColor = hasBorder ? border.toRgba8() : 0u;
        prototype.borderWidth = hasBorder ? borderWidth : 0.0f;
        if (hasBorder) {
            prototype.borderTop = borderTop;
            prototype.borderRight = borderRight;
            prototype.borderBottom = borderBottom;
            prototype.borderLeft = borderLeft;
        }
        prototype.rectHalfSize = Vec2(rect.width * 0.5f, rect.height * 0.5f);
        prototype.cornerRadii = clampedRadii;
        prototype.borderStyle = static_cast<float>(style.borderStyle);
        prototype.squircleFactor = style.squircle ? 1.0f : 0.0f;
        prototype.clipShape = static_cast<float>(style.clipShape);

        emitQuad(quadBounds, center, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), prototype, kNoTexture);
    }

    if (style.outlineWidth > 0.0f && style.outlineColor.a > 0.0f) {
        const float ringExpand = style.outlineOffset + style.outlineWidth;
        const Rect ringRect = expandRect(rect, ringExpand);
        const Color ringColor = style.outlineColor.withOpacity(opacity);
        if (!ringRect.isEmpty() && ringColor.a > 0.0f) {
            const CornerRadii ringRadii = adjustRadiiByDelta(style.radii, ringExpand)
                .clamped(ringRect.width, ringRect.height);
            const Rect quadBounds = expandRect(ringRect, kAntialiasMargin);
            const Vec2 center(
                ringRect.x + ringRect.width * 0.5f,
                ringRect.y + ringRect.height * 0.5f);

            DrawVertex ringProto;
            ringProto.primaryColor = 0u;
            ringProto.secondaryColor = 0u;
            ringProto.mode = static_cast<float>(PrimitiveMode::RoundedSolid);
            ringProto.borderColor = ringColor.toRgba8();
            ringProto.borderWidth = style.outlineWidth;
            ringProto.borderTop = style.outlineWidth;
            ringProto.borderRight = style.outlineWidth;
            ringProto.borderBottom = style.outlineWidth;
            ringProto.borderLeft = style.outlineWidth;
            ringProto.rectHalfSize = Vec2(ringRect.width * 0.5f, ringRect.height * 0.5f);
            ringProto.cornerRadii = ringRadii;
            ringProto.squircleFactor = style.squircle ? 1.0f : 0.0f;
            emitQuad(quadBounds, center, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), ringProto, kNoTexture);
        }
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
    TextureId textureId,
    const CornerRadii& radii) {
    if (rect.isEmpty() || tint.a <= 0.0f) {
        return;
    }

    DrawVertex prototype;
    prototype.primaryColor = tint.toRgba8();
    prototype.mode = static_cast<float>(PrimitiveMode::TexturedQuad);
    prototype.borderStyle = textureId == kFontAtlasTexture ? 1.0f : 0.0f;
    if (textureId != kFontAtlasTexture && !radii.isZero()) {
        prototype.rectHalfSize = Vec2(rect.width * 0.5f, rect.height * 0.5f);
        prototype.cornerRadii = radii.clamped(rect.width, rect.height);
    }
    const Vec2 center(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f);
    emitQuad(rect, center, uvMin, uvMax, prototype, textureId);
}

void DrawList::addNineSlice(
    const Rect& rect,
    TextureId textureId,
    float top,
    float right,
    float bottom,
    float left,
    const Vec2& textureSize,
    const Color& tint) {
    if (rect.isEmpty() || textureId == kNoTexture || tint.a <= 0.0f) {
        return;
    }

    const float dl = std::max(0.0f, left);
    const float dr = std::max(0.0f, right);
    const float dt = std::max(0.0f, top);
    const float db = std::max(0.0f, bottom);
    const float hScale = (dl + dr > rect.width && (dl + dr) > 0.0f) ? (rect.width / (dl + dr)) : 1.0f;
    const float vScale = (dt + db > rect.height && (dt + db) > 0.0f) ? (rect.height / (dt + db)) : 1.0f;
    const float xL = dl * hScale;
    const float xR = dr * hScale;
    const float yT = dt * vScale;
    const float yB = db * vScale;
    const float xMid = std::max(0.0f, rect.width - xL - xR);
    const float yMid = std::max(0.0f, rect.height - yT - yB);

    const float uL = textureSize.x > 0.0f ? std::clamp(dl / textureSize.x, 0.0f, 0.49f) : 0.3333f;
    const float uR = textureSize.x > 0.0f ? 1.0f - std::clamp(dr / textureSize.x, 0.0f, 0.49f) : 0.6667f;
    const float vT = textureSize.y > 0.0f ? std::clamp(dt / textureSize.y, 0.0f, 0.49f) : 0.3333f;
    const float vB = textureSize.y > 0.0f ? 1.0f - std::clamp(db / textureSize.y, 0.0f, 0.49f) : 0.6667f;

    const float xs[4] = {rect.x, rect.x + xL, rect.x + xL + xMid, rect.right()};
    const float ys[4] = {rect.y, rect.y + yT, rect.y + yT + yMid, rect.bottom()};
    const float us[4] = {0.0f, uL, std::max(uL, uR), 1.0f};
    const float vs[4] = {0.0f, vT, std::max(vT, vB), 1.0f};

    for (int row = 0; row < 3; row++) {
        const float ch = ys[row + 1] - ys[row];
        if (ch <= 0.01f) {
            continue;
        }
        for (int col = 0; col < 3; col++) {
            const float cw = xs[col + 1] - xs[col];
            if (cw <= 0.01f) {
                continue;
            }
            addTexturedRect(
                Rect(xs[col], ys[row], cw, ch),
                Vec2(us[col], vs[row]),
                Vec2(us[col + 1], vs[row + 1]),
                tint,
                textureId);
        }
    }
}

void DrawList::addTextLayout(
    const TextLayoutResult& layout,
    const Vec2& origin,
    const Color& color,
    const Shadow& textShadow) {
    TextStyle basicStyle;
    basicStyle.color = color;
    basicStyle.textShadow = textShadow;
    addTextLayout(layout, origin, basicStyle);
}

void DrawList::addTextLayout(
    const TextLayoutResult& layout,
    const Vec2& origin,
    const TextStyle& style) {
    if (layout.glyphs.empty()) {
        return;
    }

    if (style.textShadow.isVisible()) {
        const float blurPx = std::max(0.0f, style.textShadow.blur);
        const float spread = std::min(blurPx * 0.35f, 3.0f);
        static const Vec2 kBlurOffsets[4] = {
            Vec2(-1.0f, 0.0f),
            Vec2(1.0f, 0.0f),
            Vec2(0.0f, -1.0f),
            Vec2(0.0f, 1.0f)
        };
        const bool multiTap = blurPx > 0.5f;
        const Color centerColor = multiTap
            ? style.textShadow.color.withOpacity(0.42f)
            : style.textShadow.color;
        const Color ringColor = style.textShadow.color.withOpacity(0.18f);

        for (const PositionedGlyph& glyph : layout.glyphs) {
            if (!glyph.hasGeometry) {
                continue;
            }
            const Rect baseShadowQuad(
                origin.x + glyph.quad.x + style.textShadow.offset.x,
                origin.y + glyph.quad.y + style.textShadow.offset.y,
                glyph.quad.width,
                glyph.quad.height);
            if (multiTap) {
                for (int t = 0; t < 4; t++) {
                    const Rect tapQuad(
                        baseShadowQuad.x + kBlurOffsets[t].x * spread,
                        baseShadowQuad.y + kBlurOffsets[t].y * spread,
                        baseShadowQuad.width,
                        baseShadowQuad.height);
                    addTexturedRect(
                        tapQuad,
                        glyph.uvMin,
                        glyph.uvMax,
                        ringColor,
                        kFontAtlasTexture);
                }
            }
            addTexturedRect(
                baseShadowQuad,
                glyph.uvMin,
                glyph.uvMax,
                centerColor,
                kFontAtlasTexture);
        }
    }

    const bool hasGradient = style.gradientFill.isVisible();
    if (!hasGradient && style.color.a <= 0.0f) {
        return;
    }

    const float snapScale = _pixelScale;
    const float invSnapScale = 1.0f / snapScale;
    const float totalWidth = std::max(1.0f, layout.measuredSize.x);
    for (const PositionedGlyph& glyph : layout.glyphs) {
        if (!glyph.hasGeometry) {
            continue;
        }
        const float snappedX = std::round((origin.x + glyph.quad.x) * snapScale) * invSnapScale;
        const float snappedY = std::round((origin.y + glyph.quad.y) * snapScale) * invSnapScale;
        const Rect glyphQuad(
            snappedX,
            snappedY,
            glyph.quad.width,
            glyph.quad.height);
        Color glyphTint = style.color;
        if (glyph.hasOverrideColor) {
            const uint32_t c = glyph.overrideRgba8;
            glyphTint = Color(
                static_cast<float>((c >> 24) & 0xFFu) / 255.0f,
                static_cast<float>((c >> 16) & 0xFFu) / 255.0f,
                static_cast<float>((c >> 8) & 0xFFu) / 255.0f,
                (static_cast<float>(c & 0xFFu) / 255.0f) * style.color.a);
        } else if (hasGradient) {
            const float centerFactor = (glyph.quad.x + glyph.quad.width * 0.5f) / totalWidth;
            glyphTint = evaluateTextGradientColor(style.gradientFill, centerFactor);
        }
        addTexturedRect(glyphQuad, glyph.uvMin, glyph.uvMax, glyphTint, kFontAtlasTexture);
    }

    if (style.decoration != TextDecoration::None) {
        const Color decoColor = style.hasDecorationColor
            ? style.decorationColor
            : (hasGradient ? style.gradientFill.startColor : style.color);
        const float thick = std::max(0.5f, style.decorationThickness);
        for (const TextLineSpan& line : layout.lines) {
            if (line.width <= 0.0f) {
                continue;
            }
            const float lineX = origin.x + line.x;
            const float lineY = style.decoration == TextDecoration::Underline
                ? origin.y + line.baselineY + style.underlineOffset
                : origin.y + line.baselineY - line.ascent * 0.32f;
            if (style.decorationStyle == TextDecorationStyle::Solid) {
                addFilledRect(Rect(lineX, lineY, line.width, thick), decoColor);
            } else if (style.decorationStyle == TextDecorationStyle::Dashed) {
                const float dashW = std::max(4.0f, thick * 3.0f);
                const float gapW = std::max(3.0f, thick * 2.0f);
                for (float dx = 0.0f; dx < line.width; dx += dashW + gapW) {
                    const float w = std::min(dashW, line.width - dx);
                    addFilledRect(Rect(lineX + dx, lineY, w, thick), decoColor);
                }
            } else if (style.decorationStyle == TextDecorationStyle::Dotted) {
                const float dotW = std::max(1.5f, thick);
                const float stepW = dotW * 2.4f;
                const CornerRadii dotRadii(dotW * 0.5f);
                for (float dx = 0.0f; dx < line.width; dx += stepW) {
                    addFilledRect(Rect(lineX + dx, lineY, dotW, dotW), decoColor, dotRadii);
                }
            } else {
                const float segW = std::max(3.0f, thick * 2.0f);
                const float amp = std::max(1.5f, thick * 1.1f);
                for (float dx = 0.0f; dx < line.width; dx += segW) {
                    const float nextDx = std::min(line.width, dx + segW);
                    const float phase0 = std::sin((dx / segW) * 1.5707963f);
                    const float phase1 = std::sin((nextDx / segW) * 1.5707963f);
                    const float y0 = lineY + phase0 * amp;
                    const float y1 = lineY + phase1 * amp;
                    const float minY = std::min(y0, y1);
                    const float segH = std::max(thick, std::fabs(y1 - y0) + thick);
                    addFilledRect(Rect(lineX + dx, minY, nextDx - dx, segH), decoColor);
                }
            }
        }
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

void DrawList::addPolyline(
    std::span<const Vec2> points,
    float thickness,
    const Color& color,
    bool closed) {
    if (points.size() < 2 || thickness <= 0.0f || color.a <= 0.0f) {
        return;
    }

    const float halfWidth = thickness * 0.5f;
    const Transform2D xform = currentTransform();
    const size_t segCount = closed ? points.size() : (points.size() - 1);

    auto makeVertex = [&](const Vec2& pos) -> DrawVertex {
        DrawVertex v;
        v.position = xform.isIdentity() ? pos : xform.apply(pos);
        v.primaryColor = color.toRgba8();
        v.mode = static_cast<float>(PrimitiveMode::TexturedQuad);
        return v;
    };

    for (size_t i = 0; i < segCount; i++) {
        const Vec2 a = points[i];
        const Vec2 b = points[(i + 1) % points.size()];
        const Vec2 delta = b - a;
        const float len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        if (len < 0.001f) {
            continue;
        }
        const Vec2 normal(-delta.y / len * halfWidth, delta.x / len * halfWidth);

        const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());
        _vertices.push_back(makeVertex(a - normal));
        _vertices.push_back(makeVertex(b - normal));
        _vertices.push_back(makeVertex(b + normal));
        _vertices.push_back(makeVertex(a + normal));

        _indices.push_back(baseVertex + 0);
        _indices.push_back(baseVertex + 1);
        _indices.push_back(baseVertex + 2);
        _indices.push_back(baseVertex + 0);
        _indices.push_back(baseVertex + 2);
        _indices.push_back(baseVertex + 3);
        appendIndicesForCurrentBatch(6, kNoTexture);

        if (i > 0 || closed) {
            const uint32_t capBase = static_cast<uint32_t>(_vertices.size());
            const int capSegs = 6;
            _vertices.push_back(makeVertex(a));
            for (int c = 0; c <= capSegs; c++) {
                const float angle = (kPi * 2.0f * static_cast<float>(c)) / static_cast<float>(capSegs);
                _vertices.push_back(makeVertex(Vec2(
                    a.x + std::cos(angle) * halfWidth,
                    a.y + std::sin(angle) * halfWidth)));
            }
            for (int c = 0; c < capSegs; c++) {
                _indices.push_back(capBase);
                _indices.push_back(capBase + 1 + static_cast<uint32_t>(c));
                _indices.push_back(capBase + 2 + static_cast<uint32_t>(c));
            }
            appendIndicesForCurrentBatch(static_cast<uint32_t>(capSegs * 3), kNoTexture);
        }
    }
}

void DrawList::addPolygonFill(std::span<const Vec2> points, const Color& color) {
    if (points.size() < 3 || color.a <= 0.0f) {
        return;
    }

    std::vector<Vec2> poly(points.begin(), points.end());
    if (poly.size() >= 2 &&
        std::fabs(poly.front().x - poly.back().x) < 0.001f &&
        std::fabs(poly.front().y - poly.back().y) < 0.001f) {
        poly.pop_back();
    }
    if (poly.size() < 3) {
        return;
    }

    double signedArea = 0.0;
    for (size_t i = 0; i < poly.size(); i++) {
        const Vec2& p0 = poly[i];
        const Vec2& p1 = poly[(i + 1) % poly.size()];
        signedArea += static_cast<double>(p0.x) * p1.y - static_cast<double>(p1.x) * p0.y;
    }
    if (signedArea < 0.0) {
        std::reverse(poly.begin(), poly.end());
    }

    const Transform2D xform = currentTransform();
    const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());
    for (const Vec2& p : poly) {
        DrawVertex v;
        v.position = xform.isIdentity() ? p : xform.apply(p);
        v.primaryColor = color.toRgba8();
        v.mode = static_cast<float>(PrimitiveMode::TexturedQuad);
        _vertices.push_back(v);
    }

    auto cross2D = [](const Vec2& a, const Vec2& b, const Vec2& c) -> float {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    };
    auto pointInTri = [&](const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) -> bool {
        const float c1 = cross2D(a, b, p);
        const float c2 = cross2D(b, c, p);
        const float c3 = cross2D(c, a, p);
        return c1 >= -0.0001f && c2 >= -0.0001f && c3 >= -0.0001f;
    };

    std::vector<uint32_t> remaining(poly.size());
    for (size_t i = 0; i < poly.size(); i++) {
        remaining[i] = static_cast<uint32_t>(i);
    }

    uint32_t addedIndices = 0;
    size_t guard = remaining.size() * remaining.size() + 4;
    size_t cursor = 0;
    while (remaining.size() > 3 && guard > 0) {
        guard -= 1;
        const size_t count = remaining.size();
        const uint32_t iPrev = remaining[(cursor + count - 1) % count];
        const uint32_t iCurr = remaining[cursor % count];
        const uint32_t iNext = remaining[(cursor + 1) % count];

        const Vec2& a = poly[iPrev];
        const Vec2& b = poly[iCurr];
        const Vec2& c = poly[iNext];
        if (cross2D(a, b, c) > 0.00001f) {
            bool containsOther = false;
            for (size_t k = 0; k < count; k++) {
                const uint32_t testIdx = remaining[k];
                if (testIdx == iPrev || testIdx == iCurr || testIdx == iNext) {
                    continue;
                }
                if (pointInTri(poly[testIdx], a, b, c)) {
                    containsOther = true;
                    break;
                }
            }
            if (!containsOther) {
                _indices.push_back(baseVertex + iPrev);
                _indices.push_back(baseVertex + iCurr);
                _indices.push_back(baseVertex + iNext);
                addedIndices += 3;
                remaining.erase(remaining.begin() + static_cast<ptrdiff_t>(cursor % count));
                if (cursor >= remaining.size()) {
                    cursor = 0;
                }
                continue;
            }
        }
        cursor = (cursor + 1) % remaining.size();
    }

    if (remaining.size() == 3) {
        _indices.push_back(baseVertex + remaining[0]);
        _indices.push_back(baseVertex + remaining[1]);
        _indices.push_back(baseVertex + remaining[2]);
        addedIndices += 3;
    }

    if (addedIndices > 0) {
        appendIndicesForCurrentBatch(addedIndices, kNoTexture);
    }
}

void DrawList::addArcStroke(
    const Vec2& center,
    float radius,
    float startAngleRadians,
    float sweepRadians,
    float thickness,
    const Color& color,
    int segments) {
    if (radius <= 0.0f || thickness <= 0.0f || color.a <= 0.0f || segments < 4) {
        return;
    }
    if (std::fabs(sweepRadians) < 0.001f) {
        return;
    }

    const float halfThickness = thickness * 0.5f;
    const float innerR = std::max(0.0f, radius - halfThickness);
    const float outerR = radius + halfThickness;
    const Transform2D xform = currentTransform();
    const uint32_t baseVertex = static_cast<uint32_t>(_vertices.size());

    for (int i = 0; i <= segments; i++) {
        const float t = static_cast<float>(i) / static_cast<float>(segments);
        const float angle = startAngleRadians + sweepRadians * t;
        const float cs = std::cos(angle);
        const float sn = std::sin(angle);

        DrawVertex outerV;
        const Vec2 outerPt(center.x + cs * outerR, center.y + sn * outerR);
        outerV.position = xform.isIdentity() ? outerPt : xform.apply(outerPt);
        outerV.primaryColor = color.toRgba8();
        outerV.mode = static_cast<float>(PrimitiveMode::TexturedQuad);

        DrawVertex innerV;
        const Vec2 innerPt(center.x + cs * innerR, center.y + sn * innerR);
        innerV.position = xform.isIdentity() ? innerPt : xform.apply(innerPt);
        innerV.primaryColor = color.toRgba8();
        innerV.mode = static_cast<float>(PrimitiveMode::TexturedQuad);

        _vertices.push_back(outerV);
        _vertices.push_back(innerV);
    }

    for (int i = 0; i < segments; i++) {
        const uint32_t v0 = baseVertex + static_cast<uint32_t>(i * 2);
        const uint32_t v1 = v0 + 1;
        const uint32_t v2 = v0 + 2;
        const uint32_t v3 = v0 + 3;
        _indices.push_back(v0);
        _indices.push_back(v2);
        _indices.push_back(v1);
        _indices.push_back(v1);
        _indices.push_back(v2);
        _indices.push_back(v3);
    }

    appendIndicesForCurrentBatch(static_cast<uint32_t>(segments * 6), kNoTexture);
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

uint64_t DrawList::frameHash() const {
    static_assert(sizeof(DrawVertex) == 136, "DrawVertex must remain tightly packed");
    uint64_t h = kHashOffset;
    const uint64_t counts[3] = {
        static_cast<uint64_t>(_vertices.size()),
        static_cast<uint64_t>(_indices.size()),
        static_cast<uint64_t>(_commands.size())
    };
    h = hashBytes(h, counts, sizeof(counts));
    if (!_vertices.empty()) {
        h = hashBytes(h, _vertices.data(), _vertices.size() * sizeof(DrawVertex));
    }
    if (!_indices.empty()) {
        h = hashBytes(h, _indices.data(), _indices.size() * sizeof(uint32_t));
    }
    for (const DrawCommand& cmd : _commands) {
        const uint32_t kind = static_cast<uint32_t>(cmd.kind);
        h = hashBytes(h, &kind, sizeof(kind));
        h = hashBytes(h, &cmd.indexOffset, sizeof(cmd.indexOffset));
        h = hashBytes(h, &cmd.indexCount, sizeof(cmd.indexCount));
        h = hashBytes(h, &cmd.vertexOffset, sizeof(cmd.vertexOffset));
        h = hashBytes(h, &cmd.clipRect, sizeof(cmd.clipRect));
        h = hashBytes(h, &cmd.textureId, sizeof(cmd.textureId));
        if (cmd.kind != DrawCommandKind::Triangles) {
            h = hashBytes(h, &cmd.effect.bounds, sizeof(cmd.effect.bounds));
            h = hashBytes(h, &cmd.effect.radii, sizeof(cmd.effect.radii));
            h = hashBytes(h, &cmd.effect.blurRadius, sizeof(cmd.effect.blurRadius));
            h = hashBytes(h, &cmd.effect.opacity, sizeof(cmd.effect.opacity));
            h = hashBytes(h, &cmd.effect.clipShape, sizeof(cmd.effect.clipShape));
            h = hashBytes(h, &cmd.effect.blendMode, sizeof(cmd.effect.blendMode));
        }
    }
    return h == 0 ? 1 : h;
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
