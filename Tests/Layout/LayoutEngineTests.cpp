#include "HoloUI.h"
#include "TestRegistry.h"

HOLO_TEST(Compute_WhenBorderBoxPaddingBorderAndAutoMarginSet_CentersAndPreservesBorderBoxWidth) {
    holo::Context ui;
    ui.beginFrame(1000.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId card = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style()
            .width(400)
            .height(200)
            .margin(30, holo::Auto)
            .padding(20)
            .border(4, "#333333"));

    ui.endFrame();

    const holo::LayoutNode& laidOut = tree.node(card);
    HOLO_EXPECT_NEAR(laidOut.borderBox.x, 300.0f, 0.01f);
    HOLO_EXPECT_NEAR(laidOut.borderBox.y, 30.0f, 0.01f);
    HOLO_EXPECT_NEAR(laidOut.borderBox.width, 400.0f, 0.01f);
    HOLO_EXPECT_NEAR(laidOut.borderBox.height, 200.0f, 0.01f);
    HOLO_EXPECT_NEAR(laidOut.contentBox.x, 324.0f, 0.01f);
    HOLO_EXPECT_NEAR(laidOut.contentBox.width, 352.0f, 0.01f);
    HOLO_EXPECT_NEAR(laidOut.contentBox.height, 152.0f, 0.01f);
}

HOLO_TEST(Compute_WhenFlexRowWithGrowGapAndCenterAlign_DistributesSpaceProperly) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId row = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style()
            .width(500)
            .height(100)
            .flex(holo::Row)
            .gap(20)
            .align(holo::Center));

    const holo::NodeId fixed = tree.addNode(
        row,
        holo::Box,
        holo::style().width(100).height(40));
    const holo::NodeId flexOne = tree.addNode(
        row,
        holo::Box,
        holo::style().height(60).grow(1));
    const holo::NodeId flexTwo = tree.addNode(
        row,
        holo::Box,
        holo::style().height(60).grow(2));

    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(fixed).borderBox.x, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(fixed).borderBox.y, 30.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(fixed).borderBox.width, 100.0f, 0.01f);

    HOLO_EXPECT_NEAR(tree.node(flexOne).borderBox.x, 120.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(flexOne).borderBox.width, 120.0f, 0.01f);

    HOLO_EXPECT_NEAR(tree.node(flexTwo).borderBox.x, 260.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(flexTwo).borderBox.width, 240.0f, 0.01f);
}

HOLO_TEST(Compute_WhenFlexWrapEnabled_WrapsOverflowingItemsOntoNextRow) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId container = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(250).flex(holo::Row).wrap(true).gap(10));

    const holo::NodeId a = tree.addNode(container, holo::Box, holo::style().width(120).height(30));
    const holo::NodeId b = tree.addNode(container, holo::Box, holo::style().width(120).height(30));
    const holo::NodeId c = tree.addNode(container, holo::Box, holo::style().width(120).height(30));

    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(a).borderBox.y, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(b).borderBox.x, 130.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(b).borderBox.y, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(c).borderBox.x, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(c).borderBox.y, 40.0f, 0.01f);
}

HOLO_TEST(Compute_WhenGridAutoFillAndColumnSpanUsed_CalculatesTracksAndSpanningBounds) {
    holo::Context ui;
    ui.beginFrame(1000.0f, 800.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId grid = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style()
            .width(632)
            .grid(holo::repeat(holo::AutoFill, holo::minmax(200, holo::fr(1))))
            .gridGap(16));

    const holo::NodeId wide = tree.addNode(
        grid,
        holo::Box,
        holo::style().column(1, 3).height(50));
    const holo::NodeId third = tree.addNode(
        grid,
        holo::Box,
        holo::style().height(50));
    const holo::NodeId nextRow = tree.addNode(
        grid,
        holo::Box,
        holo::style().height(40));

    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(wide).borderBox.x, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(wide).borderBox.width, 416.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(third).borderBox.x, 432.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(third).borderBox.width, 200.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(nextRow).borderBox.x, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(nextRow).borderBox.y, 66.0f, 0.01f);
}

