#include "Drawing/DrawList.h"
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
