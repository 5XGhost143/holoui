#include "HoloUI.h"
#include "TestRegistry.h"

#include <cmath>

HOLO_TEST(Evaluate_WhenEasingPresetsCubicBezierAndSpringQueried_RespectsEndpointsAndCurvature) {
    const holo::EasingCurve easeOut(holo::EaseOut);
    const holo::EasingCurve custom = holo::cubicBezier(0.0f, 0.0f, 0.2f, 1.0f);
    const holo::EasingCurve bouncy = holo::spring(260.0f, 12.0f);

    HOLO_EXPECT_NEAR(easeOut.evaluate(0.0f), 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(easeOut.evaluate(1.0f), 1.0f, 0.001f);
    HOLO_EXPECT(easeOut.evaluate(0.5f) > 0.5f);

    HOLO_EXPECT_NEAR(custom.evaluate(0.0f), 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(custom.evaluate(1.0f), 1.0f, 0.001f);
    HOLO_EXPECT(custom.evaluate(0.3f) > 0.45f);

    HOLO_EXPECT_NEAR(bouncy.evaluate(0.0f), 0.0f, 0.001f);
    HOLO_EXPECT_NEAR(bouncy.evaluate(1.0f), 1.0f, 0.001f);
    HOLO_EXPECT(bouncy.evaluate(0.21f) > 1.05f);
}

HOLO_TEST(Step_WhenTransitionActive_InterpolatesBackgroundAndScaleSmoothlyOverFrames) {
    holo::Context ui;
    bool highlighted = false;

    auto runFrame = [&](float dt) -> holo::ComputedStyle {
        ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, dt);
        const auto boxStyle = holo::style()
            .width(120)
            .height(60)
            .background(highlighted ? "#ff0000" : "#0000ff")
            .scale(highlighted ? 1.2f : 1.0f)
            .transition(0.4f, holo::Linear);
        holo::box(boxStyle);
        holo::end();
        ui.endFrame();
        return ui.layout().node(0).computed;
    };

    const holo::ComputedStyle initial = runFrame(0.1f);
    HOLO_EXPECT_NEAR(initial.background.startColor.b, 1.0f, 0.01f);
    HOLO_EXPECT_NEAR(initial.scale.x, 1.0f, 0.01f);

    highlighted = true;
    const holo::ComputedStyle halfway = runFrame(0.2f);
    HOLO_EXPECT_NEAR(halfway.background.startColor.r, 0.5f, 0.03f);
    HOLO_EXPECT_NEAR(halfway.background.startColor.b, 0.5f, 0.03f);
    HOLO_EXPECT_NEAR(halfway.scale.x, 1.1f, 0.02f);

    const holo::ComputedStyle settled = runFrame(0.3f);
    HOLO_EXPECT_NEAR(settled.background.startColor.r, 1.0f, 0.01f);
    HOLO_EXPECT_NEAR(settled.scale.x, 1.2f, 0.01f);
}

HOLO_TEST(Step_WhenInfiniteKeyframesConfigured_LoopsOpacityAndTransformAcrossStops) {
    holo::Context ui;
    const auto pulse = holo::keyframes()
        .at(0.0f, holo::style().opacity(1.0f).translate(0, 0))
        .at(0.5f, holo::style().opacity(0.2f).translate(20, 0))
        .at(1.0f, holo::style().opacity(1.0f).translate(0, 0));

    auto runFrame = [&](float dt) -> holo::ComputedStyle {
        ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, dt);
        holo::box(
            holo::style()
                .width(80)
                .height(80)
                .animation(pulse, 1.0f, holo::Infinite, holo::Linear));
        holo::end();
        ui.endFrame();
        return ui.layout().node(0).computed;
    };

    const holo::ComputedStyle atZero = runFrame(0.5f);
    HOLO_EXPECT_NEAR(atZero.opacity, 1.0f, 0.02f);
    HOLO_EXPECT_NEAR(atZero.translate.x, 0.0f, 0.1f);

    const holo::ComputedStyle atHalf = runFrame(0.75f);
    HOLO_EXPECT_NEAR(atHalf.opacity, 0.2f, 0.02f);
    HOLO_EXPECT_NEAR(atHalf.translate.x, 20.0f, 0.1f);

    const holo::ComputedStyle loopedQuarter = runFrame(0.25f);
    HOLO_EXPECT(loopedQuarter.opacity > 0.55f && loopedQuarter.opacity < 0.65f);
    HOLO_EXPECT(loopedQuarter.translate.x > 9.0f && loopedQuarter.translate.x < 11.0f);
}