HOLO_TEST(Compute_WhenAbsoluteChildAndResponsiveWidthBelowUsed_AnchorsAndSwitchesDirection) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId panel = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style()
            .width(420)
            .height(300)
            .flex(holo::Row)
            .gap(10)
            .when(holo::widthBelow(500), holo::style().flex(holo::Column)));

    const holo::NodeId first = tree.addNode(panel, holo::Box, holo::style().height(40));
    const holo::NodeId second = tree.addNode(panel, holo::Box, holo::style().height(40));
    const holo::NodeId badge = tree.addNode(
        panel,
        holo::Box,
        holo::style().position(holo::Absolute).top(8).right(12).width(60).height(24));

    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(first).borderBox.y, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(second).borderBox.y, 50.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(badge).borderBox.x, 348.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(badge).borderBox.y, 8.0f, 0.01f);
}

HOLO_TEST(EndFrame_WhenScrollContainerWheeled_TranslatesChildrenAndClampsToContentExtent) {
    holo::Context ui;

    auto buildScrollScene = [&ui]() -> holo::NodeId {
        auto& tree = ui.layout();
        const holo::NodeId scrollBox = tree.addNode(
            holo::kInvalidNode,
            holo::ScrollArea,
            holo::style().width(200).height(100).overflow(holo::Scroll),
            777u);
        return tree.addNode(
            scrollBox,
            holo::Box,
            holo::style().width(180).height(260));
    };

    ui.beginFrame(400.0f, 300.0f, 50.0f, 50.0f, false);
    const holo::NodeId childInitial = buildScrollScene();
    ui.endFrame();
    HOLO_EXPECT_NEAR(ui.layout().node(childInitial).borderBox.y, 0.0f, 0.01f);

    ui.addScroll(0.0f, -2.0f);
    ui.beginFrame(400.0f, 300.0f, 50.0f, 50.0f, false);
    const holo::NodeId childScrolled = buildScrollScene();
    ui.endFrame();

    HOLO_EXPECT_NEAR(ui.layout().node(childScrolled).borderBox.y, -80.0f, 0.01f);
    HOLO_EXPECT(ui.layout().node(childScrolled).hasClip);
    HOLO_EXPECT(ui.layout().node(childScrolled).clipBox == holo::Rect(0.0f, 0.0f, 200.0f, 100.0f));

    ui.addScroll(0.0f, -20.0f);
    ui.beginFrame(400.0f, 300.0f, 50.0f, 50.0f, false);
    const holo::NodeId childClamped = buildScrollScene();
    ui.endFrame();

    HOLO_EXPECT_NEAR(ui.layout().node(childClamped).borderBox.y, -160.0f, 0.01f);
}

HOLO_TEST(Compute_WhenAutoHeightGridNestedInColumn_SizesContainerToFitAllRowsAndGaps) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId outer = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(420).flex(holo::Column).gap(10));
    const holo::NodeId grid = tree.addNode(
        outer,
        holo::Box,
        holo::style()
            .padding(10)
            .grid(holo::repeat(2, holo::fr(1)))
            .gridGap(12));
    tree.addNode(grid, holo::Box, holo::style().height(40));
    tree.addNode(grid, holo::Box, holo::style().height(40));
    tree.addNode(grid, holo::Box, holo::style().height(50));
    const holo::NodeId footer = tree.addNode(outer, holo::Box, holo::style().height(30));

    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(grid).borderBox.height, 122.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(footer).borderBox.y, 132.0f, 0.01f);
}

HOLO_TEST(Compute_WhenFlexGrowSiblingHitsMaxWidth_RedistributesRemainingSpaceToUnfrozenSiblings) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId row = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(300).height(50).flex(holo::Row));
    const holo::NodeId capped = tree.addNode(
        row,
        holo::Box,
        holo::style().grow(1).maxWidth(80).height(40));
    const holo::NodeId flexible = tree.addNode(
        row,
        holo::Box,
        holo::style().grow(1).height(40));

    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(capped).borderBox.width, 80.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(flexible).borderBox.x, 80.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(flexible).borderBox.width, 220.0f, 0.01f);
}

