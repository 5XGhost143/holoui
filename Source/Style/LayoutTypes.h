#pragma once

#include "Style/Length.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
enum class DisplayMode : uint8_t {
    Flex = 0,
    Grid = 1,
    None = 2
};

enum class FlexDirection : uint8_t {
    Row = 0,
    Column = 1,
    RowReverse = 2,
    ColumnReverse = 3
};

inline constexpr FlexDirection Row = FlexDirection::Row;
inline constexpr FlexDirection Column = FlexDirection::Column;
inline constexpr FlexDirection RowReverse = FlexDirection::RowReverse;
inline constexpr FlexDirection ColumnReverse = FlexDirection::ColumnReverse;

enum class BoxSizing : uint8_t {
    BorderBox = 0,
    ContentBox = 1
};

inline constexpr BoxSizing BorderBox = BoxSizing::BorderBox;
inline constexpr BoxSizing ContentBox = BoxSizing::ContentBox;

enum class VisibilityMode : uint8_t {
    Visible = 0,
    Hidden = 1
};

enum class TextDecorationStyle : uint8_t {
    Solid = 0,
    Dashed = 1,
    Dotted = 2,
    Wavy = 3
};

enum class AnimationDirection : uint8_t {
    Normal = 0,
    Reverse = 1,
    Alternate = 2,
    AlternateReverse = 3
};

enum class AnimationFillMode : uint8_t {
    None = 0,
    Forwards = 1,
    Backwards = 2,
    Both = 3
};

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
    End,
    Baseline
};

inline constexpr AlignMode Stretch = AlignMode::Stretch;
inline constexpr AlignMode Center = AlignMode::Center;
inline constexpr AlignMode Baseline = AlignMode::Baseline;

enum class PositionMode : uint8_t {
    Relative = 0,
    Absolute = 1,
    Sticky = 2
};

inline constexpr PositionMode Relative = PositionMode::Relative;
inline constexpr PositionMode Absolute = PositionMode::Absolute;
inline constexpr PositionMode Sticky = PositionMode::Sticky;

enum class OverflowMode : uint8_t {
    Visible = 0,
    Hidden = 1,
    Scroll = 2
};

inline constexpr OverflowMode Visible = OverflowMode::Visible;
inline constexpr OverflowMode Hidden = OverflowMode::Hidden;
inline constexpr OverflowMode Scroll = OverflowMode::Scroll;

enum class BorderStyle : uint8_t {
    Solid = 0,
    Dashed = 1,
    Dotted = 2,
    Double = 3
};

inline constexpr BorderStyle Solid = BorderStyle::Solid;
inline constexpr BorderStyle Dashed = BorderStyle::Dashed;
inline constexpr BorderStyle Dotted = BorderStyle::Dotted;
inline constexpr BorderStyle Double = BorderStyle::Double;

enum class ClipShape : uint8_t {
    None = 0,
    Circle = 1,
    Ellipse = 2,
    Inset = 3
};

inline constexpr ClipShape ClipCircle = ClipShape::Circle;
inline constexpr ClipShape ClipEllipse = ClipShape::Ellipse;

enum class BlendMode : uint8_t {
    Normal = 0,
    Multiply = 1,
    Screen = 2,
    Overlay = 3
};

enum class TextDecoration : uint8_t {
    None = 0,
    Underline = 1,
    LineThrough = 2
};

inline constexpr TextDecoration Underline = TextDecoration::Underline;
inline constexpr TextDecoration LineThrough = TextDecoration::LineThrough;

enum class TextTransform : uint8_t {
    None = 0,
    Uppercase = 1,
    Lowercase = 2,
    Capitalize = 3
};

inline constexpr TextTransform Uppercase = TextTransform::Uppercase;
inline constexpr TextTransform Lowercase = TextTransform::Lowercase;
inline constexpr TextTransform Capitalize = TextTransform::Capitalize;

enum class FontStyle : uint8_t {
    Normal = 0,
    Italic = 1
};

inline constexpr FontStyle Italic = FontStyle::Italic;