HOLO_TEST(EmitLayoutNode_WhenRotated45Degrees_TransformsQuadVerticesAroundOrigin) {
    holo::Context ui;
    ui.beginFrame(400.0f, 400.0f, 0.0f, 0.0f, false);
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(100)
            .top(100)
            .width(100)
            .height(100)
            .background("#4a8cff")
            .rotate(45.0f)
            .origin(holo::Center));
    holo::end();
    ui.endFrame();

    const auto verts = ui.drawList().vertices();
    HOLO_EXPECT(verts.size() == 4);

    float minX = verts[0].position.x;
    float maxX = verts[0].position.x;
    float minY = verts[0].position.y;
    float maxY = verts[0].position.y;
    for (const holo::DrawVertex& v : verts) {
        minX = std::fmin(minX, v.position.x);
        maxX = std::fmax(maxX, v.position.x);
        minY = std::fmin(minY, v.position.y);
        maxY = std::fmax(maxY, v.position.y);
    }

    const float expectedSpan = 104.0f * std::sqrt(2.0f);
    HOLO_EXPECT_NEAR((maxX - minX), expectedSpan, 1.0f);
    HOLO_EXPECT_NEAR((maxY - minY), expectedSpan, 1.0f);
}

HOLO_TEST(Evaluate_WhenOverdampedSpringDampingIncreases_SlowsApproachAppropriately) {
    const holo::EasingCurve moderatelyOverdamped = holo::spring(100.0f, 28.0f);
    const holo::EasingCurve heavilyOverdamped = holo::spring(100.0f, 56.0f);

    const float moderateAtQuarter = moderatelyOverdamped.evaluate(0.25f);
    const float heavyAtQuarter = heavilyOverdamped.evaluate(0.25f);

    HOLO_EXPECT(moderateAtQuarter > heavyAtQuarter + 0.05f);
    HOLO_EXPECT_NEAR(moderatelyOverdamped.evaluate(1.0f), 1.0f, 0.001f);
    HOLO_EXPECT_NEAR(heavilyOverdamped.evaluate(1.0f), 1.0f, 0.001f);
}

HOLO_TEST(Step_WhenStartingStyleStaggerAndReducedMotionUsed_InterpolatesOrSnapsCorrectly) {
    holo::Context ui;

    const auto animatedCard = holo::style()
        .width(100)
        .height(40)
        .opacity(1.0f)
        .startingStyle(holo::style().opacity(0.0f))
        .transition(0.4f, holo::Linear)
        .stagger(0.2f);

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, 0.05f);
    holo::box(holo::style().flex(holo::Column));
    holo::box(animatedCard);
    holo::end();
    holo::box(animatedCard);
    holo::end();
    holo::end();
    ui.endFrame();

    const holo::LayoutNode& firstInitial = ui.layout().node(1);
    const holo::LayoutNode& secondInitial = ui.layout().node(2);
    HOLO_EXPECT_NEAR(firstInitial.computed.opacity, 0.125f, 0.02f);
    HOLO_EXPECT_NEAR(secondInitial.computed.opacity, 0.0f, 0.02f);

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, 0.15f);
    holo::box(holo::style().flex(holo::Column));
    holo::box(animatedCard);
    holo::end();
    holo::box(animatedCard);
    holo::end();
    holo::end();
    ui.endFrame();

    HOLO_EXPECT_NEAR(ui.layout().node(1).computed.opacity, 0.5f, 0.02f);
    HOLO_EXPECT_NEAR(ui.layout().node(2).computed.opacity, 0.0f, 0.02f);

    ui.setReducedMotion(true);
    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, 0.05f);
    holo::box(holo::style().flex(holo::Column));
    holo::box(animatedCard);
    holo::end();
    holo::box(animatedCard);
    holo::end();
    holo::end();
    ui.endFrame();

    HOLO_EXPECT_NEAR(ui.layout().node(2).computed.opacity, 1.0f, 0.01f);
}