HOLO_TEST(Compute_WhenStickyAndAnchorPositioningConfigured_ClampsStickyAndPositionsPopover) {
    holo::Context ui;

    auto runFrame = [&](float scrollDelta) {
        if (scrollDelta != 0.0f) {
            ui.addScroll(0.0f, scrollDelta);
        }
        ui.beginFrame(600.0f, 400.0f, 50.0f, 50.0f, false);
        auto& tree = ui.layout();
        const holo::NodeId scrollBox = tree.addNode(
            holo::kInvalidNode,
            holo::ScrollArea,
            holo::style().width(300).height(150).overflow(holo::Scroll),
            888u);
        tree.addNode(
            scrollBox,
            holo::Box,
            holo::style().sticky().top(10).width(280).height(30));
        tree.addNode(scrollBox, holo::Box, holo::style().width(280).height(300));
        ui.endFrame();
    };

    runFrame(0.0f);
    runFrame(-3.0f);

    const holo::LayoutNode& stickyHeader = ui.layout().node(1);
    HOLO_EXPECT_NEAR(stickyHeader.borderBox.y, 10.0f, 0.01f);

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false);
    auto& tree = ui.layout();
    const holo::NodeId trigger = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().position(holo::Absolute).left(100).top(80).width(80).height(30).anchorName("btn"));
    const holo::NodeId popover = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style()
            .width(120)
            .height(50)
            .positionAnchor("btn")
            .positionArea(holo::AlignMode::End, holo::AlignMode::End));
    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(popover).borderBox.x, tree.node(trigger).borderBox.right(), 0.01f);
    HOLO_EXPECT_NEAR(tree.node(popover).borderBox.y, tree.node(trigger).borderBox.bottom(), 0.01f);
}

HOLO_TEST(Compute_WhenAutoFitAndDenseGridConfigured_FillsTracksAndPacksDenseItems) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId grid = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style()
            .width(400)
            .grid(holo::repeat(holo::AutoFit, holo::minmax(holo::px(180), holo::fr(1))))
            .gridAutoFlowDense()
            .gridGap(10));
    const holo::NodeId first = tree.addNode(grid, holo::Box, holo::style().height(40));
    const holo::NodeId wide = tree.addNode(grid, holo::Box, holo::style().column(1, 3).height(40));
    const holo::NodeId packed = tree.addNode(grid, holo::Box, holo::style().height(40));
    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(first).borderBox.x, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(wide).borderBox.y, 50.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(packed).borderBox.x, tree.node(first).borderBox.right() + 10.0f, 0.01f);
    HOLO_EXPECT_NEAR(tree.node(packed).borderBox.y, 0.0f, 0.01f);
}

HOLO_TEST(Compute_WhenChildUsesContainerWidthUnits_ReResolvesWithFinalContainerSize) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    auto& tree = ui.layout();
    const holo::NodeId card = tree.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(300).height(100));
    const holo::NodeId meter = tree.addNode(
        card,
        holo::Box,
        holo::style().width(holo::Length::cqw(50.0f)).height(20));
    ui.endFrame();

    HOLO_EXPECT_NEAR(tree.node(meter).borderBox.width, 150.0f, 0.01f);
}

HOLO_TEST(Compute_WhenScrollbarGutterStableEnabled_ReservesScrollbarWidthWithoutOverflow) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().width(200).height(120).overflow(holo::Scroll).scrollbarWidth(12.0f)
        .scrollbarGutterStable(true));
    holo::box(holo::style().width(holo::percent(100)).height(20));
    holo::end();
    holo::end();
    ui.endFrame();

    const holo::LayoutNode& scroller = ui.layout().node(0);
    const holo::LayoutNode& child = ui.layout().node(1);
    HOLO_EXPECT_NEAR(scroller.contentBox.width, 188.0f, 0.01f);
    HOLO_EXPECT_NEAR(child.borderBox.width, 188.0f, 0.01f);
}

HOLO_TEST(Compute_WhenPerSideBordersSet_ReservesExactEdgeInsets) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().width(200).height(100).borderTop(4).borderBottom(12).borderLeft(6));
    holo::end();
    ui.endFrame();

    const holo::LayoutNode& node = ui.layout().node(0);
    HOLO_EXPECT_NEAR(node.contentBox.x, 6.0f, 0.01f);
    HOLO_EXPECT_NEAR(node.contentBox.y, 4.0f, 0.01f);
    HOLO_EXPECT_NEAR(node.contentBox.width, 194.0f, 0.01f);
    HOLO_EXPECT_NEAR(node.contentBox.height, 84.0f, 0.01f);
}

