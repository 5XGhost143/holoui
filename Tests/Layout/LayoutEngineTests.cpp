#include "Core/Holo.h"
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
