#include "HoloUI.h"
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

HOLO_TEST(StyleResolve_IntrinsicMaxWidthDoesNotZeroOutAndArenaDestroysFlexBasis) {
    holo::StyleStore store;
    holo::FrameArena arena(4096);
    holo::StyleResolveContext eval;
    eval.parentSize = holo::Vec2(400.0f, 200.0f);
    eval.viewportSize = holo::Vec2(800.0f, 600.0f);
    eval.store = &store;
    eval.arena = &arena;

    const holo::Style s = holo::style()
        .maxWidth(holo::fitContent())
        .flexBasis(holo::calc(holo::percent(50) - holo::px(10)));
    const holo::ComputedStyle c = holo::ComputedStyle::resolve(s, nullptr, eval);
    HOLO_EXPECT(!c.maxWidth.has_value());
    HOLO_EXPECT(c.rare->flexBasis.isSet());
    arena.reset();
    HOLO_EXPECT(arena.bytesUsed() == 0u);
}

HOLO_TEST(Style_ShorthandsSizePaddingMarginRadiusAndTransformAxes_ResolveAccurately) {
    holo::StyleStore store;
    holo::FrameArena arena(4096);
    holo::StyleResolveContext eval;
    eval.parentSize = holo::Vec2(400.0f, 300.0f);
    eval.viewportSize = holo::Vec2(800.0f, 600.0f);
    eval.store = &store;
    eval.arena = &arena;

    const holo::Style s = holo::style()
        .size(90, 45)
        .paddingTop(2).paddingRight(4).paddingBottom(6).paddingLeft(8)
        .marginTop(1).marginRight(3).marginBottom(5).marginLeft(7)
        .radiusTop(10).radiusBottom(4)
        .radiusTopRight(14).radiusBottomLeft(2)
        .translateX(12).translateY(-6)
        .scale(2.0f).scaleX(1.5f)
        .flexAuto().flexDirection(holo::RowReverse);

    const holo::ComputedStyle c = holo::ComputedStyle::resolve(s, nullptr, eval);
    HOLO_EXPECT_NEAR(c.width.value_or(0.0f), 90.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.height.value_or(0.0f), 45.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.padding.top, 2.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.padding.right, 4.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.padding.bottom, 6.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.padding.left, 8.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.margin.top, 1.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.margin.right, 3.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.margin.bottom, 5.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.margin.left, 7.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.radii.topLeft, 10.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.radii.topRight, 14.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.radii.bottomRight, 4.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.radii.bottomLeft, 2.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.translate.x, 12.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.translate.y, -6.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.scale.x, 1.5f, 0.01f);
    HOLO_EXPECT_NEAR(c.scale.y, 2.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.flexGrow, 1.0f, 0.01f);
    HOLO_EXPECT_NEAR(c.flexShrink, 1.0f, 0.01f);
    HOLO_EXPECT(c.flexDirection == holo::RowReverse);

    const holo::Style pillStyle = holo::style().size(40).roundedFull().radiusLeft(6).radiusRight(8).flexNone();
    const holo::ComputedStyle pill = holo::ComputedStyle::resolve(pillStyle, nullptr, eval);
    HOLO_EXPECT_NEAR(pill.width.value_or(0.0f), 40.0f, 0.01f);
    HOLO_EXPECT_NEAR(pill.radii.topLeft, 6.0f, 0.01f);
    HOLO_EXPECT_NEAR(pill.radii.bottomRight, 8.0f, 0.01f);
    HOLO_EXPECT_NEAR(pill.flexGrow, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(pill.flexShrink, 0.0f, 0.01f);

    const holo::Style cornerStyle = holo::style()
        .roundedFull().radiusTopLeft(1).radiusBottomRight(3);
    const holo::ComputedStyle corners = holo::ComputedStyle::resolve(cornerStyle, nullptr, eval);
    HOLO_EXPECT_NEAR(corners.radii.topLeft, 1.0f, 0.01f);
    HOLO_EXPECT_NEAR(corners.radii.topRight, 9999.0f, 0.5f);
    HOLO_EXPECT_NEAR(corners.radii.bottomRight, 3.0f, 0.01f);
}

HOLO_TEST(Style_ZoomBoxSizingInsetRingVisibilityAndOverflow_ResolveAndInheritCorrectly) {
    holo::StyleStore store;
    holo::FrameArena arena(4096);
    holo::StyleResolveContext eval;
    eval.parentSize = holo::Vec2(400.0f, 300.0f);
    eval.viewportSize = holo::Vec2(800.0f, 600.0f);
    eval.store = &store;
    eval.arena = &arena;

    const holo::Style parent = holo::style()
        .width(100)
        .padding(10)
        .fontSize(16)
        .zoom(1.5f)
        .boxSizing(holo::ContentBox)
        .insetRing(3, "#ff6a00")
        .overflowX(holo::Scroll)
        .overflowY(holo::Hidden)
        .scrollMargin(8)
        .scrollPadding(12)
        .textDecoration(holo::Underline)
        .textDecorationColor("#ff0000")
        .textDecorationStyle(holo::TextDecorationStyle::Wavy)
        .textIndent(24)
        .wordSpacing(6)
        .textBoxTrim(true)
        .visibility(holo::VisibilityMode::Hidden);

    const holo::ComputedStyle pc = holo::ComputedStyle::resolve(parent, nullptr, eval);
    HOLO_EXPECT_NEAR(pc.width.value_or(0.0f), 150.0f, 0.01f);
    HOLO_EXPECT_NEAR(pc.padding.left, 15.0f, 0.01f);
    HOLO_EXPECT_NEAR(pc.fontSize, 24.0f, 0.01f);
    HOLO_EXPECT(pc.rare->boxSizing == holo::ContentBox);
    HOLO_EXPECT_NEAR(pc.rare->insetRingWidth, 3.0f, 0.01f);
    HOLO_EXPECT(pc.rare->overflowX == holo::Scroll);
    HOLO_EXPECT(pc.rare->overflowY == holo::Hidden);
    HOLO_EXPECT_NEAR(pc.rare->scrollMargin, 8.0f, 0.01f);
    HOLO_EXPECT_NEAR(pc.rare->scrollPadding, 12.0f, 0.01f);
    HOLO_EXPECT(pc.rare->hasDecorationColor);
    HOLO_EXPECT(pc.rare->decorationStyle == holo::TextDecorationStyle::Wavy);
    HOLO_EXPECT_NEAR(pc.rare->textIndent, 24.0f, 0.01f);
    HOLO_EXPECT_NEAR(pc.rare->wordSpacing, 6.0f, 0.01f);
    HOLO_EXPECT(pc.rare->textBoxTrim);
    HOLO_EXPECT(pc.rare->visibilityMode == holo::VisibilityMode::Hidden);

    const holo::ComputedStyle ccInherited = holo::ComputedStyle::resolve(holo::style().padding(4), &pc, eval);
    HOLO_EXPECT(ccInherited.rare->visibilityMode == holo::VisibilityMode::Hidden);
    HOLO_EXPECT(ccInherited.rare->decorationStyle == holo::TextDecorationStyle::Wavy);
    HOLO_EXPECT(ccInherited.rare->boxSizing == holo::BorderBox);

    const holo::ComputedStyle ccShown = holo::ComputedStyle::resolve(
        holo::style().visibility(holo::VisibilityMode::Visible),
        &pc,
        eval);
    HOLO_EXPECT(ccShown.rare->visibilityMode == holo::VisibilityMode::Visible);
}

HOLO_TEST(PickPickBrushAndIfTrue_WhenMixedTokenTypesProvided_SelectExpectedValues) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::setTheme(holo::Theme::Dark);
    holo::setVar("text", "#d0d4dc");
    holo::setVar("accent", "#ff6600");
    holo::setVar("surface-elevated", "#1f2229");

    const auto makeChipStyle = [](bool isSelected) {
        return holo::style()
            .color(holo::pick(isSelected, "#ffffff", holo::var("text")))
            .background(holo::pickBrush(
                isSelected,
                holo::linearGradient(90.0f, "#ff6600", "#ff9933"),
                holo::var("surface-elevated")))
            .ifTrue(
                isSelected,
                holo::style().border(1.0f, holo::var("accent")),
                holo::style().border(1.0f, "#333333"));
    };

    const holo::ComputedStyle selected = ui.resolveStyle(makeChipStyle(true));
    HOLO_EXPECT(selected.textColor == holo::Color::fromHex("#ffffff"));
    HOLO_EXPECT(selected.background.kind == holo::BrushKind::LinearGradient);
    HOLO_EXPECT(selected.borderColor == holo::Color::fromHex("#ff6600"));

    const holo::ComputedStyle unselected = ui.resolveStyle(makeChipStyle(false));
    HOLO_EXPECT(unselected.textColor == holo::Color::fromHex("#d0d4dc"));
    HOLO_EXPECT(unselected.background.kind == holo::BrushKind::Solid);
    HOLO_EXPECT(unselected.background.startColor == holo::Color::fromHex("#1f2229"));
    HOLO_EXPECT(unselected.borderColor == holo::Color::fromHex("#333333"));

    const holo::Style baseOnly = holo::style().opacity(1.0f).ifTrue(false, holo::style().opacity(0.25f));
    const holo::ComputedStyle baseResolved = ui.resolveStyle(baseOnly);
    HOLO_EXPECT_NEAR(baseResolved.opacity, 1.0f, 0.001f);
    ui.endFrame();
}