HOLO_TEST(Compute_WhenOrderBaselineFlexBasisAndGridRowsUsed_LayoutsAccurately) {
    holo::Context ui;
    ui.beginFrame(800.0f, 600.0f, 0.0f, 0.0f, false);

    holo::box(holo::style().width(400).flex(holo::Row).align(holo::Baseline).gap(10));
    holo::text("Big", holo::style().fontSize(30.0f).order(2));
    holo::text("Small", holo::style().fontSize(12.0f).order(1).flexBasis(100));
    holo::end();

    holo::GridTemplate rowsTmpl;
    rowsTmpl.tracks = {holo::Length(40.0f), holo::fr(1.0f)};

    holo::box(holo::style()
        .width(300)
        .height(200)
        .grid(holo::repeat(2, holo::fr(1.0f)))
        .gridRows(rowsTmpl)
        .gridGap(10));
    holo::box(holo::style());
    holo::end();
    holo::box(holo::style());
    holo::end();
    holo::box(holo::style());
    holo::end();
    holo::end();

    ui.endFrame();

    const holo::LayoutNode& bigNode = ui.layout().node(1);
    const holo::LayoutNode& smallNode = ui.layout().node(2);
    HOLO_EXPECT(smallNode.borderBox.x < bigNode.borderBox.x);
    HOLO_EXPECT_NEAR(smallNode.borderBox.width, 100.0f, 0.5f);
    const float bigBaselineY = bigNode.borderBox.y + bigNode.computed.fontSize * 0.8f;
    const float smallBaselineY = smallNode.borderBox.y + smallNode.computed.fontSize * 0.8f;
    HOLO_EXPECT_NEAR(bigBaselineY, smallBaselineY, 0.5f);

    const holo::LayoutNode& row0Cell = ui.layout().node(4);
    const holo::LayoutNode& row1Cell = ui.layout().node(6);
    HOLO_EXPECT_NEAR(row0Cell.borderBox.height, 40.0f, 0.5f);
    HOLO_EXPECT_NEAR(row1Cell.borderBox.y, 50.0f, 0.5f);
    HOLO_EXPECT_NEAR(row1Cell.borderBox.height, 150.0f, 0.5f);
}

HOLO_TEST(ScrollAreaWithFlexGrow_WhenSiblingFixedHeight_DoesNotShrinkHeaderOrBar) {
    holo::Context ui;
    ui.beginFrame(800.0f, 400.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().width(800).height(400).flex(holo::Column));
    holo::beginTitleBar(
        "Header",
        holo::TitleBarStylePreset::Windows,
        nullptr,
        holo::style().height(46).borderBottom(1.0f, "#222222"));
    holo::endTitleBar();
    holo::scrollArea(holo::style().width(holo::percent(100)).grow(1.0f));
    holo::box(holo::style().width(holo::percent(100)).height(1000));
    holo::end();
    holo::end();
    holo::end();
    ui.endFrame();

    const auto nodes = ui.layout().nodes();
    HOLO_EXPECT(nodes.size() >= 6u);
    const holo::LayoutNode& titleBar = nodes[1];
    HOLO_EXPECT_NEAR(titleBar.borderBox.height, 46.0f, 0.5f);
    HOLO_EXPECT_NEAR(titleBar.computed.effectiveBorderTop(), 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(titleBar.computed.effectiveBorderBottom(), 1.0f, 0.01f);

    bool foundScrollArea = false;
    for (const holo::LayoutNode& n : nodes) {
        if (n.widgetType == holo::ScrollArea) {
            foundScrollArea = true;
            HOLO_EXPECT_NEAR(n.borderBox.height, 354.0f, 0.5f);
            HOLO_EXPECT(n.maxScroll.y > 600.0f);
            break;
        }
    }
    HOLO_EXPECT(foundScrollArea);
}

HOLO_TEST(SelectWidget_WhenCustomFontSizeSet_InheritsFontSizeIntoTriggerLabel) {
    holo::Context ui;
    int selected = 0;
    static constexpr std::string_view kItems[] = {"OptA", "OptB"};
    ui.beginFrame(640.0f, 360.0f, 0.0f, 0.0f, false);
    holo::select(
        "Sort",
        selected,
        kItems,
        holo::style().width(160).minHeight(30).fontSize(12));
    ui.endFrame();

    bool foundLabel = false;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.widgetType == holo::Text && n.textContent == "OptA") {
            foundLabel = true;
            HOLO_EXPECT_NEAR(n.computed.fontSize, 12.0f, 0.1f);
        }
    }
    HOLO_EXPECT(foundLabel);
}

