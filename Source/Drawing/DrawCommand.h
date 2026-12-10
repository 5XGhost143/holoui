#pragma once

#include "Geometry/Rect.h"

#include <cstdint>

namespace holo {

using TextureId = uint64_t;
inline constexpr TextureId kNoTexture = 0;

struct DrawCommand {
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    uint32_t vertexOffset = 0;
    Rect clipRect;
    TextureId textureId = kNoTexture;
};

}