HOLO_TEST(StyleStore_RegisterAndActivateCustomTheme_ResolvesPrecedenceAndLifecycle) {
    holo::StyleStore store;
    holo::LengthEvalContext lenCtx;

    store.registerTheme("", holo::ThemePreset{holo::Theme::Light}.color("accent", "#ff0000"));
    HOLO_EXPECT(store.customThemeNames().empty());

    store.registerTheme(
        "ember",
        holo::ThemePreset{holo::Theme::Dark}
            .color("accent", "#ff6a00")
            .color("brand-glow", "#ff9933")
            .length("radius", 14)
            .length("chip-gap", 6.5f));
    store.registerTheme(
        "paper",
        holo::ThemePreset{holo::Theme::Light}
            .color("accent", "#0ea5e9"));

    HOLO_EXPECT(store.hasTheme("ember"));
    HOLO_EXPECT(store.hasTheme("paper"));
    HOLO_EXPECT(!store.hasTheme("missing"));
    HOLO_EXPECT(store.customThemeNames().size() == 2u);
    HOLO_EXPECT(store.customThemeNames()[0] == "ember");
    HOLO_EXPECT(store.customThemeNames()[1] == "paper");

    HOLO_EXPECT(!store.setTheme("missing"));
    HOLO_EXPECT(store.activeCustomTheme().empty());

    HOLO_EXPECT(store.setTheme("ember"));
    HOLO_EXPECT(store.activeCustomTheme() == "ember");
    HOLO_EXPECT(store.theme() == holo::Theme::Dark);
    HOLO_EXPECT(store.resolveColorVar("accent") == holo::Color::fromHex("#ff6a00"));
    HOLO_EXPECT(store.resolveColorVar("brand-glow") == holo::Color::fromHex("#ff9933"));
    HOLO_EXPECT(store.resolveColorVar("bg") == holo::Color::fromHex("#11111b"));
    HOLO_EXPECT_NEAR(store.resolveLengthVar("radius", lenCtx), 14.0f, 0.001f);
    HOLO_EXPECT_NEAR(store.resolveLengthVar("chip-gap", lenCtx), 6.5f, 0.001f);

    const std::vector<std::string> colorNames = store.colorVarNames();
    const std::vector<std::string> lengthNames = store.lengthVarNames();
    HOLO_EXPECT(std::find(colorNames.begin(), colorNames.end(), "brand-glow") != colorNames.end());
    HOLO_EXPECT(std::find(lengthNames.begin(), lengthNames.end(), "chip-gap") != lengthNames.end());
    HOLO_EXPECT(store.exportThemeJson().find("\"brand-glow\"") != std::string::npos);

    store.setColorVar("accent", "#00ff00");
    HOLO_EXPECT(store.resolveColorVar("accent") == holo::Color::fromHex("#00ff00"));
    store.resetUserVars();
    HOLO_EXPECT(store.resolveColorVar("accent") == holo::Color::fromHex("#ff6a00"));

    store.registerTheme(
        "ember",
        holo::ThemePreset{holo::Theme::Light}
            .color("accent", "#e11d48"));
    HOLO_EXPECT(store.theme() == holo::Theme::Light);
    HOLO_EXPECT(store.resolveColorVar("accent") == holo::Color::fromHex("#e11d48"));
    HOLO_EXPECT(store.resolveColorVar("bg") == holo::Color::fromHex("#f1f5f9"));

    HOLO_EXPECT(store.unregisterTheme("ember"));
    HOLO_EXPECT(!store.unregisterTheme("ember"));
    HOLO_EXPECT(!store.hasTheme("ember"));
    HOLO_EXPECT(store.activeCustomTheme().empty());
    HOLO_EXPECT(store.resolveColorVar("accent") == holo::Color::fromHex("#2563eb"));

    HOLO_EXPECT(store.setTheme("paper"));
    store.setTheme(holo::Theme::Nord);
    HOLO_EXPECT(store.activeCustomTheme().empty());
    HOLO_EXPECT(store.theme() == holo::Theme::Nord);
}

HOLO_TEST(Context_CustomThemeFreeFunctions_RegisterAndSwitchThemes) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    holo::registerTheme(
        "sunset",
        holo::ThemePreset{holo::Theme::Dark}
            .color("accent", "#ff5e3a")
            .length("radius", 18));
    HOLO_EXPECT(holo::hasTheme("sunset"));
    HOLO_EXPECT(holo::setTheme("sunset"));
    HOLO_EXPECT(holo::activeCustomTheme() == "sunset");
    HOLO_EXPECT(holo::customThemeNames().size() == 1u);

    const holo::ComputedStyle resolved = ui.resolveStyle(
        holo::style().background(holo::var("accent")).radius(holo::var("radius")));
    HOLO_EXPECT(resolved.background.startColor == holo::Color::fromHex("#ff5e3a"));
    HOLO_EXPECT_NEAR(resolved.radii.topLeft, 18.0f, 0.001f);

    HOLO_EXPECT(holo::unregisterTheme("sunset"));
    HOLO_EXPECT(!holo::hasTheme("sunset"));
    HOLO_EXPECT(holo::activeCustomTheme().empty());
    ui.endFrame();
}