HOLO_TEST(LayoutFixes_StickyChildrenAnchorClipFlexShrinkGridRowsAndAbsPercent) {
    holo::LayoutEngine engine;
    holo::FontAtlas atlas;
    holo::StyleStore store;

    const holo::NodeId scroller = engine.addNode(
        holo::kInvalidNode,
        holo::ScrollArea,
        holo::style().width(300).height(200).overflow(holo::Scroll),
        101);
    const holo::NodeId stickyHdr = engine.addNode(
        scroller,
        holo::Box,
        holo::style().width(holo::percent(100)).height(40).sticky().top(0),
        102);
    const holo::NodeId stickyChild = engine.addNode(
        stickyHdr,
        holo::Box,
        holo::style().width(50).height(20),
        103);
    engine.node(scroller).scrollOffset.y = 80.0f;

    const holo::NodeId anchor = engine.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(100).height(40).anchorName("btn"),
        104);
    (void)anchor;
    const holo::NodeId popover = engine.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().position(holo::Absolute).width(160).height(120)
            .overflow(holo::Hidden).positionAnchor("btn"),
        105);
    const holo::NodeId popoverChild = engine.addNode(
        popover,
        holo::Box,
        holo::style().width(80).height(30),
        106);

    const holo::NodeId flexRow = engine.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().flex(holo::Row).width(100).height(40).gap(0),
        107);
    const holo::NodeId shrinkA = engine.addNode(
        flexRow,
        holo::Box,
        holo::style().width(20).height(20).shrink(10.0f),
        108);
    const holo::NodeId shrinkB = engine.addNode(
        flexRow,
        holo::Box,
        holo::style().width(200).height(20).shrink(1.0f),
        109);

    const holo::NodeId gridBox = engine.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(200).height(200)
            .grid(holo::repeat(1, holo::fr(1.0f)))
            .gridRows(holo::repeat(2, holo::fr(1.0f))),
        110);
    const holo::NodeId gridA = engine.addNode(
        gridBox,
        holo::Box,
        holo::style().width(100).height(120),
        111);
    const holo::NodeId gridB = engine.addNode(
        gridBox,
        holo::Box,
        holo::style().width(100),
        112);

    const holo::NodeId absParent = engine.addNode(
        holo::kInvalidNode,
        holo::Box,
        holo::style().width(400).height(200).padding(20),
        113);
    const holo::NodeId absChild = engine.addNode(
        absParent,
        holo::Box,
        holo::style().position(holo::Absolute).width(holo::percent(50)).height(40),
        114);

    engine.compute(holo::Vec2(800.0f, 800.0f), 16.0f, store, atlas, nullptr, 1);

    HOLO_EXPECT_NEAR(engine.node(stickyHdr).borderBox.y, 0.0f, 0.1f);
    HOLO_EXPECT_NEAR(engine.node(stickyChild).borderBox.y, 0.0f, 0.1f);

    HOLO_EXPECT(engine.node(popoverChild).hasClip);
    HOLO_EXPECT(engine.node(popoverChild).clipBox.y >= engine.node(popover).borderBox.y - 0.1f);

    HOLO_EXPECT_NEAR(engine.node(shrinkA).borderBox.width, 0.0f, 0.1f);
    HOLO_EXPECT_NEAR(engine.node(shrinkB).borderBox.width, 100.0f, 0.1f);

    HOLO_EXPECT_NEAR(engine.node(gridA).borderBox.height, 120.0f, 0.1f);
    HOLO_EXPECT_NEAR(engine.node(gridB).borderBox.y, 100.0f, 0.1f);
    HOLO_EXPECT_NEAR(engine.node(gridB).borderBox.height, 100.0f, 0.1f);

    HOLO_EXPECT_NEAR(engine.node(absChild).borderBox.width, 200.0f, 0.1f);
    HOLO_EXPECT_NEAR(engine.node(absChild).computed.width.value_or(0.0f), 200.0f, 0.1f);
}

