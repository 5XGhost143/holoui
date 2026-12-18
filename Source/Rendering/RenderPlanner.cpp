#include "Rendering/RenderPlanner.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace holo {
namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinBlurRadius = 0.01f;
constexpr float kHalfResBlurThreshold = 3.0f;
constexpr float kBlurPadMultiplier = 2.0f;
constexpr uint32_t kInvalidTargetIndex = 0xFFFFFFFEu;

struct ActiveLayerState {
    uint32_t targetIndex = kInvalidTargetIndex;
    LayerEffectParams params;
    Rect clipRect;
};

class TargetPool {
public:
    TargetPool(int viewportW, int viewportH, std::vector<RenderTargetSpec>& outTargets)
        : _viewportW(viewportW), _viewportH(viewportH), _targets(outTargets) {
    }

    uint32_t acquireLayer() {
        for (size_t i = 0; i < _layerSlots.size(); i++) {
            if (!_layerInUse[i]) {
                _layerInUse[i] = true;
                return _layerSlots[i];
            }
        }
        const uint32_t targetIdx = addTarget(_viewportW, _viewportH, false);
        _layerSlots.push_back(targetIdx);
        _layerInUse.push_back(true);
        return targetIdx;
    }

    void releaseLayer(uint32_t targetIdx) {
        for (size_t i = 0; i < _layerSlots.size(); i++) {
            if (_layerSlots[i] == targetIdx) {
                _layerInUse[i] = false;
                return;
            }
        }
    }

    uint32_t ensureBackdropCopy() {
        if (_backdropCopy == kInvalidTargetIndex) {
            _backdropCopy = addTarget(_viewportW, _viewportH, false);
        }
        return _backdropCopy;
    }

    void acquireBlurPair(
        bool halfRes,
        bool preserveOutput,
        uint32_t& outPing,
        uint32_t& outPong,
        int& outW,
        int& outH) {
        if (halfRes) {
            outW = std::max(1, (_viewportW + 1) / 2);
            outH = std::max(1, (_viewportH + 1) / 2);
            if (_halfPing == kInvalidTargetIndex) {
                _halfPing = addTarget(outW, outH, true);
            }
            outPing = _halfPing;
            if (preserveOutput) {
                outPong = addTarget(outW, outH, true);
            } else {
                if (_halfPong == kInvalidTargetIndex) {
                    _halfPong = addTarget(outW, outH, true);
                }
                outPong = _halfPong;
            }
            return;
        }
        outW = _viewportW;
        outH = _viewportH;
        if (_fullPing == kInvalidTargetIndex) {
            _fullPing = addTarget(outW, outH, false);
        }
        outPing = _fullPing;
        if (preserveOutput) {
            outPong = addTarget(outW, outH, false);
        } else {
            if (_fullPong == kInvalidTargetIndex) {
                _fullPong = addTarget(outW, outH, false);
            }
            outPong = _fullPong;
        }
    }

private:
    uint32_t addTarget(int width, int height, bool halfRes) {
        _targets.push_back(RenderTargetSpec{width, height, halfRes});
        return static_cast<uint32_t>(_targets.size());
    }

    int _viewportW = 0;
    int _viewportH = 0;
    std::vector<RenderTargetSpec>& _targets;
    std::vector<uint32_t> _layerSlots;
    std::vector<bool> _layerInUse;
    uint32_t _backdropCopy = kInvalidTargetIndex;
    uint32_t _fullPing = kInvalidTargetIndex;
    uint32_t _fullPong = kInvalidTargetIndex;
    uint32_t _halfPing = kInvalidTargetIndex;
    uint32_t _halfPong = kInvalidTargetIndex;
};

void computeUvs(
    const Rect& rect,
    int sourceW,
    int sourceH,
    bool bottomLeftOrigin,
    Vec2& outUvMin,
    Vec2& outUvMax) {
    const float invW = 1.0f / static_cast<float>(std::max(1, sourceW));
    const float invH = 1.0f / static_cast<float>(std::max(1, sourceH));
    outUvMin = Vec2(
        rect.x * invW,
        bottomLeftOrigin ? (1.0f - rect.y * invH) : (rect.y * invH));
    outUvMax = Vec2(
        rect.right() * invW,
        bottomLeftOrigin ? (1.0f - rect.bottom() * invH) : (rect.bottom() * invH));
}