HOLO_TEST(Step_WhenScrollDrivenAnimationActive_FollowsScrollContainerProgress) {
    holo::Context ui;
    const auto fadeOnScroll = holo::keyframes()
        .at(0.0f, holo::style().opacity(0.2f))
        .at(1.0f, holo::style().opacity(1.0f));

    auto runFrame = [&](float scrollDelta) -> float {
        if (scrollDelta != 0.0f) {
            ui.addScroll(0.0f, scrollDelta);
        }
        ui.beginFrame(400.0f, 300.0f, 40.0f, 40.0f, false, 0.016f);
        holo::box(holo::style().width(200).height(100).overflow(holo::Scroll));
        holo::box(holo::style().width(180).height(200).scrollDriven(fadeOnScroll));
        holo::end();
        holo::box(holo::style().width(180).height(100));
        holo::end();
        holo::end();
        ui.endFrame();
        return ui.layout().node(1).computed.opacity;
    };

    const float atTop = runFrame(0.0f);
    const float halfway = runFrame(-2.5f);
    HOLO_EXPECT_NEAR(atTop, 0.2f, 0.02f);
    HOLO_EXPECT(halfway > 0.4f && halfway < 0.9f);
}

HOLO_TEST(Step_WhenViewTransitionHandOffOccurs_InterpolatesBetweenDisjointNodes) {
    holo::Context ui;
    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, 0.016f);
    holo::box(holo::style().width(80).height(40).viewTransition("heroCard"));
    holo::end();
    ui.endFrame();

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, 0.05f);
    holo::box(holo::style().flex(holo::Row));
    holo::box(holo::style().width(200).height(40));
    holo::end();
    holo::box(holo::style().width(80).height(40).viewTransition("heroCard"));
    holo::end();
    holo::end();
    ui.endFrame();

    const holo::LayoutNode& handoffTarget = ui.layout().node(2);
    HOLO_EXPECT(handoffTarget.borderBox.x > 150.0f);
    HOLO_EXPECT(handoffTarget.computed.translate.x < -20.0f);
}

HOLO_TEST(Step_WhenWidthHeightOrRadiusTransitionsActive_InterpolatesLayoutSizeAndRadii) {
    holo::Context ui;
    auto runPanel = [&](bool expanded, float dt) {
        ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false, dt);
        holo::box(holo::style().flex(holo::Column));
        holo::box(holo::style()
            .width(expanded ? 240.0f : 120.0f)
            .height(expanded ? 140.0f : 40.0f)
            .radius(expanded ? 24.0f : 4.0f)
            .transition(holo::TransitionProperty::LayoutSize, 0.4f, holo::Linear)
            .transition(holo::TransitionProperty::Radius, 0.4f, holo::Linear));
        holo::end();
        holo::box(holo::style().width(100).height(30));
        holo::end();
        holo::end();
        ui.endFrame();
    };

    runPanel(false, 0.016f);
    HOLO_EXPECT_NEAR(ui.layout().node(1).borderBox.width, 120.0f, 0.1f);
    HOLO_EXPECT_NEAR(ui.layout().node(1).borderBox.height, 40.0f, 0.1f);
    HOLO_EXPECT_NEAR(ui.layout().node(2).borderBox.y, 40.0f, 0.1f);

    runPanel(true, 0.2f);
    HOLO_EXPECT_NEAR(ui.layout().node(1).borderBox.width, 180.0f, 1.0f);
    HOLO_EXPECT_NEAR(ui.layout().node(1).borderBox.height, 90.0f, 1.0f);
    HOLO_EXPECT_NEAR(ui.layout().node(1).computed.radii.topLeft, 14.0f, 0.5f);
    HOLO_EXPECT_NEAR(ui.layout().node(2).borderBox.y, 90.0f, 1.0f);
}

