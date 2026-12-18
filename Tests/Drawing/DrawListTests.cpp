#include "Drawing/DrawList.h"
#include "Icons/Icon.h"
#include "Icons/SvgDocument.h"
#include "Icons/SvgPath.h"
#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"
#include "Text/TextStyle.h"
#include "TestRegistry.h"

HOLO_TEST(AddFilledRect_WhenSameClipAndTexture_BatchesIntoSingleCommand) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 800.0f, 600.0f));

    list.addFilledRect(holo::Rect(10.0f, 10.0f, 100.0f, 50.0f), holo::rgb(255, 0, 0));
    list.addFilledRect(holo::Rect(120.0f, 10.0f, 100.0f, 50.0f), holo::rgb(0, 255, 0));

    HOLO_EXPECT(list.vertices().size() == 8);
    HOLO_EXPECT(list.indices().size() == 12);
    HOLO_EXPECT(list.commands().size() == 1);
    HOLO_EXPECT(list.commands()[0].indexCount == 12);
}

HOLO_TEST(PushClipRect_WhenClipChanges_SplitsDrawCommandsAndIntersectsParent) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 400.0f, 300.0f));

    list.addFilledRect(holo::Rect(10.0f, 10.0f, 50.0f, 50.0f), holo::rgb(255, 255, 255));
    list.pushClipRect(holo::Rect(100.0f, 100.0f, 500.0f, 500.0f));
    list.addFilledRect(holo::Rect(120.0f, 120.0f, 40.0f, 40.0f), holo::rgb(0, 128, 255));
    list.popClipRect();

    HOLO_EXPECT(list.commands().size() == 2);
    HOLO_EXPECT(list.commands()[1].clipRect == holo::Rect(100.0f, 100.0f, 300.0f, 200.0f));
}

HOLO_TEST(AddFilledRect_WhenCompletelyOutsideClip_SkipsGeometry) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 200.0f, 200.0f));

    list.addFilledRect(holo::Rect(250.0f, 250.0f, 50.0f, 50.0f), holo::rgb(255, 0, 0));

    HOLO_EXPECT(list.isEmpty());
    HOLO_EXPECT(list.commands().empty());
}

HOLO_TEST(AddStyledBox_WhenOuterShadowFillBorderAndInsetShadowPresent_BatchesAllQuadsInOneCommand) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 800.0f, 600.0f));

    holo::ShapeStyle style;
    style.background = holo::linearGradient(90.0f, "#4a8cff", "#a855f7");
    style.radii = holo::CornerRadii(16.0f);
    style.borderWidth = 2.0f;
    style.borderColor = holo::Color::fromHex("#ffffff");
    style.outerShadow = holo::Shadow(0.0f, 6.0f, 16.0f, holo::rgba(0, 0, 0, 0.5f));
    style.insetShadow = holo::Shadow(0.0f, 2.0f, 4.0f, holo::rgba(0, 0, 0, 0.4f), 0.0f, true);

    list.addStyledBox(holo::Rect(100.0f, 100.0f, 240.0f, 120.0f), style);

    HOLO_EXPECT(list.vertices().size() == 12);
    HOLO_EXPECT(list.indices().size() == 18);
    HOLO_EXPECT(list.commands().size() == 1);
}

HOLO_TEST(RescaleTextureUvs_WhenMatchingTextureGrows_ScalesOnlyMatchingVertices) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 400.0f, 300.0f));

    constexpr holo::TextureId kAtlasTex = 42u;
    constexpr holo::TextureId kOtherTex = 99u;
    list.addTexturedRect(
        holo::Rect(10.0f, 10.0f, 20.0f, 20.0f),
        holo::Vec2(0.0f, 0.0f),
        holo::Vec2(0.5f, 0.8f),
        holo::rgb(255, 255, 255),
        kAtlasTex);
    list.addTexturedRect(
        holo::Rect(40.0f, 10.0f, 20.0f, 20.0f),
        holo::Vec2(0.0f, 0.0f),
        holo::Vec2(1.0f, 1.0f),
        holo::rgb(255, 255, 255),
        kOtherTex);

    list.rescaleTextureUvs(kAtlasTex, 0.5f, 0.25f);

    HOLO_EXPECT_NEAR(list.vertices()[2].uv.x, 0.25f, 0.001f);
    HOLO_EXPECT_NEAR(list.vertices()[2].uv.y, 0.20f, 0.001f);
    HOLO_EXPECT_NEAR(list.vertices()[6].uv.x, 1.0f, 0.001f);
    HOLO_EXPECT_NEAR(list.vertices()[6].uv.y, 1.0f, 0.001f);
}

