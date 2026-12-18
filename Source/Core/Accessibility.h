#pragma once

#include "Geometry/Rect.h"
#include "Layout/LayoutNode.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace holo {
struct AccessibleNode {
    uint64_t id = 0;
    NodeId layoutNode = kInvalidNode;
    NodeId parentLayoutNode = kInvalidNode;
    AccessibleRole role = AccessibleRole::Unknown;
    std::string name;
    std::string value;
    double minValue = 0.0;
    double maxValue = 1.0;
    double numericValue = 0.0;
    bool hasRangeValue = false;
    bool hasExpandState = false;
    bool expanded = false;
    bool selected = false;
    bool readOnly = false;
    bool multiLine = false;
    bool isPassword = false;
    bool hasToggleState = false;
    Rect bounds;
    bool focused = false;
    bool disabled = false;
    bool checked = false;
    std::vector<size_t> childIndices;
};

struct AccessibilityCallbacks {
    std::function<void(std::span<const AccessibleNode> tree)> onTreeUpdated;
    std::function<void(const AccessibleNode& focusedNode)> onFocusChanged;
    std::function<void(
        uint64_t nodeId,
        AccessibleAction action,
        std::string_view valueArg)> onActionRequested;
};

class AccessibilityTree {
public:
    static AccessibleRole roleForWidget(WidgetType type);
    static void build(
        std::span<const LayoutNode> nodes,
        std::vector<AccessibleNode>& outNodes);
};
}