uint32_t appendQuadVertices(
    std::vector<EffectVertex>& vertices,
    const Rect& dstRect,
    const Vec2& uvMin,
    const Vec2& uvMax) {
    const uint32_t offset = static_cast<uint32_t>(vertices.size());
    const float x0 = dstRect.x;
    const float y0 = dstRect.y;
    const float x1 = dstRect.right();
    const float y1 = dstRect.bottom();

    vertices.push_back(EffectVertex{Vec2(x0, y0), Vec2(uvMin.x, uvMin.y)});
    vertices.push_back(EffectVertex{Vec2(x1, y0), Vec2(uvMax.x, uvMin.y)});
    vertices.push_back(EffectVertex{Vec2(x1, y1), Vec2(uvMax.x, uvMax.y)});
    vertices.push_back(EffectVertex{Vec2(x0, y0), Vec2(uvMin.x, uvMin.y)});
    vertices.push_back(EffectVertex{Vec2(x1, y1), Vec2(uvMax.x, uvMax.y)});
    vertices.push_back(EffectVertex{Vec2(x0, y1), Vec2(uvMin.x, uvMax.y)});
    return offset;
}

EffectConstants makeBlurConstants(
    int targetW,
    int targetH,
    float stepX,
    float stepY,
    float blurRadius) {
    EffectConstants c{};
    c.viewportAndPad[0] = static_cast<float>(targetW);
    c.viewportAndPad[1] = static_cast<float>(targetH);
    c.modeAndStep[0] = 0.0f;
    c.modeAndStep[1] = stepX;
    c.modeAndStep[2] = stepY;
    c.modeAndStep[3] = blurRadius;
    c.filterAdjust[0] = 1.0f;
    c.filterAdjust[1] = 1.0f;
    return c;
}

EffectConstants makeCompositeConstants(
    int viewportW,
    int viewportH,
    const LayerEffectParams& params,
    bool hasBackdrop,
    bool flipBackdropUvY) {
    EffectConstants c{};
    c.viewportAndPad[0] = static_cast<float>(viewportW);
    c.viewportAndPad[1] = static_cast<float>(viewportH);
    c.viewportAndPad[2] = hasBackdrop ? static_cast<float>(params.blendMode) : 0.0f;
    c.viewportAndPad[3] = flipBackdropUvY ? 1.0f : 0.0f;
    c.modeAndStep[0] = 1.0f;
    c.colorAdjust[0] = params.brightness;
    c.colorAdjust[1] = params.grayscale;
    c.colorAdjust[2] = params.opacity;
    c.colorAdjust[3] = 0.0f;
    c.maskBox[0] = params.bounds.x + params.bounds.width * 0.5f;
    c.maskBox[1] = params.bounds.y + params.bounds.height * 0.5f;
    c.maskBox[2] = params.bounds.width * 0.5f;
    c.maskBox[3] = params.bounds.height * 0.5f;
    c.maskRadii[0] = params.radii.topLeft;
    c.maskRadii[1] = params.radii.topRight;
    c.maskRadii[2] = params.radii.bottomRight;
    c.maskRadii[3] = params.radii.bottomLeft;
    c.filterAdjust[0] = params.saturate;
    c.filterAdjust[1] = params.contrast;
    c.filterAdjust[2] = params.hueRotateDegrees * (kPi / 180.0f);
    c.filterAdjust[3] = params.sepia;
    c.effectExtra[0] = params.invert;
    c.effectExtra[1] = params.maskFadeTop;
    c.effectExtra[2] = params.maskFadeBottom;
    c.effectExtra[3] = static_cast<float>(params.clipShape);
    return c;
}

