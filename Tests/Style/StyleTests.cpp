#include "Core/Holo.h"
#include "TestRegistry.h"

HOLO_TEST(Resolve_WhenUnitsCalcClampMinAndMaxCombined_ComputesExactPixelValues) {
    holo::Context ui;
    ui.setRootFontSize(16.0f);
    ui.beginFrame(1000.0f, 800.0f, 0.0f, 0.0f, false);

    const auto boxStyle = holo::style()
        .width(holo::calc(holo::percent(100) - 40))
        .height(holo::min(holo::vh(50), 320))
        .maxWidth(holo::max(500, holo::vw(60)))
        .fontSize(holo::clamp(14, holo::vw(2), 22))
        .padding(holo::rem(1.5f), holo::em(2.0f))
        .margin(0, holo::Auto);

    const holo::ComputedStyle computed = ui.resolveStyle(boxStyle, nullptr, holo::Vec2(640.0f, 500.0f));
    ui.endFrame();

    HOLO_EXPECT(computed.width.has_value());
    HOLO_EXPECT_NEAR(*computed.width, 600.0f, 0.01f);
    HOLO_EXPECT(computed.height.has_value());
    HOLO_EXPECT_NEAR(*computed.height, 320.0f, 0.01f);
    HOLO_EXPECT(computed.maxWidth.has_value());
    HOLO_EXPECT_NEAR(*computed.maxWidth, 600.0f, 0.01f);
    HOLO_EXPECT_NEAR(computed.fontSize, 20.0f, 0.01f);
    HOLO_EXPECT_NEAR(computed.padding.top, 24.0f, 0.01f);
    HOLO_EXPECT_NEAR(computed.padding.left, 40.0f, 0.01f);
    HOLO_EXPECT(computed.marginLeftAuto && computed.marginRightAuto);
    HOLO_EXPECT(!computed.marginTopAuto && !computed.marginBottomAuto);
}

HOLO_TEST(Chaining_WhenDerivedFromBaseStyle_PreservesBaseAndOverridesTargetProperties) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    const auto primary = holo::style()
        .background("#4a8cff")
        .radius(8)
        .padding(12)
        .paddingInline(20);
    const auto danger = primary.background("#ef4444");

    const holo::ComputedStyle primaryComp = ui.resolveStyle(primary);
    const holo::ComputedStyle dangerComp = ui.resolveStyle(danger);
    ui.endFrame();

    HOLO_EXPECT(primaryComp.background.startColor == holo::Color::fromHex("#4a8cff"));
    HOLO_EXPECT(dangerComp.background.startColor == holo::Color::fromHex("#ef4444"));
    HOLO_EXPECT_NEAR(dangerComp.radii.topLeft, 8.0f, 0.01f);
    HOLO_EXPECT_NEAR(dangerComp.padding.top, 12.0f, 0.01f);
    HOLO_EXPECT_NEAR(dangerComp.padding.left, 20.0f, 0.01f);
    HOLO_EXPECT_NEAR(dangerComp.padding.right, 20.0f, 0.01f);
}

HOLO_TEST(Resolve_WhenChildResolvedAgainstParent_InheritsTypographyAndColorButNotBoxBackground) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    const auto parentDecl = holo::style()
        .background("#1e1e2e")
        .radius(16)
        .font("Inter")
        .fontSize(20)
        .fontWeight(600)
        .color("#cbd5e1")
        .textAlign(holo::Center);

    const auto childDecl = holo::style().fontSize(holo::em(1.5f));

    const holo::ComputedStyle parentComp = ui.resolveStyle(parentDecl);
    const holo::ComputedStyle childComp = ui.resolveStyle(childDecl, &parentComp);
    ui.endFrame();

    HOLO_EXPECT(childComp.fontFamily == "Inter");
    HOLO_EXPECT_NEAR(childComp.fontSize, 30.0f, 0.01f);
    HOLO_EXPECT(childComp.fontWeight == 600);
    HOLO_EXPECT(childComp.textColor == holo::Color::fromHex("#cbd5e1"));
    HOLO_EXPECT(childComp.textAlign == holo::TextAlign::Center);
    HOLO_EXPECT(!childComp.background.isVisible());
    HOLO_EXPECT(childComp.radii.isZero());
}