HOLO_TEST(Context_WhenEffectiveStyleReallocatesOrPooledNodeResets_StaysValid) {
    holo::Context ui;
    ui.loadSystemDefaultFont();
    std::string multiVal = "a\nb";

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false);
    holo::textArea("Multi", multiVal, holo::style().width(200).height(80));
    holo::svgImageFromMemory("<svg viewBox=\"0 0 10 10\"><rect x=\"0\" y=\"0\" width=\"10\" height=\"10\"/></svg>",
        holo::Vec2(20.0f, 20.0f));
    ui.endFrame();

    ui.beginFrame(600.0f, 400.0f, 0.0f, 0.0f, false);
    std::string single = "abc";
    holo::textInput("Single", single, holo::style().width(200).height(38));
    holo::icon(holo::IconKind::Close, 16.0f);
    holo::beginRichText(holo::style().width(200));
    holo::textSpan("Hello");
    holo::endRichText();
    for (int i = 0; i < 64; i++) {
        holo::box(holo::style().width(10).height(10));
        holo::end();
    }
    holo::beginRichText(holo::style().width(200));
    holo::textSpan("World");
    holo::endRichText();
    ui.endFrame();
    HOLO_EXPECT(ui.layout().nodes()[1].svgDocKey == 0u);
    HOLO_EXPECT(!ui.layout().nodes()[0].hasExplicitCaretY);
}

HOLO_TEST(Layout_BoxSizingContentBoxFlexReverseColRowSpanJustifySelfAndOverflowAxes) {
    holo::Context ui;
    bool hiddenBtnClicked = false;

    ui.beginFrame(800.0f, 600.0f, 20.0f, 300.0f, true);
    holo::box(holo::style().width(700).height(500).flex(holo::Column).gap(10));

    holo::box(holo::style()
        .size(100, 50)
        .padding(10)
        .border(5, "#ffffff")
        .boxSizing(holo::ContentBox)
        .insetRing(2, "#00ff00"));
    holo::end();

    holo::box(holo::style().width(300).height(40).flexDirection(holo::RowReverse));
    holo::box(holo::style().size(60, 20));
    holo::end();
    holo::box(holo::style().size(60, 20));
    holo::end();
    holo::end();

    holo::box(holo::style()
        .width(300)
        .grid(holo::repeat(3, holo::fr(1.0f)))
        .gridRows(holo::repeat(2, holo::fr(1.0f))));
    holo::box(holo::style().height(20).colSpan(2).rowSpan(2));
    holo::end();
    holo::box(holo::style().width(40).height(20).justifySelf(holo::Center));
    holo::end();
    holo::box(holo::style().width(40).height(20).placeSelf(holo::End));
    holo::end();
    holo::end();

    holo::box(holo::style().size(100, 60).overflowX(holo::Scroll).overflowY(holo::Hidden));
    holo::box(holo::style().size(250, 120));
    holo::end();
    holo::end();

    holo::box(holo::style().size(120, 40).background("#112233").visibility(holo::VisibilityMode::Hidden));
    if (holo::button("VisChild", holo::style().size(80, 24).visibility(holo::VisibilityMode::Visible))) {
        hiddenBtnClicked = true;
    }
    holo::end();

    holo::end();
    ui.endFrame();

    HOLO_EXPECT(!hiddenBtnClicked);
    HOLO_EXPECT(ui.drawList().vertices().size() >= 8u);

    bool foundContentBox = false;
    bool foundRevPair = false;
    bool foundColSpan = false;
    bool foundJustifyCenter = false;
    bool foundPlaceEnd = false;
    bool foundOverflowAxes = false;

    const auto nodes = ui.layout().nodes();
    for (size_t i = 0; i < nodes.size(); i++) {
        const holo::LayoutNode& n = nodes[i];
        if (n.computed.rare->boxSizing == holo::ContentBox) {
            foundContentBox = true;
            HOLO_EXPECT_NEAR(n.borderBox.width, 130.0f, 0.1f);
            HOLO_EXPECT_NEAR(n.borderBox.height, 80.0f, 0.1f);
            HOLO_EXPECT_NEAR(n.contentBox.width, 100.0f, 0.1f);
            HOLO_EXPECT_NEAR(n.contentBox.height, 50.0f, 0.1f);
        }
        if (n.computed.flexDirection == holo::RowReverse && n.children.size() == 2u) {
            foundRevPair = true;
            const auto& c0 = nodes[static_cast<size_t>(n.children[0])];
            const auto& c1 = nodes[static_cast<size_t>(n.children[1])];
            HOLO_EXPECT(c0.borderBox.x > c1.borderBox.x);
            HOLO_EXPECT_NEAR(c0.borderBox.right(), n.contentBox.right(), 0.1f);
        }
        if (n.computed.rare->columnSpan == 2 && n.computed.rare->rowSpan == 2) {
            foundColSpan = true;
            HOLO_EXPECT_NEAR(n.borderBox.width, 200.0f, 0.2f);
        }
        if (n.computed.rare->justifySelf == holo::Center && !n.computed.alignSelf.has_value()) {
            foundJustifyCenter = true;
            HOLO_EXPECT_NEAR(n.borderBox.x, 230.0f, 0.2f);
        }
        if (n.computed.rare->justifySelf == holo::AlignMode::End && n.computed.alignSelf == holo::AlignMode::End) {
            foundPlaceEnd = true;
            HOLO_EXPECT_NEAR(n.borderBox.x, 260.0f, 0.2f);
        }
        if (n.computed.rare->overflowX == holo::Scroll && n.computed.rare->overflowY == holo::Hidden) {
            foundOverflowAxes = true;
            HOLO_EXPECT(n.maxScroll.x > 100.0f);
            HOLO_EXPECT_NEAR(n.maxScroll.y, 0.0f, 0.01f);
        }
    }

    HOLO_EXPECT(foundContentBox);
    HOLO_EXPECT(foundRevPair);
    HOLO_EXPECT(foundColSpan);
    HOLO_EXPECT(foundJustifyCenter);
    HOLO_EXPECT(foundPlaceEnd);
    HOLO_EXPECT(foundOverflowAxes);
}