EffectConstants makeBackdropCompositeConstants(
    int viewportW,
    int viewportH,
    const LayerEffectParams& params) {
    EffectConstants c{};
    c.viewportAndPad[0] = static_cast<float>(viewportW);
    c.viewportAndPad[1] = static_cast<float>(viewportH);
    c.modeAndStep[0] = 1.0f;
    c.colorAdjust[0] = 1.0f;
    c.colorAdjust[1] = 0.0f;
    c.colorAdjust[2] = 1.0f;
    c.colorAdjust[3] = 1.0f;
    c.maskBox[0] = params.bounds.x + params.bounds.width * 0.5f;
    c.maskBox[1] = params.bounds.y + params.bounds.height * 0.5f;
    c.maskBox[2] = params.bounds.width * 0.5f;
    c.maskBox[3] = params.bounds.height * 0.5f;
    c.maskRadii[0] = params.radii.topLeft;
    c.maskRadii[1] = params.radii.topRight;
    c.maskRadii[2] = params.radii.bottomRight;
    c.maskRadii[3] = params.radii.bottomLeft;
    c.filterAdjust[0] = 1.0f;
    c.filterAdjust[1] = 1.0f;
    return c;
}

uint32_t emitTwoPassBlur(
    RenderPlan& plan,
    TargetPool& pool,
    uint32_t sourceTarget,
    bool sourceBottomLeftOrigin,
    const Rect& region,
    float blurRadius,
    int viewportW,
    int viewportH,
    bool flipFramebufferUvY,
    bool preserveOutput) {
    const bool halfRes = blurRadius > kHalfResBlurThreshold;
    uint32_t pingTarget = kInvalidTargetIndex;
    uint32_t pongTarget = kInvalidTargetIndex;
    int blurW = 0;
    int blurH = 0;
    pool.acquireBlurPair(halfRes, preserveOutput, pingTarget, pongTarget, blurW, blurH);

    const float scaleX = static_cast<float>(blurW) / static_cast<float>(viewportW);
    const float scaleY = static_cast<float>(blurH) / static_cast<float>(viewportH);
    const Rect dstRegion(
        region.x * scaleX,
        region.y * scaleY,
        region.width * scaleX,
        region.height * scaleY);
    const float effectiveRadius = halfRes ? (blurRadius * 0.5f) : blurRadius;
    const float stepX = 1.0f / static_cast<float>(blurW);
    const float stepY = 1.0f / static_cast<float>(blurH);

    Vec2 srcUvMin;
    Vec2 srcUvMax;
    computeUvs(region, viewportW, viewportH, sourceBottomLeftOrigin, srcUvMin, srcUvMax);

    RenderStep beginPing;
    beginPing.kind = RenderStepKind::BeginTarget;
    beginPing.targetIndex = pingTarget;
    beginPing.clearTarget = true;
    beginPing.targetWidth = blurW;
    beginPing.targetHeight = blurH;
    plan.steps.push_back(beginPing);

    RenderStep blurHStep;
    blurHStep.kind = RenderStepKind::EffectQuad;
    blurHStep.effectMode = EffectQuadMode::BlurPass;
    blurHStep.sourceTargetIndex = sourceTarget;
    blurHStep.effectVertexOffset = appendQuadVertices(plan.effectVertices, dstRegion, srcUvMin, srcUvMax);
    blurHStep.hasClip = true;
    blurHStep.clipRect = dstRegion;
    blurHStep.effectConstants = makeBlurConstants(blurW, blurH, stepX, 0.0f, effectiveRadius);
    plan.steps.push_back(blurHStep);

    Vec2 pingUvMin;
    Vec2 pingUvMax;
    computeUvs(dstRegion, blurW, blurH, flipFramebufferUvY, pingUvMin, pingUvMax);

    RenderStep beginPong;
    beginPong.kind = RenderStepKind::BeginTarget;
    beginPong.targetIndex = pongTarget;
    beginPong.clearTarget = true;
    beginPong.targetWidth = blurW;
    beginPong.targetHeight = blurH;
    plan.steps.push_back(beginPong);

    RenderStep blurVStep;
    blurVStep.kind = RenderStepKind::EffectQuad;
    blurVStep.effectMode = EffectQuadMode::BlurPass;
    blurVStep.sourceTargetIndex = pingTarget;
    blurVStep.effectVertexOffset = appendQuadVertices(plan.effectVertices, dstRegion, pingUvMin, pingUvMax);
    blurVStep.hasClip = true;
    blurVStep.clipRect = dstRegion;
    blurVStep.effectConstants = makeBlurConstants(blurW, blurH, 0.0f, stepY, effectiveRadius);
    plan.steps.push_back(blurVStep);

    return pongTarget;
}
}