HOLO_TEST(AddStyledBox_WhenRingConicAndSquircleConfigured_EmitsExpandedOuterAndBorderAttributes) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 800.0f, 600.0f));

    holo::ShapeStyle style;
    style.background = holo::conicGradient(45.0f, "#ff0000", "#0000ff");
    style.radii = holo::CornerRadii(12.0f);
    style.borderWidth = 2.0f;
    style.borderColor = holo::Color::fromHex("#ffffff");
    style.borderStyle = holo::Dashed;
    style.outlineWidth = 3.0f;
    style.outlineColor = holo::Color::fromHex("#22c55e");
    style.outlineOffset = 4.0f;
    style.squircle = true;
    style.clipShape = holo::ClipCircle;
    style.secondaryShadow = holo::Shadow(0.0f, 4.0f, 8.0f, holo::rgba(0, 0, 0, 0.35f));

    list.addStyledBox(holo::Rect(100.0f, 100.0f, 120.0f, 80.0f), style);

    HOLO_EXPECT(list.vertices().size() >= 12);
    HOLO_EXPECT(list.commands().size() == 1);
    bool foundSquircleDashedQuad = false;
    for (const holo::DrawVertex& v : list.vertices()) {
        if (v.borderStyle > 0.5f && v.squircleFactor > 0.5f && v.clipShape > 0.5f) {
            foundSquircleDashedQuad = true;
            break;
        }
    }
    HOLO_EXPECT(foundSquircleDashedQuad);
}

HOLO_TEST(SvgPathIconsAndArcs_WhenDrawnIntoList_GeneratesCleanTriangles) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 400.0f, 400.0f));

    holo::drawIcon(list, holo::IconKind::Settings, holo::Rect(10.0f, 10.0f, 24.0f, 24.0f), holo::rgb(255, 255, 255));
    const size_t afterIconVerts = list.vertices().size();
    HOLO_EXPECT(afterIconVerts > 12);

    holo::SvgPath::draw(
        list,
        "M2 2 L20 2 L20 20 L12 10 L2 20 Z",
        holo::Rect(50.0f, 50.0f, 32.0f, 32.0f),
        holo::rgb(100, 200, 255),
        2.0f,
        true,
        24.0f);
    HOLO_EXPECT(list.vertices().size() > afterIconVerts);

    const size_t beforeArcIndices = list.indices().size();
    list.addArcStroke(holo::Vec2(120.0f, 120.0f), 14.0f, 0.0f, 3.14f, 3.0f, holo::rgb(255, 255, 255), 16);
    HOLO_EXPECT(list.indices().size() == beforeArcIndices + 16u * 6u);
}

HOLO_TEST(ThreeStopBoxGradientAndBlurredTextShadow_WhenEmitted_PreservesMidStopAndSoftTaps) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 400.0f, 400.0f));

    holo::ShapeStyle gradStyle;
    gradStyle.background = holo::linearGradient(90.0f, "#ff0000", "#00ff00", "#0000ff", 0.35f);
    list.addStyledBox(holo::Rect(10.0f, 10.0f, 100.0f, 40.0f), gradStyle);
    HOLO_EXPECT(list.vertices().size() >= 4u);
    HOLO_EXPECT_NEAR(list.vertices()[0].gradientMidStop, 0.35f, 0.01f);
    HOLO_EXPECT(list.vertices()[0].midColor == holo::rgb(0, 255, 0).toRgba8());

    holo::FontAtlas atlas;
    holo::TextStyle sharpStyle;
    sharpStyle.color = holo::rgb(255, 255, 255);
    sharpStyle.textShadow = holo::Shadow(1.0f, 1.0f, 0.0f, holo::rgba(0, 0, 0, 0.5f));
    const holo::TextLayoutResult layout = holo::TextLayout::build(atlas, "Hi", sharpStyle);
    list.clear();
    list.addTextLayout(layout, holo::Vec2(10.0f, 10.0f), sharpStyle);
    const size_t sharpCount = list.vertices().size();

    holo::TextStyle blurredStyle = sharpStyle;
    blurredStyle.textShadow.blur = 4.0f;
    list.clear();
    list.addTextLayout(layout, holo::Vec2(10.0f, 10.0f), blurredStyle);
    HOLO_EXPECT(list.vertices().size() > sharpCount);
}

