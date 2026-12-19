#pragma once

#include "Drawing/DrawCommand.h"
#include "Geometry/Rect.h"
#include "Geometry/Vec2.h"
#include "Icons/Icon.h"
#include "Style/ComputedStyle.h"
#include "Style/Style.h"
#include "Text/TextLayout.h"

#include <cstdint>
#include <string>
#include <vector>

namespace holo {
using NodeId = int32_t;
inline constexpr NodeId kInvalidNode = -1;
inline constexpr uint32_t kNoOwnedDefaultStyle = 0xFFFFFFFFu;

struct NodeInteractionFlags {
    bool hovered = false;
    bool active = false;
    bool focused = false;
    bool focusVisible = false;
    bool disabled = false;
    bool checked = false;
    bool hasFocusedChild = false;
    bool hasHoveredChild = false;
    bool hasActiveChild = false;
};

enum class NodeVisualOverlay : uint8_t {
    None = 0,
    Checkmark,
    Caret,
    RadioDot,
    Icon,
    Spinner
};

struct NodeAccessibilityMeta {
    AccessibleRole roleOverride = AccessibleRole::Unknown;
    std::string value;
    double numericValue = 0.0;
    double minValue = 0.0;
    double maxValue = 1.0;
    bool hasRangeValue = false;
    bool hasExpandState = false;
    bool expanded = false;
    bool selected = false;
    bool readOnly = false;
    bool multiLine = false;
    bool isPassword = false;
    bool hasToggleState = false;
};

struct LayoutNode {
    uint64_t stableKey = 0;
    WidgetType widgetType = WidgetType::Box;
    NodeId parent = kInvalidNode;
    std::vector<NodeId> children;

    const Style* sharedDefaultStyle = nullptr;
    uint32_t ownedDefaultIndex = kNoOwnedDefaultStyle;
    Style declaredStyle;
    ComputedStyle computed;
    NodeInteractionFlags flags;
    bool hasAncestorChildRules = false;

    std::string textContent;
    std::vector<RichTextSpan> richSpans;
    Vec2 intrinsicContentSize;
    TextureId imageTexture = kNoTexture;
    NodeVisualOverlay overlay = NodeVisualOverlay::None;
    float caretOffsetX = 0.0f;
    float caretOffsetY = 0.0f;
    bool hasExplicitCaretY = false;
    float selectionStartX = 0.0f;
    float selectionEndX = 0.0f;
    std::vector<std::pair<float, float>> textSelectionSpans;
    size_t selectionStartByte = 0;
    size_t selectionEndByte = 0;
    bool hasByteSelection = false;
    bool hasTextSelection = false;
    float imeStartX = 0.0f;
    float imeEndX = 0.0f;
    bool hasImeComposition = false;
    IconKind iconKind = IconKind::None;
    std::string svgPath;
    uint64_t svgDocKey = 0;
    bool svgFilled = false;
    float svgViewBox = 24.0f;
    float iconStrokeWidth = 2.0f;
    float spinnerAngle = 0.0f;
    WindowHitZone windowHitZone = WindowHitZone::Client;

    Vec2 scrollOffset;
    Vec2 maxScroll;
    Vec2 contentExtent;

    Rect borderBox;
    Rect contentBox;
    Rect clipBox;
    bool hasClip = false;

    std::optional<float> animatedWidth;
    std::optional<float> animatedHeight;

    std::vector<float> resolvedGridTrackOffsets;
    std::vector<float> resolvedGridTrackWidths;

    NodeAccessibilityMeta a11y;
};
}