HOLO_TEST(VariablesAndThemes_WhenSwitchedBetweenDarkAndLight_UpdatesVarAndLightDarkValues) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    holo::setVar("brand", "#4a8cff");
    holo::setVar("corner", 14);

    const auto card = holo::style()
        .background(holo::lightDark("#ffffff", "#1e1e2e"))
        .borderColor(holo::var("brand"))
        .radius(holo::var("corner"));

    holo::setTheme(holo::Dark);
    const holo::ComputedStyle darkComp = ui.resolveStyle(card);
    HOLO_EXPECT(darkComp.background.startColor == holo::Color::fromHex("#1e1e2e"));
    HOLO_EXPECT(darkComp.borderColor == holo::Color::fromHex("#4a8cff"));
    HOLO_EXPECT_NEAR(darkComp.radii.topLeft, 14.0f, 0.01f);

    holo::setTheme(holo::Light);
    holo::setVar("brand", "#22c55e");
    const holo::ComputedStyle lightComp = ui.resolveStyle(card);
    ui.endFrame();

    HOLO_EXPECT(lightComp.background.startColor == holo::Color::fromHex("#ffffff"));
    HOLO_EXPECT(lightComp.borderColor == holo::Color::fromHex("#22c55e"));
}

HOLO_TEST(StatesAndConditions_WhenPseudoStatesAndContainerQueriesMatch_AppliesOverrides) {
    holo::Context ui;
    ui.beginFrame(1200.0f, 800.0f, 0.0f, 0.0f, false);

    const auto interactive = holo::style()
        .flex(holo::Row)
        .background("#4a8cff")
        .border(1, "#333333")
        .hover(holo::style().background("#5a9cff"))
        .active(holo::style().scale(0.97f))
        .when(holo::hasFocusedChild, holo::style().borderColor("#22c55e"))
        .when(holo::widthBelow(500), holo::style().flex(holo::Column));

    holo::StyleResolveContext eval;
    eval.parentSize = holo::Vec2(420.0f, 300.0f);
    eval.containerWidth = 420.0f;
    eval.viewportSize = ui.viewportSize();
    eval.store = &ui.styleStore();
    eval.hovered = true;
    eval.active = true;
    eval.hasFocusedChild = true;

    const holo::ComputedStyle computed = holo::ComputedStyle::resolve(interactive, nullptr, eval);
    ui.endFrame();

    HOLO_EXPECT(computed.flexDirection == holo::FlexDirection::Column);
    HOLO_EXPECT(computed.background.startColor == holo::Color::fromHex("#5a9cff"));
    HOLO_EXPECT(computed.borderColor == holo::Color::fromHex("#22c55e"));
    HOLO_EXPECT_NEAR(computed.scale.x, 0.97f, 0.001f);
}

HOLO_TEST(Resolve_WhenCyclicCssVarDefined_TerminatesWithFallbackValue) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::setVar("cycle-a", holo::var("cycle-b"));
    holo::setVar("cycle-b", holo::var("cycle-a"));

    const auto cyclicStyle = holo::style().width(holo::var("cycle-a")).height(48);
    const holo::ComputedStyle computed = ui.resolveStyle(cyclicStyle);
    ui.endFrame();

    HOLO_EXPECT(computed.width.has_value());
    HOLO_EXPECT_NEAR(*computed.width, 0.0f, 0.001f);
    HOLO_EXPECT(computed.height.has_value());
    HOLO_EXPECT_NEAR(*computed.height, 48.0f, 0.001f);
}

HOLO_TEST(Resolve_WhenCheckedAndDisabledOrNestedWhenHover_PreservesCheckedAndAppliesNestedHover) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    const auto toggleDecl = holo::style()
        .background("#222222")
        .checked(holo::style().background("#4a8cff"))
        .disabled(holo::style().opacity(0.45f))
        .when(holo::widthBelow(500), holo::style().hover(holo::style().borderColor("#10b981")));

    holo::StyleResolveContext eval;
    eval.parentSize = holo::Vec2(400.0f, 200.0f);
    eval.containerWidth = 400.0f;
    eval.viewportSize = ui.viewportSize();
    eval.store = &ui.styleStore();
    eval.checked = true;
    eval.disabled = true;
    eval.hovered = false;

    const holo::ComputedStyle checkedDisabled = holo::ComputedStyle::resolve(toggleDecl, nullptr, eval);
    HOLO_EXPECT(checkedDisabled.background.startColor == holo::Color::fromHex("#4a8cff"));
    HOLO_EXPECT_NEAR(checkedDisabled.opacity, 0.45f, 0.001f);

    eval.disabled = false;
    eval.hovered = true;
    const holo::ComputedStyle nestedHovered = holo::ComputedStyle::resolve(toggleDecl, nullptr, eval);
    ui.endFrame();

    HOLO_EXPECT(nestedHovered.borderColor == holo::Color::fromHex("#10b981"));
}