HOLO_TEST(MotionEngine_WhenHoverAnimationReentered_ResetsElapsedAndResolvesHoverFlags) {
    holo::Context ui;
    const holo::Keyframes pulse = holo::keyframes()
        .at(0.0f, holo::style().opacity(0.2f))
        .at(1.0f, holo::style().opacity(1.0f));

    auto runHover = [&](bool hovered, float dt) {
        ui.beginFrame(400.0f, 200.0f, hovered ? 50.0f : 350.0f, 50.0f, false, dt);
        holo::box(holo::style()
            .width(120)
            .height(80)
            .background("#222222")
            .transition(holo::TransitionProperty::Opacity, 0.2f)
            .hover(holo::style().background("#ff6a00").animation(pulse, 0.2f, 1)));
        holo::end();
        ui.endFrame();
    };

    runHover(true, 0.016f);
    runHover(true, 0.25f);
    runHover(true, 0.016f);
    HOLO_EXPECT_NEAR(ui.layout().node(0).computed.opacity, 1.0f, 0.05f);
    HOLO_EXPECT(ui.layout().node(0).computed.background.startColor.r > 0.8f);

    runHover(false, 0.016f);
    runHover(true, 0.016f);
    runHover(true, 0.016f);
    HOLO_EXPECT(ui.layout().node(0).computed.opacity < 0.9f);
}

HOLO_TEST(MotionEngine_AnimationDelayDirectionAndFillMode_BehaveAccurately) {
    holo::Context ui;
    const holo::Keyframes fade = holo::keyframes()
        .at(0.0f, holo::style().opacity(0.2f))
        .at(1.0f, holo::style().opacity(1.0f));

    auto stepBox = [&](
        holo::AnimationDirection dir,
        holo::AnimationFillMode fill,
        float delaySec,
        int iters,
        float dt) -> float {
        ui.beginFrame(300.0f, 200.0f, 0.0f, 0.0f, false, dt);
        holo::box(holo::style()
            .size(80, 40)
            .opacity(0.55f)
            .animation(fade, 0.2f, iters, holo::Linear)
            .animationDelay(delaySec)
            .animationDirection(dir)
            .animationFillMode(fill));
        holo::end();
        ui.endFrame();
        return ui.layout().node(0).computed.opacity;
    };

    const float duringDelay = stepBox(
        holo::AnimationDirection::Reverse,
        holo::AnimationFillMode::Both,
        0.1f,
        1,
        0.05f);
    HOLO_EXPECT_NEAR(duringDelay, 1.0f, 0.02f);

    (void)stepBox(holo::AnimationDirection::Reverse, holo::AnimationFillMode::Both, 0.1f, 1, 0.10f);
    const float reverseMid = stepBox(
        holo::AnimationDirection::Reverse,
        holo::AnimationFillMode::Both,
        0.1f,
        1,
        0.20f);
    HOLO_EXPECT_NEAR(reverseMid, 0.8f, 0.05f);

    const float afterReverse = stepBox(
        holo::AnimationDirection::Reverse,
        holo::AnimationFillMode::Both,
        0.1f,
        1,
        0.05f);
    HOLO_EXPECT_NEAR(afterReverse, 0.2f, 0.02f);

    holo::Context uiNone;
    auto stepNone = [&](float dt) -> float {
        uiNone.beginFrame(300.0f, 200.0f, 0.0f, 0.0f, false, dt);
        holo::box(holo::style()
            .size(80, 40)
            .opacity(0.55f)
            .animation(fade, 0.2f, 1, holo::Linear)
            .animationDirection(holo::AnimationDirection::Normal)
            .animationFillMode(holo::AnimationFillMode::None));
        holo::end();
        uiNone.endFrame();
        return uiNone.layout().node(0).computed.opacity;
    };
    (void)stepNone(0.25f);
    const float finishedNone = stepNone(0.05f);
    HOLO_EXPECT_NEAR(finishedNone, 0.55f, 0.02f);
}
