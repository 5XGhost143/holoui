#include "Core/Accessibility.h"

namespace holo {
AccessibleRole AccessibilityTree::roleForWidget(WidgetType type) {
    switch (type) {
    case WidgetType::Window:
        return AccessibleRole::Window;
    case WidgetType::Box:
        return AccessibleRole::Pane;
    case WidgetType::Text:
        return AccessibleRole::Text;
    case WidgetType::Button:
        return AccessibleRole::Button;
    case WidgetType::Checkbox:
        return AccessibleRole::CheckBox;
    case WidgetType::Toggle:
        return AccessibleRole::Switch;
    case WidgetType::Slider:
        return AccessibleRole::Slider;
    case WidgetType::TextInput:
        return AccessibleRole::TextBox;
    case WidgetType::Image:
        return AccessibleRole::Image;
    case WidgetType::ScrollArea:
        return AccessibleRole::ScrollArea;
    case WidgetType::Separator:
        return AccessibleRole::Separator;
    default:
        return AccessibleRole::Unknown;
    }
}

void AccessibilityTree::build(
    std::span<const LayoutNode> nodes,
    std::vector<AccessibleNode>& outNodes) {
    outNodes.clear();
    if (nodes.empty()) {
        return;
    }
    outNodes.reserve(nodes.size());
    std::vector<int32_t> layoutToAccessible(nodes.size(), -1);

    for (NodeId i = 0; i < static_cast<NodeId>(nodes.size()); i++) {
        const LayoutNode& node = nodes[static_cast<size_t>(i)];
        if (!node.computed.visible ||
            node.computed.display == DisplayMode::None ||
            node.borderBox.isEmpty()) {
            continue;
        }
        const AccessibleRole resolvedRole = node.a11y.roleOverride != AccessibleRole::Unknown
            ? node.a11y.roleOverride
            : roleForWidget(node.widgetType);
        const bool interactive =
            node.widgetType == WidgetType::Window ||
            node.widgetType == WidgetType::Button ||
            node.widgetType == WidgetType::Checkbox ||
            node.widgetType == WidgetType::Toggle ||
            node.widgetType == WidgetType::Slider ||
            node.widgetType == WidgetType::TextInput ||
            node.widgetType == WidgetType::Text ||
            node.widgetType == WidgetType::Image ||
            node.widgetType == WidgetType::ScrollArea ||
            node.widgetType == WidgetType::Separator ||
            node.a11y.roleOverride != AccessibleRole::Unknown;
        if (!interactive && node.textContent.empty() && !node.flags.focused) {
            continue;
        }

        AccessibleNode entry;
        entry.id = node.stableKey != 0 ? node.stableKey : static_cast<uint64_t>(i + 1);
        entry.layoutNode = i;
        entry.parentLayoutNode = node.parent;
        entry.role = resolvedRole;
        if (!node.a11y.isPassword && !node.textContent.empty()) {
            entry.name = node.textContent;
        } else if (!node.richSpans.empty()) {
            for (const RichTextSpan& sp : node.richSpans) {
                entry.name.append(sp.text);
            }
        } else if (!node.children.empty()) {
            for (NodeId childId : node.children) {
                if (childId >= 0 && static_cast<size_t>(childId) < nodes.size()) {
                    const LayoutNode& ch = nodes[static_cast<size_t>(childId)];
                    if (!ch.textContent.empty()) {
                        entry.name = ch.textContent;
                        break;
                    }
                }
            }
        }

        entry.value = node.a11y.isPassword ? std::string() : node.a11y.value;
        entry.minValue = node.a11y.minValue;
        entry.maxValue = node.a11y.maxValue;
        entry.numericValue = node.a11y.numericValue;
        entry.hasRangeValue = node.a11y.hasRangeValue;
        entry.hasExpandState = node.a11y.hasExpandState;
        entry.expanded = node.a11y.expanded;
        entry.selected = node.a11y.selected;
        entry.readOnly = node.a11y.readOnly ||
            (resolvedRole == AccessibleRole::ProgressBar);
        entry.multiLine = node.a11y.multiLine;
        entry.isPassword = node.a11y.isPassword;
        entry.hasToggleState = node.a11y.hasToggleState ||
            resolvedRole == AccessibleRole::CheckBox ||
            resolvedRole == AccessibleRole::Switch;

        entry.bounds = node.borderBox;
        entry.focused = node.flags.focused;
        entry.disabled = node.flags.disabled;
        entry.checked = node.flags.checked;

        layoutToAccessible[static_cast<size_t>(i)] = static_cast<int32_t>(outNodes.size());
        outNodes.push_back(std::move(entry));
    }

    for (size_t idx = 0; idx < outNodes.size(); idx++) {
        NodeId curParent = outNodes[idx].parentLayoutNode;
        while (curParent >= 0 && static_cast<size_t>(curParent) < nodes.size()) {
            const int32_t accParent = layoutToAccessible[static_cast<size_t>(curParent)];
            if (accParent >= 0 && static_cast<size_t>(accParent) != idx) {
                outNodes[static_cast<size_t>(accParent)].childIndices.push_back(idx);
                break;
            }
            curParent = nodes[static_cast<size_t>(curParent)].parent;
        }
    }
}
}
