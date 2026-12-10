#pragma once

#include "Geometry/CornerRadii.h"
#include "Geometry/Rect.h"

#include <cstdint>

namespace holo {

using TextureId = uint64_t;
inline constexpr TextureId kNoTexture = 0;

enum class DrawCommandKind : uint8_t {
    Triangles = 0,
    BackdropBlur = 1,
    PushLayer = 2,
    PopLayer = 3
};

struct LayerEffectParams {
    Rect bounds;
    CornerRadii radii;
    float opacity = 1.0f;
    float blurRadius = 0.0f;
    float brightness = 1.0f;
    float grayscale = 0.0f;

    constexpr bool requiresIsolation(bool hasChildren) const {
        const bool hasFilter = blurRadius > 0.01f ||
            (brightness < 0.999f || brightness > 1.001f) ||
            grayscale > 0.001f;
        const bool hasGroupOpacity = hasChildren && opacity < 0.999f;
        return hasFilter || hasGroupOpacity;
    }
};

struct DrawCommand {
    DrawCommandKind kind = DrawCommandKind::Triangles;
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    uint32_t vertexOffset = 0;
    Rect clipRect;
    TextureId textureId = kNoTexture;
    LayerEffectParams effect;
};

}
