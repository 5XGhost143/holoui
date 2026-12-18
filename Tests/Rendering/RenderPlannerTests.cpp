#include "HoloUI.h"
#include "TestRegistry.h"

HOLO_TEST(RenderPlanner_WhenBuilt_EmitsR8AtlasStableHashAndHalfResBlur) {
    holo::Context ui;
    auto runStaticScene = [&](bool changed) {
        ui.beginFrame(320.0f, 200.0f, 0.0f, 0.0f, false);
        holo::box(
            holo::style()
                .position(holo::Absolute)
                .left(10.0f)
                .top(10.0f)
                .width(changed ? 140.0f : 120.0f)
                .height(60.0f)
                .background("#3366ff")
                .blur(8.0f));
        holo::end();
        ui.endFrame();
    };

    runStaticScene(false);
    holo::RenderPlan planA;
    holo::RenderPlanner::build(
        ui.drawList(),
        ui.fontAtlas(),
        ui.viewportSize(),
        holo::RenderPlannerOptions{},
        planA);

    HOLO_EXPECT(planA.geometryHash != 0u);
    HOLO_EXPECT(planA.hasAtlasData);
    HOLO_EXPECT(planA.atlasPixelsR8.size() ==
        static_cast<size_t>(planA.atlasWidth) * static_cast<size_t>(planA.atlasHeight));

    bool foundHalfResBlurTarget = false;
    for (const holo::RenderTargetSpec& spec : planA.offscreenTargets) {
        if (spec.halfResolution && spec.width == 160 && spec.height == 100) {
            foundHalfResBlurTarget = true;
            break;
        }
    }
    HOLO_EXPECT(foundHalfResBlurTarget);

    runStaticScene(false);
    holo::RenderPlan planB;
    holo::RenderPlanner::build(
        ui.drawList(),
        ui.fontAtlas(),
        ui.viewportSize(),
        holo::RenderPlannerOptions{},
        planB);
    HOLO_EXPECT(planA.geometryHash == planB.geometryHash);

    runStaticScene(true);
    holo::RenderPlan planC;
    holo::RenderPlanner::build(
        ui.drawList(),
        ui.fontAtlas(),
        ui.viewportSize(),
        holo::RenderPlannerOptions{},
        planC);
    HOLO_EXPECT(planC.geometryHash != planA.geometryHash);
}

HOLO_TEST(RenderPlanner_WhenDeferMainEffectsSet_IsolatesMultipleMainBackdropOutputs) {
    holo::Context ui;
    ui.beginFrame(200.0f, 120.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().position(holo::Absolute).left(10).top(10).width(60).height(40).backdropBlur(10.0f));
    holo::end();
    holo::box(holo::style().position(holo::Absolute).left(110).top(10).width(60).height(40).backdropBlur(10.0f));
    holo::end();
    ui.endFrame();

    holo::RenderPlan plan;
    holo::RenderPlannerOptions opts;
    opts.supportsMainTargetCopy = false;
    opts.deferMainTargetEffects = true;
    opts.hasUserBackdrop = true;
    holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), opts, plan);

    std::vector<uint32_t> mainCompositeSources;
    uint32_t currentTarget = holo::kMainRenderTarget;
    for (const holo::RenderStep& step : plan.steps) {
        if (step.kind == holo::RenderStepKind::BeginTarget) {
            currentTarget = step.targetIndex;
        } else if (step.kind == holo::RenderStepKind::EffectQuad && currentTarget == holo::kMainRenderTarget) {
            mainCompositeSources.push_back(step.sourceTargetIndex);
        }
    }

    HOLO_EXPECT(mainCompositeSources.size() == 2u);
    HOLO_EXPECT(mainCompositeSources[0] != mainCompositeSources[1]);
    HOLO_EXPECT(holo::shader::uiHlslSource().find("vsMain") != std::string_view::npos);
    HOLO_EXPECT(holo::shader::effectHlslSource().find("psMain") != std::string_view::npos);
}

HOLO_TEST(LayerBlendMode_WhenMultiplyOnMainTarget_CopiesBackdropAndSetsBlendConstant) {
    holo::Context ui;
    ui.beginFrame(300.0f, 200.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().width(100).height(80).background("#ff0000"));
    holo::end();
    holo::box(holo::style()
        .position(holo::Absolute)
        .left(20)
        .top(20)
        .width(80)
        .height(60)
        .background("#00ff00")
        .blendMode(holo::BlendMode::Multiply));
    holo::end();
    ui.endFrame();

    holo::RenderPlan plan;
    holo::RenderPlannerOptions opts;
    opts.supportsMainTargetCopy = true;
    holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), opts, plan);

    bool foundCopy = false;
    bool foundBlendQuad = false;
    for (const holo::RenderStep& step : plan.steps) {
        if (step.kind == holo::RenderStepKind::CopyBackdrop) {
            foundCopy = true;
        } else if (step.kind == holo::RenderStepKind::EffectQuad &&
            step.blendMode == holo::BlendMode::Multiply) {
            foundBlendQuad = step.backdropTargetIndex != holo::kNoBackdropTarget &&
                step.effectConstants.viewportAndPad[2] > 0.5f;
        }
    }
    HOLO_EXPECT(foundCopy);
    HOLO_EXPECT(foundBlendQuad);
}
