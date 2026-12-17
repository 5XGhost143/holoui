#pragma once

#include "Drawing/Brush.h"
#include "Drawing/Color.h"
#include "Drawing/Shadow.h"
#include "Drawing/ShapeStyle.h"
#include "Geometry/CornerRadii.h"
#include "Geometry/Vec2.h"
#include "Style/Style.h"
#include "Style/StyleStore.h"
#include "Text/TextStyle.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace holo {
class FrameArena;

struct StyleResolveContext {
    Vec2 parentSize = Vec2(0.0f, 0.0f);
    Vec2 viewportSize = Vec2(1280.0f, 720.0f);
    float rootFontSize = 16.0f;
    const StyleStore* store = nullptr;
    FrameArena* arena = nullptr;
    std::vector<GridTemplate>* gridTemplates = nullptr;
    size_t* gridTemplateCount = nullptr;
    bool* outUsedContainerSize = nullptr;
    bool* outUsedParentWidth = nullptr;
    bool* outUsedParentHeight = nullptr;
    bool hovered = false;
    bool active = false;
    bool focused = false;
    bool focusVisible = false;
    bool disabled = false;
    bool checked = false;
    bool hasFocusedChild = false;
    bool hasHoveredChild = false;
    bool hasActiveChild = false;
    bool reducedMotion = false;
    float containerWidth = 0.0f;
    float containerHeight = 0.0f;
};

struct EdgeValues {
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
    float left = 0.0f;

    float horizontal() const {
        return left + right;
    }

    float vertical() const {
        return top + bottom;
    }
};

struct ComputedStyle {
    struct RareData {
        std::optional<float> aspectRatio;
        ObjectFit objectFit = ObjectFit::Fill;

        float outlineWidth = 0.0f;
        Color outlineColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
        float outlineOffset = 0.0f;

        std::optional<Color> accentColor;
        std::optional<Color> caretColor;
        std::optional<Color> selectionColor;

        float divideWidth = 0.0f;
        Color divideColor = Color(0.0f, 0.0f, 0.0f, 0.0f);

        int32_t gridTemplateIndex = -1;
        bool gridAutoFlowDense = false;
        int columnStart = 0;
        int columnEnd = 0;
        int rowStart = 0;
        int rowEnd = 0;

        bool squircle = false;
        ClipShape clipShape = ClipShape::None;
        float maskFadeTop = 0.0f;
        float maskFadeBottom = 0.0f;
        Shadow outerShadow;
        Shadow secondaryShadow;
        Shadow insetShadow;
        Shadow textShadow;

        float backdropBlur = 0.0f;
        float blur = 0.0f;
        float brightness = 1.0f;
        float grayscale = 0.0f;
        float saturate = 1.0f;
        float contrast = 1.0f;
        float hueRotateDegrees = 0.0f;
        float sepia = 0.0f;
        float invert = 0.0f;
        BlendMode blendMode = BlendMode::Normal;

        float underlineOffset = 2.0f;
        float decorationThickness = 1.5f;
        TextTransform textTransform = TextTransform::None;
        bool tabularNums = false;
        WhiteSpace whiteSpace = WhiteSpace::Normal;
        Brush textGradient = Brush::none();
        bool ellipsis = false;
        int lineClamp = 0;
        bool textBalance = false;

        float rotateXDegrees = 0.0f;
        float rotateYDegrees = 0.0f;
        Vec2 skewDegrees;
        float perspective = 0.0f;
        AlignMode transformOrigin = AlignMode::Center;

        OverflowMode overflow = OverflowMode::Visible;
        bool smoothScroll = false;
        ScrollSnapType scrollSnap = ScrollSnapType::None;
        AlignMode scrollSnapAlign = AlignMode::Start;
        bool overscrollContain = false;
        float scrollbarWidth = 0.0f;
        Color scrollbarColor = Color(1.0f, 1.0f, 1.0f, 0.25f);
        bool scrollbarGutterStable = false;
        bool userSelect = true;

        std::string_view anchorName;
        std::string_view positionAnchor;
        AlignMode positionAreaY = AlignMode::End;
        AlignMode positionAreaX = AlignMode::Center;
        bool windowDragRegion = false;

        bool hasInheritedOverrides = false;
        bool hasOwnBoxRare = false;
    };

    static const RareData* defaultRareData();

    std::optional<float> width;
    std::optional<float> height;
    float minWidth = 0.0f;
    std::optional<float> maxWidth;
    float minHeight = 0.0f;
    std::optional<float> maxHeight;

    EdgeValues padding;
    EdgeValues margin;
    bool marginLeftAuto = false;
    bool marginRightAuto = false;
    bool marginTopAuto = false;
    bool marginBottomAuto = false;

    float borderWidth = 0.0f;
    Color borderColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    BorderStyle borderStyle = BorderStyle::Solid;

    Brush background = Brush::none();
    Color textColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
    float opacity = 1.0f;

    DisplayMode display = DisplayMode::Flex;
    FlexDirection flexDirection = FlexDirection::Column;
    float rowGap = 0.0f;
    float columnGap = 0.0f;
    JustifyContent justifyContent = JustifyContent::Start;
    AlignMode alignItems = AlignMode::Stretch;
    std::optional<AlignMode> alignSelf;
    float flexGrow = 0.0f;
    float flexShrink = 1.0f;
    bool flexWrap = false;

    CornerRadii radii;

    std::string_view fontFamily = "default";
    float fontSize = 16.0f;
    int fontWeight = 400;
    float lineHeight = 1.4f;
    float letterSpacing = 0.0f;
    TextAlign textAlign = TextAlign::Left;
    TextDecoration textDecoration = TextDecoration::None;
    bool textWrap = true;

    Vec2 translate;
    Vec2 scale = Vec2(1.0f, 1.0f);
    float rotateDegrees = 0.0f;

    CursorKind cursor = CursorKind::Default;
    bool pointerEvents = true;

    int zIndex = 0;
    PositionMode positionMode = PositionMode::Relative;
    std::optional<float> top;
    std::optional<float> right;
    std::optional<float> bottom;
    std::optional<float> left;
    bool visible = true;

    const RareData* rare = defaultRareData();

    void applyAnimatedOuterShadow(const Shadow& shadow, FrameArena* arena);
    ShapeStyle toShapeStyle() const;
    TextStyle toTextStyle() const;

    static void resolveInto(
        const Style& declared,
        const ComputedStyle* parentComputed,
        const StyleResolveContext& context,
        ComputedStyle& out);
    static ComputedStyle resolve(
        const Style& declared,
        const ComputedStyle* parentComputed,
        const StyleResolveContext& context);

private:
    static bool hasActiveOverrides(const Style& declared, const StyleResolveContext& context);
    static void flattenActiveStates(
        const Style& declared,
        const StyleResolveContext& context,
        Style& outActive);
};
}