HOLO_TEST(PerSideBorders_WhenEmitted_PopulatesAllFourEdgeThicknesses) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 400.0f, 400.0f));

    holo::ShapeStyle boxStyle;
    boxStyle.hasPerSideBorder = true;
    boxStyle.borderTop = 2.0f;
    boxStyle.borderRight = 0.0f;
    boxStyle.borderBottom = 5.0f;
    boxStyle.borderLeft = 3.0f;
    boxStyle.borderColor = holo::rgb(100, 150, 255);
    list.addStyledBox(holo::Rect(10.0f, 10.0f, 120.0f, 60.0f), boxStyle);

    HOLO_EXPECT(list.vertices().size() >= 4u);
    HOLO_EXPECT_NEAR(list.vertices()[0].borderTop, 2.0f, 0.01f);
    HOLO_EXPECT_NEAR(list.vertices()[0].borderRight, 0.0f, 0.01f);
    HOLO_EXPECT_NEAR(list.vertices()[0].borderBottom, 5.0f, 0.01f);
    HOLO_EXPECT_NEAR(list.vertices()[0].borderLeft, 3.0f, 0.01f);
}

HOLO_TEST(MultiStopGradientsNineSliceAndRoundedTexturedRect_WhenEmitted_ProduceExactGeometry) {
    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 400.0f, 400.0f));

    holo::ShapeStyle gradStyle;
    gradStyle.background = holo::linearGradient(90.0f, {
        {holo::rgb(255, 0, 0), 0.0f},
        {holo::rgb(255, 255, 0), 0.25f},
        {holo::rgb(0, 255, 0), 0.5f},
        {holo::rgb(0, 255, 255), 0.75f},
        {holo::rgb(0, 0, 255), 1.0f}
    });
    list.addStyledBox(holo::Rect(0.0f, 0.0f, 100.0f, 50.0f), gradStyle);
    HOLO_EXPECT(list.vertices().size() == 4u);
    HOLO_EXPECT_NEAR(list.vertices()[0].gradientMidStop, 0.25f, 0.01f);
    HOLO_EXPECT_NEAR(list.vertices()[0].gradientStop3, 0.5f, 0.01f);
    HOLO_EXPECT_NEAR(list.vertices()[0].gradientStop4, 0.75f, 0.01f);
    HOLO_EXPECT(list.vertices()[0].stop3Color == holo::rgb(0, 255, 0).toRgba8());
    HOLO_EXPECT(list.vertices()[0].stop4Color == holo::rgb(0, 255, 255).toRgba8());

    list.clear();
    list.addNineSlice(holo::Rect(0.0f, 0.0f, 120.0f, 80.0f), 42u, 10.0f, 12.0f, 10.0f, 12.0f, holo::Vec2(60, 40));
    HOLO_EXPECT(list.vertices().size() == 36u);

    list.clear();
    list.addTexturedRect(
        holo::Rect(0.0f, 0.0f, 64.0f, 64.0f),
        holo::Vec2(0.0f, 0.0f),
        holo::Vec2(1.0f, 1.0f),
        holo::rgb(255, 255, 255),
        42u,
        holo::CornerRadii(12.0f));
    HOLO_EXPECT_NEAR(list.vertices()[0].cornerRadii.topLeft, 12.0f, 0.01f);
    HOLO_EXPECT_NEAR(list.vertices()[0].rectHalfSize.x, 32.0f, 0.01f);
}

HOLO_TEST(SvgDocument_WhenMultiShapeXmlParsed_DrawsAllShapes) {
    const std::string_view xml =
        "<svg viewBox=\"0 0 48 48\">"
        "<rect x=\"2\" y=\"2\" width=\"44\" height=\"44\" fill=\"#223344\"/>"
        "<g transform=\"translate(4,4)\">"
        "<circle cx=\"20\" cy=\"20\" r=\"10\" fill=\"#ff5500\" stroke=\"#ffffff\" stroke-width=\"2\"/>"
        "<path d=\"M10 10 L30 30\" stroke=\"#00ffcc\" stroke-width=\"3\" fill=\"none\"/>"
        "</g></svg>";
    const holo::SvgDocumentData doc = holo::SvgDocument::parse(xml);
    HOLO_EXPECT(doc.isValid());
    HOLO_EXPECT_NEAR(doc.viewBoxWidth, 48.0f, 0.01f);
    HOLO_EXPECT(doc.shapes.size() == 3u);

    holo::DrawList list;
    list.setViewportBounds(holo::Rect(0.0f, 0.0f, 200.0f, 200.0f));
    holo::SvgDocument::draw(list, doc, holo::Rect(0.0f, 0.0f, 96.0f, 96.0f));
    HOLO_EXPECT(!list.isEmpty());
    HOLO_EXPECT(list.vertices().size() > 16u);
}
