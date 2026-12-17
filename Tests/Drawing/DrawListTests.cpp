#include "Drawing/DrawList.h"
#include "Icons/Icon.h"
#include "Icons/SvgPath.h"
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