void RenderPlan::clear() {
    viewportWidth = 0;
    viewportHeight = 0;
    logicalViewport = Vec2();
    hasAtlasData = false;
    atlasWidth = 0;
    atlasHeight = 0;
    atlasRevision = 0;
    atlasPixelsR8 = {};
    geometryHash = 0;
    uiVertices = {};
    uiIndices = {};
    offscreenTargets.clear();
    effectVertices.clear();
    steps.clear();
}

void RenderPlanner::build(
    const DrawList& drawList,
    const FontAtlas& atlas,
    const Vec2& viewport,
    const RenderPlannerOptions& options,
    RenderPlan& outPlan) {
    outPlan.clear();

    const int logicalIntW = std::max(0, static_cast<int>(std::lround(viewport.x)));
    const int logicalIntH = std::max(0, static_cast<int>(std::lround(viewport.y)));
    const int viewportW = options.framebufferWidth > 0 ? options.framebufferWidth : logicalIntW;
    const int viewportH = options.framebufferHeight > 0 ? options.framebufferHeight : logicalIntH;
    outPlan.viewportWidth = viewportW;
    outPlan.viewportHeight = viewportH;
    outPlan.logicalViewport = viewport.x > 0.0f && viewport.y > 0.0f
        ? viewport
        : Vec2(static_cast<float>(viewportW), static_cast<float>(viewportH));

    outPlan.atlasWidth = atlas.atlasWidth();
    outPlan.atlasHeight = atlas.atlasHeight();
    outPlan.atlasRevision = atlas.revision();
    outPlan.atlasPixelsR8 = atlas.pixelsR8();
    outPlan.hasAtlasData = !outPlan.atlasPixelsR8.empty();

    outPlan.uiVertices = drawList.vertices();
    outPlan.uiIndices = drawList.indices();
    outPlan.geometryHash = drawList.frameHash();

    if (viewportW <= 0 || viewportH <= 0 || outPlan.logicalViewport.x <= 0.0f ||
        outPlan.logicalViewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    const float fbScaleX = static_cast<float>(viewportW) / outPlan.logicalViewport.x;
    const float fbScaleY = static_cast<float>(viewportH) / outPlan.logicalViewport.y;
    const float fbScaleUniform = (fbScaleX + fbScaleY) * 0.5f;
    const auto toPhysicalRect = [fbScaleX, fbScaleY](const Rect& r) {
        return Rect(r.x * fbScaleX, r.y * fbScaleY, r.width * fbScaleX, r.height * fbScaleY);
    };
    const auto toPhysicalParams = [fbScaleX, fbScaleY, fbScaleUniform](const LayerEffectParams& p) {
        LayerEffectParams scaled = p;
        scaled.bounds = Rect(
            p.bounds.x * fbScaleX,
            p.bounds.y * fbScaleY,
            p.bounds.width * fbScaleX,
            p.bounds.height * fbScaleY);
        scaled.blurRadius = p.blurRadius * fbScaleUniform;
        scaled.radii = CornerRadii(
            p.radii.topLeft * fbScaleUniform,
            p.radii.topRight * fbScaleUniform,
            p.radii.bottomRight * fbScaleUniform,
            p.radii.bottomLeft * fbScaleUniform);
        return scaled;
    };

    const Rect fullViewport(0.0f, 0.0f, static_cast<float>(viewportW), static_cast<float>(viewportH));
    TargetPool pool(viewportW, viewportH, outPlan.offscreenTargets);
    std::vector<ActiveLayerState> layerStack;

    auto currentTargetIndex = [&]() -> uint32_t {
        return layerStack.empty() ? kMainRenderTarget : layerStack.back().targetIndex;
    };

    RenderStep startMain;
    startMain.kind = RenderStepKind::BeginTarget;
    startMain.targetIndex = kMainRenderTarget;
    startMain.clearTarget = false;
    startMain.targetWidth = viewportW;
    startMain.targetHeight = viewportH;
    outPlan.steps.push_back(startMain);

    for (const DrawCommand& command : drawList.commands()) {
        if (command.kind == DrawCommandKind::PushLayer) {
            const uint32_t layerTarget = pool.acquireLayer();
            layerStack.push_back(ActiveLayerState{
                layerTarget,
                toPhysicalParams(command.effect),
                toPhysicalRect(command.clipRect)
            });

            RenderStep beginLayer;
            beginLayer.kind = RenderStepKind::BeginTarget;
            beginLayer.targetIndex = layerTarget;
            beginLayer.clearTarget = true;
            beginLayer.targetWidth = viewportW;
            beginLayer.targetHeight = viewportH;
            outPlan.steps.push_back(beginLayer);
            continue;
        }

        if (command.kind == DrawCommandKind::PopLayer) {
            if (layerStack.empty()) {
                continue;
            }
            const ActiveLayerState finished = layerStack.back();
            layerStack.pop_back();

            const Rect compositeBounds = finished.params.bounds.isEmpty()
                ? fullViewport
                : finished.params.bounds.intersect(fullViewport);

            const uint32_t restoreTarget = currentTargetIndex();
            const bool deferredToMain = options.deferMainTargetEffects && (restoreTarget == kMainRenderTarget);

            uint32_t compositeSource = finished.targetIndex;
            const bool ranBlur = finished.params.blurRadius > kMinBlurRadius && !compositeBounds.isEmpty();
            if (ranBlur) {
                compositeSource = emitTwoPassBlur(
                    outPlan,
                    pool,
                    finished.targetIndex,
                    options.flipFramebufferUvY,
                    compositeBounds,
                    finished.params.blurRadius,
                    viewportW,
                    viewportH,
                    options.flipFramebufferUvY,
                    deferredToMain);
            }

            uint32_t backdropSrc = kNoBackdropTarget;
            bool backdropBottomLeft = options.flipFramebufferUvY;
            if (finished.params.blendMode != BlendMode::Normal &&
                !compositeBounds.isEmpty()) {
                if (restoreTarget == kMainRenderTarget && options.hasUserBackdrop) {
                    backdropSrc = kUserBackdropTarget;
                    backdropBottomLeft = options.userBackdropBottomLeftOrigin;
                } else if (restoreTarget != kMainRenderTarget || options.supportsMainTargetCopy) {
                    const uint32_t copyTarget = pool.ensureBackdropCopy();
                    RenderStep copyStep;
                    copyStep.kind = RenderStepKind::CopyBackdrop;
                    copyStep.targetIndex = copyTarget;
                    copyStep.sourceTargetIndex = restoreTarget;
                    copyStep.targetWidth = viewportW;
                    copyStep.targetHeight = viewportH;
                    outPlan.steps.push_back(copyStep);
                    backdropSrc = copyTarget;
                    backdropBottomLeft = options.flipFramebufferUvY;
                }
            }

            RenderStep resumeTarget;
            resumeTarget.kind = RenderStepKind::BeginTarget;
            resumeTarget.targetIndex = restoreTarget;
            resumeTarget.clearTarget = false;
            resumeTarget.targetWidth = viewportW;
            resumeTarget.targetHeight = viewportH;
            outPlan.steps.push_back(resumeTarget);

            const Rect scissor = compositeBounds.intersect(finished.clipRect);
            if (!compositeBounds.isEmpty() && !scissor.isEmpty()) {
                Vec2 uvMin;
                Vec2 uvMax;
                computeUvs(
                    compositeBounds,
                    viewportW,
                    viewportH,
                    options.flipFramebufferUvY,
                    uvMin,
                    uvMax);

                RenderStep composite;
                composite.kind = RenderStepKind::EffectQuad;
                composite.effectMode = EffectQuadMode::CompositeLayer;
                composite.sourceTargetIndex = compositeSource;
                composite.backdropTargetIndex = backdropSrc;
                composite.blendMode = finished.params.blendMode;
                composite.effectVertexOffset = appendQuadVertices(
                    outPlan.effectVertices,
                    compositeBounds,
                    uvMin,
                    uvMax);
                composite.hasClip = true;
                composite.clipRect = finished.clipRect;
                composite.effectConstants = makeCompositeConstants(
                    viewportW,
                    viewportH,
                    finished.params,
                    backdropSrc != kNoBackdropTarget,
                    backdropBottomLeft);
                outPlan.steps.push_back(composite);
            }

            if (ranBlur || !deferredToMain) {
                pool.releaseLayer(finished.targetIndex);
            }
            continue;
        }

        if (command.kind == DrawCommandKind::BackdropBlur) {
            const Rect box = toPhysicalRect(command.effect.bounds);
            const LayerEffectParams scaledEffect = toPhysicalParams(command.effect);
            const Rect scaledClip = toPhysicalRect(command.clipRect);
            if (box.isEmpty() || scaledEffect.blurRadius <= kMinBlurRadius) {
                continue;
            }

            const uint32_t activeTarget = currentTargetIndex();
            uint32_t backdropSrc = kInvalidTargetIndex;
            bool srcBottomLeftOrigin = options.flipFramebufferUvY;

            if (activeTarget == kMainRenderTarget && options.hasUserBackdrop) {
                backdropSrc = kUserBackdropTarget;
                srcBottomLeftOrigin = options.userBackdropBottomLeftOrigin;
            } else if (activeTarget == kMainRenderTarget && !options.supportsMainTargetCopy) {
                continue;
            } else {
                const uint32_t copyTarget = pool.ensureBackdropCopy();
                RenderStep copyStep;
                copyStep.kind = RenderStepKind::CopyBackdrop;
                copyStep.targetIndex = copyTarget;
                copyStep.sourceTargetIndex = activeTarget;
                copyStep.targetWidth = viewportW;
                copyStep.targetHeight = viewportH;
                outPlan.steps.push_back(copyStep);
                backdropSrc = copyTarget;
                srcBottomLeftOrigin = options.flipFramebufferUvY;
            }

            const float pad = std::ceil(scaledEffect.blurRadius * kBlurPadMultiplier);
            const Rect padded = Rect(
                box.x - pad,
                box.y - pad,
                box.width + pad * 2.0f,
                box.height + pad * 2.0f).intersect(fullViewport);

            uint32_t blurredTarget = backdropSrc;
            bool blurredBottomLeftOrigin = srcBottomLeftOrigin;
            if (!padded.isEmpty()) {
                const bool deferredToMain =
                    options.deferMainTargetEffects && (activeTarget == kMainRenderTarget);
                blurredTarget = emitTwoPassBlur(
                    outPlan,
                    pool,
                    backdropSrc,
                    srcBottomLeftOrigin,
                    padded,
                    scaledEffect.blurRadius,
                    viewportW,
                    viewportH,
                    options.flipFramebufferUvY,
                    deferredToMain);
                blurredBottomLeftOrigin = options.flipFramebufferUvY;
            }

            RenderStep resumeTarget;
            resumeTarget.kind = RenderStepKind::BeginTarget;
            resumeTarget.targetIndex = activeTarget;
            resumeTarget.clearTarget = false;
            resumeTarget.targetWidth = viewportW;
            resumeTarget.targetHeight = viewportH;
            outPlan.steps.push_back(resumeTarget);

            if (!scaledClip.intersect(fullViewport).isEmpty()) {
                Vec2 uvMin;
                Vec2 uvMax;
                computeUvs(box, viewportW, viewportH, blurredBottomLeftOrigin, uvMin, uvMax);

                RenderStep composite;
                composite.kind = RenderStepKind::EffectQuad;
                composite.effectMode = EffectQuadMode::CompositeBackdrop;
                composite.sourceTargetIndex = blurredTarget;
                composite.effectVertexOffset = appendQuadVertices(outPlan.effectVertices, box, uvMin, uvMax);
                composite.hasClip = true;
                composite.clipRect = scaledClip;
                composite.effectConstants = makeBackdropCompositeConstants(viewportW, viewportH, scaledEffect);
                outPlan.steps.push_back(composite);
            }
            continue;
        }

        if (command.kind == DrawCommandKind::Triangles && command.indexCount > 0) {
            RenderStep batch;
            batch.kind = RenderStepKind::DrawBatch;
            batch.indexOffset = command.indexOffset;
            batch.indexCount = command.indexCount;
            batch.textureId = command.textureId;
            batch.hasClip = true;
            batch.clipRect = toPhysicalRect(command.clipRect);
            outPlan.steps.push_back(batch);
        }
    }
}
}
