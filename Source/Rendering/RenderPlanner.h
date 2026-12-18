#pragma once

#include "Drawing/DrawCommand.h"
#include "Drawing/DrawList.h"
#include "Drawing/DrawVertex.h"
#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Text/FontAtlas.h"

#include <cstdint>
#include <span>
#include <vector>

namespace holo {
inline constexpr uint32_t kMainRenderTarget = 0u;
inline constexpr uint32_t kNoBackdropTarget = 0xFFFFFFFEu;
inline constexpr uint32_t kUserBackdropTarget = 0xFFFFFFFFu;

struct EffectVertex {
    Vec2 position;
    Vec2 uv;
};

struct EffectConstants {
    float viewportAndPad[4] = {};
    float modeAndStep[4] = {};
    float colorAdjust[4] = {};
    float maskBox[4] = {};
    float maskRadii[4] = {};
    float filterAdjust[4] = {};
    float effectExtra[4] = {};
};

struct RenderTargetSpec {
    int width = 0;
    int height = 0;
    bool halfResolution = false;
};

enum class RenderStepKind : uint8_t {
    BeginTarget = 0,
    DrawBatch = 1,
    CopyBackdrop = 2,
    EffectQuad = 3
};

enum class EffectQuadMode : uint8_t {
    BlurPass = 0,
    CompositeLayer = 1,
    CompositeBackdrop = 2
};

struct RenderStep {
    RenderStepKind kind = RenderStepKind::DrawBatch;
    EffectQuadMode effectMode = EffectQuadMode::BlurPass;

    uint32_t targetIndex = kMainRenderTarget;
    uint32_t sourceTargetIndex = kMainRenderTarget;
    uint32_t backdropTargetIndex = kNoBackdropTarget;
    bool clearTarget = false;
    int targetWidth = 0;
    int targetHeight = 0;
    BlendMode blendMode = BlendMode::Normal;

    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    uint32_t effectVertexOffset = 0;
    TextureId textureId = kNoTexture;

    bool hasClip = false;
    Rect clipRect;
    EffectConstants effectConstants;
};

struct RenderPlan {
    int viewportWidth = 0;
    int viewportHeight = 0;
    Vec2 logicalViewport;

    bool hasAtlasData = false;
    int atlasWidth = 0;
    int atlasHeight = 0;
    uint64_t atlasRevision = 0;
    std::span<const uint8_t> atlasPixelsR8;

    uint64_t geometryHash = 0;
    std::span<const DrawVertex> uiVertices;
    std::span<const uint32_t> uiIndices;

    std::vector<RenderTargetSpec> offscreenTargets;
    std::vector<EffectVertex> effectVertices;
    std::vector<RenderStep> steps;

    void clear();
};

struct RenderPlannerOptions {
    int framebufferWidth = 0;
    int framebufferHeight = 0;
    bool flipFramebufferUvY = false;
    bool supportsMainTargetCopy = true;
    bool deferMainTargetEffects = false;
    bool hasUserBackdrop = false;
    bool userBackdropBottomLeftOrigin = true;
};

class RenderPlanner {
public:
    static void build(
        const DrawList& drawList,
        const FontAtlas& atlas,
        const Vec2& viewport,
        const RenderPlannerOptions& options,
        RenderPlan& outPlan);
};
}