HOLO_TEST(FluentOverloads_WhenCenterPassedToJustifyAndStartPassedToAlign_MapsAxesCleanly) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    const auto decl = holo::style()
        .flex(holo::Row)
        .justify(holo::Center)
        .align(holo::Start)
        .alignSelf(holo::End);
    const holo::ComputedStyle computed = ui.resolveStyle(decl);
    ui.endFrame();

    HOLO_EXPECT(computed.justifyContent == holo::JustifyContent::Center);
    HOLO_EXPECT(computed.alignItems == holo::AlignMode::Start);
    HOLO_EXPECT(computed.alignSelf.has_value());
    HOLO_EXPECT(*computed.alignSelf == holo::AlignMode::End);
}

HOLO_TEST(ModernTokensUnitsAndVariants_WhenColorMixCqwReducedMotionUsed_ResolvesAccurately) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::setVar("primary", "#ff0000");
    holo::setVar("secondary", "#0000ff");

    const holo::StyleVariants<int> variants = holo::StyleVariants<int>(holo::style().padding(8))
        .add(1, holo::style().background(holo::withAlpha(holo::var("primary"), 0.5f)))
        .add(2, holo::style().background(holo::colorMix(holo::var("primary"), holo::var("secondary"), 0.5f)));

    const auto panel = variants.resolve(2)
        .width(holo::Length::cqw(50.0f))
        .height(holo::Length::cqh(25.0f))
        .when(holo::reducedMotion, holo::style().opacity(0.8f));

    holo::StyleResolveContext eval;
    eval.containerWidth = 400.0f;
    eval.containerHeight = 200.0f;
    eval.viewportSize = ui.viewportSize();
    eval.store = &ui.styleStore();
    eval.reducedMotion = true;

    const holo::ComputedStyle computed = holo::ComputedStyle::resolve(panel, nullptr, eval);
    ui.endFrame();

    HOLO_EXPECT(computed.width.has_value());
    HOLO_EXPECT_NEAR(*computed.width, 200.0f, 0.01f);
    HOLO_EXPECT(computed.height.has_value());
    HOLO_EXPECT_NEAR(*computed.height, 50.0f, 0.01f);
    HOLO_EXPECT_NEAR(computed.opacity, 0.8f, 0.01f);
    HOLO_EXPECT(computed.background.startColor.r > 0.2f && computed.background.startColor.b > 0.2f);

    const holo::ComputedStyle alphaComputed = ui.resolveStyle(variants.resolve(1));
    HOLO_EXPECT_NEAR(alphaComputed.background.startColor.a, 0.5f, 0.01f);
}

HOLO_TEST(RareDataInheritance_WhenParentHasScrollAndTabularNums_InheritsTextOnlyNotOverflow) {
    holo::StyleResolveContext eval;
    const holo::Style parentStyle = holo::style()
        .overflow(holo::Scroll)
        .shadow(0.0f, 4.0f, 8.0f, "#00000080")
        .tabularNums(true)
        .whiteSpace(holo::WhiteSpace::PreWrap);
    const holo::ComputedStyle parentComputed = holo::ComputedStyle::resolve(parentStyle, nullptr, eval);
    const holo::ComputedStyle childComputed = holo::ComputedStyle::resolve(
        holo::style().padding(4),
        &parentComputed,
        eval);

    HOLO_EXPECT(childComputed.rare->overflow == holo::OverflowMode::Visible);
    HOLO_EXPECT(!childComputed.rare->outerShadow.isVisible());
    HOLO_EXPECT(childComputed.rare->tabularNums);
    HOLO_EXPECT(childComputed.rare->whiteSpace == holo::WhiteSpace::PreWrap);
}