HOLO_TEST(Layout_AbsoluteCenterAndAnchorInParent_PlaceChildrenAndHonorExplicitOffsets) {
    holo::Context ui;
    ui.beginFrame(400.0f, 300.0f, 0.0f, 0.0f, false);
    holo::box(holo::style().size(400, 300));
    holo::box(holo::style().size(100, 60).centerInParent());
    holo::end();
    holo::box(holo::style()
        .size(80, 40)
        .margin(0, 12, 16, 0)
        .anchorInParent(holo::AlignMode::End, holo::AlignMode::End));
    holo::end();
    holo::box(holo::style().size(50, 30).centerInParent().left(15).top(25));
    holo::end();
    holo::end();
    ui.endFrame();

    bool foundCenter = false;
    bool foundBottomRight = false;
    bool foundExplicit = false;
    for (const holo::LayoutNode& n : ui.layout().nodes()) {
        if (n.computed.width == 100.0f && n.computed.height == 60.0f) {
            foundCenter = true;
            HOLO_EXPECT_NEAR(n.borderBox.x, 150.0f, 0.1f);
            HOLO_EXPECT_NEAR(n.borderBox.y, 120.0f, 0.1f);
        } else if (n.computed.width == 80.0f && n.computed.height == 40.0f) {
            foundBottomRight = true;
            HOLO_EXPECT_NEAR(n.borderBox.x, 308.0f, 0.1f);
            HOLO_EXPECT_NEAR(n.borderBox.y, 244.0f, 0.1f);
        } else if (n.computed.width == 50.0f && n.computed.height == 30.0f) {
            foundExplicit = true;
            HOLO_EXPECT_NEAR(n.borderBox.x, 15.0f, 0.1f);
            HOLO_EXPECT_NEAR(n.borderBox.y, 25.0f, 0.1f);
        }
    }
    HOLO_EXPECT(foundCenter);
    HOLO_EXPECT(foundBottomRight);
    HOLO_EXPECT(foundExplicit);
}
