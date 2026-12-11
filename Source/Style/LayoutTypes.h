#pragma once

#include "Style/Length.h"

#include <cstdint>
#include <vector>

namespace holo {
enum class DisplayMode : uint8_t {
    Flex = 0,
    Grid = 1,
    None = 2
};

enum class FlexDirection : uint8_t {
    Row = 0,
    Column = 1
};

inline constexpr FlexDirection Row = FlexDirection::Row;
inline constexpr FlexDirection Column = FlexDirection::Column;

enum class JustifyContent : uint8_t {
    Start = 0,
    Center,
    End,
    SpaceBetween,
    SpaceAround,
    SpaceEvenly
};

inline constexpr JustifyContent Start = JustifyContent::Start;
inline constexpr JustifyContent End = JustifyContent::End;
inline constexpr JustifyContent SpaceBetween = JustifyContent::SpaceBetween;
inline constexpr JustifyContent SpaceAround = JustifyContent::SpaceAround;
inline constexpr JustifyContent SpaceEvenly = JustifyContent::SpaceEvenly;

enum class AlignMode : uint8_t {
    Stretch = 0,
    Start,
    Center,
    End
};

inline constexpr AlignMode Stretch = AlignMode::Stretch;
inline constexpr AlignMode Center = AlignMode::Center;

enum class PositionMode : uint8_t {
    Relative = 0,
    Absolute = 1
};

inline constexpr PositionMode Relative = PositionMode::Relative;
inline constexpr PositionMode Absolute = PositionMode::Absolute;

enum class OverflowMode : uint8_t {
    Visible = 0,
    Hidden = 1,
    Scroll = 2
};

inline constexpr OverflowMode Visible = OverflowMode::Visible;
inline constexpr OverflowMode Hidden = OverflowMode::Hidden;
inline constexpr OverflowMode Scroll = OverflowMode::Scroll;

enum class CursorKind : uint8_t {
    Default = 0,
    Pointer,
    Text,
    Grab,
    NotAllowed
};

inline constexpr CursorKind Pointer = CursorKind::Pointer;

enum class WidgetType : uint8_t {
    Any = 0,
    Window,
    Box,
    Text,
    Button,
    Checkbox,
    Toggle,
    Slider,
    TextInput,
    Image,
    ScrollArea,
    Separator
};

inline constexpr WidgetType Window = WidgetType::Window;
inline constexpr WidgetType Box = WidgetType::Box;
inline constexpr WidgetType Text = WidgetType::Text;
inline constexpr WidgetType Button = WidgetType::Button;
inline constexpr WidgetType Checkbox = WidgetType::Checkbox;
inline constexpr WidgetType Toggle = WidgetType::Toggle;
inline constexpr WidgetType Slider = WidgetType::Slider;
inline constexpr WidgetType TextInput = WidgetType::TextInput;
inline constexpr WidgetType Image = WidgetType::Image;
inline constexpr WidgetType ScrollArea = WidgetType::ScrollArea;
inline constexpr WidgetType Separator = WidgetType::Separator;

struct AutoFillTag {
};

inline constexpr AutoFillTag AutoFill{};

struct SubgridTag {
};

inline constexpr SubgridTag Subgrid{};

enum class TrackUnit : uint8_t {
    Fixed = 0,
    Fraction,
    MinMax
};

struct GridTrack {
    TrackUnit unit = TrackUnit::Fraction;
    Length minLength = Length::unset();
    Length maxLength = Length::unset();
    float fraction = 1.0f;

    GridTrack() = default;
    GridTrack(const Length& fixedLength);
};

struct GridTemplate {
    std::vector<GridTrack> tracks;
    bool autoFill = false;
    bool subgrid = false;
    GridTrack repeatedTrack;
};

GridTrack fr(float weight);
GridTrack minmax(const Length& minimum, const GridTrack& maximum);
GridTrack minmax(const Length& minimum, const Length& maximum);
GridTemplate repeat(int count, const GridTrack& track);
GridTemplate repeat(AutoFillTag, const GridTrack& track);

enum class ConditionKind : uint8_t {
    HasFocusedChild = 0,
    HasHoveredChild,
    HasActiveChild,
    WidthBelow,
    WidthAbove,
    HeightBelow,
    HeightAbove
};

struct StyleCondition {
    ConditionKind kind = ConditionKind::HasFocusedChild;
    float threshold = 0.0f;
    bool negated = false;
};

inline constexpr StyleCondition hasFocusedChild{ConditionKind::HasFocusedChild, 0.0f, false};
inline constexpr StyleCondition hasHoveredChild{ConditionKind::HasHoveredChild, 0.0f, false};
inline constexpr StyleCondition hasActiveChild{ConditionKind::HasActiveChild, 0.0f, false};

StyleCondition widthBelow(float pixels);
StyleCondition widthAbove(float pixels);
StyleCondition heightBelow(float pixels);
StyleCondition heightAbove(float pixels);
StyleCondition notWhen(const StyleCondition& condition);

enum class EasingKind : uint8_t {
    Linear = 0,
    Ease,
    EaseIn,
    EaseOut,
    EaseInOut,
    CubicBezier,
    Spring
};

inline constexpr EasingKind Linear = EasingKind::Linear;
inline constexpr EasingKind Ease = EasingKind::Ease;
inline constexpr EasingKind EaseIn = EasingKind::EaseIn;
inline constexpr EasingKind EaseOut = EasingKind::EaseOut;
inline constexpr EasingKind EaseInOut = EasingKind::EaseInOut;
inline constexpr EasingKind Spring = EasingKind::Spring;

enum class TransitionProperty : uint8_t {
    All = 0,
    Background,
    ColorProp,
    BorderColor,
    Opacity,
    Transform
};

inline constexpr TransitionProperty All = TransitionProperty::All;
inline constexpr TransitionProperty Background = TransitionProperty::Background;

inline constexpr int Infinite = -1;
}
