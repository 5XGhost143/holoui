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

#include <optional>
#include <string>

namespace holo {
struct StyleResolveContext {
    Vec2 parentSize = Vec2(0.0f, 0.0f);
    Vec2 viewportSize = Vec2(1280.0f, 720.0f);
    float rootFontSize = 16.0f;
    const StyleStore* store = nullptr;
    bool hovered = false;
    bool active = false;
    bool focused = false;
    bool focusVisible = false;
    bool disabled = false;
    bool checked = false;
    bool hasFocusedChild = false;
    bool hasHoveredChild = false;
    bool hasActiveChild = false;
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
    std::optional<float> width;
    std::optional<float> height;
    float minWidth = 0.0f;
    std::optional<float> maxWidth;
    float minHeight = 0.0f;
    std::optional<float> maxHeight;
    std::optional<float> aspectRatio;

    EdgeValues padding;
    EdgeValues margin;
    bool marginLeftAuto = false;
    bool marginRightAuto = false;
    bool marginTopAuto = false;
    bool marginBottomAuto = false;

    float borderWidth = 0.0f;
    Color borderColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    float outlineWidth = 0.0f;
    Color outlineColor = Color(0.0f, 0.0f, 0.0f, 0.0f);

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

    std::optional<GridTemplate> gridColumns;
    int columnStart = 0;
    int columnEnd = 0;
    int rowStart = 0;
    int rowEnd = 0;

    CornerRadii radii;
    Shadow outerShadow;
    Shadow insetShadow;
    Shadow textShadow;

    float backdropBlur = 0.0f;
    float blur = 0.0f;
    float brightness = 1.0f;
    float grayscale = 0.0f;

    std::string fontFamily = "default";
    float fontSize = 16.0f;
    int fontWeight = 400;
    float lineHeight = 1.4f;
    float letterSpacing = 0.0f;
    TextAlign textAlign = TextAlign::Left;
    bool ellipsis = false;
    int lineClamp = 0;
    bool textBalance = false;
    bool textWrap = true;

    Vec2 translate;
    Vec2 scale = Vec2(1.0f, 1.0f);
    float rotateDegrees = 0.0f;
    AlignMode transformOrigin = AlignMode::Center;

    CursorKind cursor = CursorKind::Default;
    OverflowMode overflow = OverflowMode::Visible;
    bool smoothScroll = false;
    int zIndex = 0;
    PositionMode positionMode = PositionMode::Relative;
    std::optional<float> top;
    std::optional<float> right;
    std::optional<float> bottom;
    std::optional<float> left;
    bool visible = true;

    ShapeStyle toShapeStyle() const;
    TextStyle toTextStyle() const;

    static ComputedStyle resolve(
        const Style& declared,
        const ComputedStyle* parentComputed,
        const StyleResolveContext& context);

private:
    static bool hasActiveOverrides(const Style& declared, const StyleResolveContext& context);
    static Style flattenActiveStates(const Style& declared, const StyleResolveContext& context);
};
}