enum class WhiteSpace : uint8_t {
    Normal = 0,
    Nowrap = 1,
    Pre = 2,
    PreWrap = 3
};

enum class ScrollSnapType : uint8_t {
    None = 0,
    X = 1,
    Y = 2,
    Both = 3
};

enum class ObjectFit : uint8_t {
    Fill = 0,
    Contain = 1,
    Cover = 2
};

inline constexpr ObjectFit Contain = ObjectFit::Contain;
inline constexpr ObjectFit Cover = ObjectFit::Cover;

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

struct AutoFitTag {
};

inline constexpr AutoFitTag AutoFit{};

struct SubgridTag {
};

inline constexpr SubgridTag Subgrid{};

enum class TrackUnit : uint8_t {
    Fixed = 0,
    Fraction,
    MinMax,
    MinContent,
    MaxContent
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
    bool autoFit = false;
    bool subgrid = false;
    bool denseFlow = false;
    GridTrack repeatedTrack;
};

GridTrack fr(float weight);
GridTrack minmax(const Length& minimum, const GridTrack& maximum);
GridTrack minmax(const Length& minimum, const Length& maximum);
GridTemplate repeat(int count, const GridTrack& track);
GridTemplate repeat(AutoFillTag, const GridTrack& track);
GridTemplate repeat(AutoFitTag, const GridTrack& track);

enum class ConditionKind : uint8_t {
    HasFocusedChild = 0,
    HasHoveredChild,
    HasActiveChild,
    WidthBelow,
    WidthAbove,
    HeightBelow,
    HeightAbove,
    ReducedMotion
};

struct StyleCondition {
    ConditionKind kind = ConditionKind::HasFocusedChild;
    float threshold = 0.0f;
    bool negated = false;
};

inline constexpr StyleCondition hasFocusedChild{ConditionKind::HasFocusedChild, 0.0f, false};
inline constexpr StyleCondition hasHoveredChild{ConditionKind::HasHoveredChild, 0.0f, false};
inline constexpr StyleCondition hasActiveChild{ConditionKind::HasActiveChild, 0.0f, false};
inline constexpr StyleCondition reducedMotion{ConditionKind::ReducedMotion, 0.0f, false};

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
    Transform,
    Radius,
    Width,
    Height,
    LayoutSize
};

inline constexpr TransitionProperty All = TransitionProperty::All;
inline constexpr TransitionProperty Background = TransitionProperty::Background;

enum class WindowHitZone : uint8_t {
    Client = 0,
    TitleBarDrag = 1,
    MinimizeButton = 2,
    MaximizeButton = 3,
    CloseButton = 4
};

enum class DrawerSide : uint8_t {
    Left = 0,
    Right = 1,
    Top = 2,
    Bottom = 3
};

enum class ToastVariant : uint8_t {
    Info = 0,
    Success = 1,
    Warning = 2,
    Error = 3
};

enum class ToastPosition : uint8_t {
    TopRight = 0,
    BottomRight = 1,
    TopLeft = 2,
    BottomLeft = 3,
    TopCenter = 4,
    BottomCenter = 5
};

enum class BadgeVariant : uint8_t {
    Neutral = 0,
    Accent = 1,
    Success = 2,
    Warning = 3,
    Danger = 4,
    Outline = 5
};

enum class TitleBarStylePreset : uint8_t {
    Windows = 0,
    MacOS = 1
};

enum class AccessibleRole : uint8_t {
    Unknown = 0,
    Window,
    Pane,
    Text,
    Button,
    CheckBox,
    Switch,
    Slider,
    TextBox,
    Image,
    ScrollArea,
    Separator,
    ListItem,
    Menu,
    MenuItem,
    Tab,
    TabPanel,
    Dialog,
    Tree,
    TreeItem,
    ProgressBar,
    ComboBox
};

enum class AccessibleAction : uint8_t {
    Focus = 0,
    Invoke,
    Toggle,
    Expand,
    Collapse,
    SetValue,
    SetNumericValue,
    Select,
    ScrollIntoView
};

inline constexpr int Infinite = -1;
}
