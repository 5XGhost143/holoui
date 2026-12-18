#include "Widgets/Widgets.h"

#include "Core/Context.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace holo {
namespace {
struct DockSlotMapping {
    std::string panelId;
    NodeId slotNode = kInvalidNode;
    uint64_t panelKey = 0;
};

struct ActiveDockspaceScope {
    DockspaceState* state = nullptr;
    std::vector<DockSlotMapping> slots;
    bool openPanelContainer = false;
};

thread_local std::vector<ActiveDockspaceScope> gDockspaceScopes;

int findLeafContainingTab(const DockspaceState& state, std::string_view panelId) {
    for (int i = 0; i < static_cast<int>(state.nodes.size()); i++) {
        const DockLeafNode& node = state.nodes[static_cast<size_t>(i)];
        if (node.isSplit) {
            continue;
        }
        for (const std::string& id : node.tabIds) {
            if (id == panelId) {
                return i;
            }
        }
    }
    return -1;
}

void removeTabFromNode(DockLeafNode& node, std::string_view panelId) {
    for (size_t i = 0; i < node.tabIds.size(); i++) {
        if (node.tabIds[i] == panelId) {
            node.tabIds.erase(node.tabIds.begin() + static_cast<ptrdiff_t>(i));
            if (i < node.tabTitles.size()) {
                node.tabTitles.erase(node.tabTitles.begin() + static_cast<ptrdiff_t>(i));
            }
            if (node.activeTab >= static_cast<int>(node.tabIds.size())) {
                node.activeTab = std::max(0, static_cast<int>(node.tabIds.size()) - 1);
            }
            return;
        }
    }
}

void serializeNodeRecursive(const DockspaceState& state, int nodeIdx, std::string& out) {
    if (nodeIdx < 0 || nodeIdx >= static_cast<int>(state.nodes.size())) {
        return;
    }
    const DockLeafNode& n = state.nodes[static_cast<size_t>(nodeIdx)];
    if (n.isSplit) {
        char buf[64]{};
        std::snprintf(buf, sizeof(buf), "S:%d:%.3f(", n.splitVertical ? 1 : 0, n.splitRatio);
        out.append(buf);
        serializeNodeRecursive(state, n.firstChild, out);
        out.push_back(',');
        serializeNodeRecursive(state, n.secondChild, out);
        out.push_back(')');
    } else {
        out.append("L:");
        out.append(std::to_string(n.activeTab));
        out.push_back('[');
        for (size_t i = 0; i < n.tabIds.size(); i++) {
            if (i > 0) {
                out.push_back(';');
            }
            out.append(n.tabIds[i]);
            if (i < n.tabTitles.size() && !n.tabTitles[i].empty() && n.tabTitles[i] != n.tabIds[i]) {
                out.push_back('|');
                out.append(n.tabTitles[i]);
            }
        }
        out.push_back(']');
    }
}

int parseDockNode(std::string_view text, size_t& pos, std::vector<DockLeafNode>& outNodes) {
    if (pos >= text.size()) {
        return -1;
    }
    if (text[pos] == 'S') {
        pos += 2;
        const bool vert = (pos < text.size() && text[pos] == '1');
        pos += 2;
        size_t parenPos = text.find('(', pos);
        if (parenPos == std::string_view::npos) {
            return -1;
        }
        const std::string ratioStr(text.substr(pos, parenPos - pos));
        const float ratio = std::clamp(std::strtof(ratioStr.c_str(), nullptr), 0.1f, 0.9f);
        pos = parenPos + 1;
        const int first = parseDockNode(text, pos, outNodes);
        if (first < 0 || pos >= text.size() || text[pos] != ',') {
            return -1;
        }
        pos += 1;
        const int second = parseDockNode(text, pos, outNodes);
        if (second < 0 || pos >= text.size() || text[pos] != ')') {
            return -1;
        }
        pos += 1;
        DockLeafNode split;
        split.isSplit = true;
        split.splitVertical = vert;
        split.splitRatio = ratio;
        split.firstChild = first;
        split.secondChild = second;
        const int idx = static_cast<int>(outNodes.size());
        outNodes.push_back(std::move(split));
        return idx;
    }
    if (text[pos] == 'L') {
        pos += 2;
        const size_t openBr = text.find('[', pos);
        if (openBr == std::string_view::npos) {
            return -1;
        }
        const int active = std::atoi(std::string(text.substr(pos, openBr - pos)).c_str());
        pos = openBr + 1;
        const size_t closeBr = text.find(']', pos);
        if (closeBr == std::string_view::npos) {
            return -1;
        }
        const std::string_view content = text.substr(pos, closeBr - pos);
        pos = closeBr + 1;
        DockLeafNode leaf;
        leaf.activeTab = std::max(0, active);
        size_t cursor = 0;
        while (cursor < content.size()) {
            size_t sep = content.find(';', cursor);
            if (sep == std::string_view::npos) {
                sep = content.size();
            }
            const std::string_view entry = content.substr(cursor, sep - cursor);
            const size_t pipe = entry.find('|');
            if (pipe == std::string_view::npos) {
                leaf.tabIds.emplace_back(entry);
                leaf.tabTitles.emplace_back(entry);
            } else {
                leaf.tabIds.emplace_back(entry.substr(0, pipe));
                leaf.tabTitles.emplace_back(entry.substr(pipe + 1));
            }
            cursor = sep + 1;
        }
        if (!leaf.tabIds.empty()) {
            leaf.activeTab = std::min(leaf.activeTab, static_cast<int>(leaf.tabIds.size()) - 1);
        }
        const int idx = static_cast<int>(outNodes.size());
        outNodes.push_back(std::move(leaf));
        return idx;
    }
    return -1;
}

void emitDockNode(
    Context& ctx,
    DockspaceState& state,
    int nodeIndex,
    ActiveDockspaceScope& scope) {
    if (nodeIndex < 0 || nodeIndex >= static_cast<int>(state.nodes.size())) {
        return;
    }
    const DockLeafNode snapshot = state.nodes[static_cast<size_t>(nodeIndex)];
    if (snapshot.isSplit) {
        const float ratio = std::clamp(snapshot.splitRatio, 0.1f, 0.9f);
        const bool splitVertical = snapshot.splitVertical;
        const int firstChild = snapshot.firstChild;
        const int secondChild = snapshot.secondChild;
        const Style splitStyle = style()
            .width(percent(100))
            .height(percent(100))
            .grow(1.0f)
            .flex(splitVertical ? Column : Row)
            .gap(0);
        ctx.pushId(static_cast<uint64_t>(nodeIndex));
        box(splitStyle);

        Style firstPaneStyle = splitVertical
            ? style().width(percent(100)).height(percent(ratio * 100.0f)).shrink(0.0f).flex(Column)
            : style().height(percent(100)).width(percent(ratio * 100.0f)).shrink(0.0f).flex(Column);
        box(firstPaneStyle);
        emitDockNode(ctx, state, firstChild, scope);
        end();

        const uint64_t barId = ctx.nextWidgetId("##dockSplit");
        const WidgetInteraction barInt = ctx.interactWidget(barId, false, true);
        if (barInt.held) {
            const Rect parentRect = ctx.previousBoundsFor(ctx.layout().node(ctx.currentParentNode()).stableKey);
            const Vec2 mouse = ctx.input().mousePosition();
            if (splitVertical && parentRect.height > 20.0f) {
                state.nodes[static_cast<size_t>(nodeIndex)].splitRatio =
                    std::clamp((mouse.y - parentRect.y) / parentRect.height, 0.1f, 0.9f);
            } else if (!splitVertical && parentRect.width > 20.0f) {
                state.nodes[static_cast<size_t>(nodeIndex)].splitRatio =
                    std::clamp((mouse.x - parentRect.x) / parentRect.width, 0.1f, 0.9f);
            }
        }
        const Style handleStyle = (splitVertical
                ? style().width(percent(100)).height(4.0f).cursor(CursorKind::Grab)
                : style().height(percent(100)).width(4.0f).cursor(CursorKind::Grab))
            .shrink(0.0f)
            .background(barInt.held || barInt.hovered ? var("accent") : var("border"));
        const NodeId handleNode = ctx.layout().addNode(
            ctx.currentParentNode(),
            WidgetType::Box,
            handleStyle,
            barId);
        ctx.layout().node(handleNode).flags.hovered = barInt.hovered;

        box(style().grow(1.0f).width(percent(100)).height(percent(100)).flex(Column));
        emitDockNode(ctx, state, secondChild, scope);
        end();

        end();
        ctx.popId();
        return;
    }

    DockLeafNode& node = state.nodes[static_cast<size_t>(nodeIndex)];

    ctx.pushId(static_cast<uint64_t>(nodeIndex));
    const Style leafStyle = style()
        .width(percent(100))
        .height(percent(100))
        .grow(1.0f)
        .flex(Column)
        .background(var("surface"))
        .border(1.0f, var("border"));
    const uint64_t leafKey = ctx.nextWidgetId("##dockLeaf");
    const NodeId leafNode = ctx.layout().addNode(
        ctx.currentParentNode(),
        WidgetType::Box,
        leafStyle,
        leafKey);
    ctx.pushContainerNode(leafNode, leafKey);

    box(style()
        .width(percent(100))
        .height(32.0f)
        .shrink(0.0f)
        .padding(0, 6)
        .background(var("surface-elevated"))
        .borderBottom(1.0f, var("border"))
        .flex(Row)
        .align(Center)
        .gap(4));
    for (int t = 0; t < static_cast<int>(node.tabIds.size()); t++) {
        const std::string& tabId = node.tabIds[static_cast<size_t>(t)];
        const std::string& tabTitle = (t < static_cast<int>(node.tabTitles.size()) &&
            !node.tabTitles[static_cast<size_t>(t)].empty())
            ? node.tabTitles[static_cast<size_t>(t)]
            : tabId;
        const bool isActive = (t == node.activeTab);
        const uint64_t tabBtnId = ctx.nextWidgetId(tabId);
        const WidgetInteraction tabInt = ctx.interactWidget(tabBtnId, true, true);
        if (tabInt.pressed) {
            node.activeTab = t;
            state.draggingTabId = tabId;
            state.draggingFromNode = nodeIndex;
        }
        const Style tabStyle = style()
            .height(26.0f)
            .padding(4, 10)
            .radius(5)
            .background(isActive ? var("surface") : ColorSpec("transparent"))
            .border(isActive ? 1.0f : 0.0f, var("border"))
            .flex(Row)
            .align(Center)
            .gap(6)
            .cursor(Pointer)
            .hover(style().background(var("surface")));
        const NodeId tabNode = ctx.layout().addNode(
            ctx.currentParentNode(),
            WidgetType::Button,
            tabStyle,
            tabBtnId);
        ctx.layout().node(tabNode).flags.hovered = tabInt.hovered;
        ctx.pushContainerNode(tabNode, tabBtnId);
        text(
            tabTitle,
            style()
                .fontSize(12)
                .fontWeight(isActive ? 600 : 400)
                .color(isActive ? var("text") : var("text-muted"))
                .pointerEvents(false));
        ctx.popContainerNode();
    }
    end();

    const Style bodyStyle = style()
        .width(percent(100))
        .grow(1.0f)
        .padding(8)
        .overflow(OverflowMode::Scroll)
        .scrollbarWidth(6.0f)
        .flex(Column)
        .gap(6);
    const uint64_t bodyId = ctx.nextWidgetId("##dockBody");
    const NodeId bodyNode = ctx.layout().addNode(
        ctx.currentParentNode(),
        WidgetType::ScrollArea,
        bodyStyle,
        bodyId);
    if (!node.tabIds.empty()) {
        const int activeIdx = std::clamp(node.activeTab, 0, static_cast<int>(node.tabIds.size()) - 1);
        node.activeTab = activeIdx;
        scope.slots.push_back(DockSlotMapping{
            node.tabIds[static_cast<size_t>(activeIdx)],
            bodyNode,
            ctx.nextWidgetId(node.tabIds[static_cast<size_t>(activeIdx)])
        });
    }

    if (!state.draggingTabId.empty()) {
        const Rect leafBounds = ctx.previousBoundsFor(leafKey);
        const Vec2 mouse = ctx.input().mousePosition();
        if (!leafBounds.isEmpty() && leafBounds.contains(mouse)) {
            DockDropZone zone = DockDropZone::Center;
            const float relX = (mouse.x - leafBounds.x) / std::max(1.0f, leafBounds.width);
            const float relY = (mouse.y - leafBounds.y) / std::max(1.0f, leafBounds.height);
            if (relX < 0.25f) {
                zone = DockDropZone::Left;
            } else if (relX > 0.75f) {
                zone = DockDropZone::Right;
            } else if (relY < 0.25f) {
                zone = DockDropZone::Top;
            } else if (relY > 0.75f) {
                zone = DockDropZone::Bottom;
            }
            if (ctx.input().wasMouseReleased(MouseButton::Left)) {
                const std::string dragged = state.draggingTabId;
                state.draggingTabId.clear();
                state.draggingFromNode = -1;
                state.dockTabToNode(dragged, nodeIndex, zone);
            } else {
                const float ox = zone == DockDropZone::Right ? leafBounds.width * 0.5f : 0.0f;
                const float oy = zone == DockDropZone::Bottom ? leafBounds.height * 0.5f : 0.0f;
                const float ow = (zone == DockDropZone::Left || zone == DockDropZone::Right)
                    ? leafBounds.width * 0.5f
                    : leafBounds.width;
                const float oh = (zone == DockDropZone::Top || zone == DockDropZone::Bottom)
                    ? leafBounds.height * 0.5f
                    : leafBounds.height;
                (void)ctx.layout().addNode(
                    ctx.currentParentNode(),
                    WidgetType::Box,
                    style()
                        .position(Absolute)
                        .left(ox)
                        .top(oy)
                        .width(ow)
                        .height(oh)
                        .background(rgba(74, 140, 255, 0.22f))
                        .border(2.0f, var("accent"))
                        .pointerEvents(false));
            }
        }
    }

    ctx.popContainerNode();
    ctx.popId();
}
}

void DockspaceState::ensureRoot() {
    if (nodes.empty() || rootIndex < 0 || rootIndex >= static_cast<int>(nodes.size())) {
        nodes.clear();
        nodes.push_back(DockLeafNode{});
        rootIndex = 0;
    }
}

int DockspaceState::addPanelToRoot(std::string_view panelId, std::string_view title) {
    ensureRoot();
    const int existing = findLeafContainingTab(*this, panelId);
    if (existing >= 0) {
        return existing;
    }
    int target = rootIndex;
    while (target >= 0 && target < static_cast<int>(nodes.size()) &&
        nodes[static_cast<size_t>(target)].isSplit) {
        target = nodes[static_cast<size_t>(target)].firstChild;
    }
    if (target < 0) {
        target = 0;
    }
    DockLeafNode& leaf = nodes[static_cast<size_t>(target)];
    leaf.tabIds.emplace_back(panelId);
    leaf.tabTitles.emplace_back(title.empty() ? panelId : title);
    return target;
}

bool DockspaceState::splitNode(
    int nodeIndex,
    bool vertical,
    float ratio,
    std::string_view newPanelId,
    std::string_view newTitle,
    bool newOnSecond) {
    ensureRoot();
    if (nodeIndex < 0 || nodeIndex >= static_cast<int>(nodes.size())) {
        return false;
    }
    const int oldLeafIdx = findLeafContainingTab(*this, newPanelId);
    if (oldLeafIdx >= 0) {
        removeTabFromNode(nodes[static_cast<size_t>(oldLeafIdx)], newPanelId);
    }

    DockLeafNode originalCopy = nodes[static_cast<size_t>(nodeIndex)];
    DockLeafNode newLeaf;
    newLeaf.tabIds.emplace_back(newPanelId);
    newLeaf.tabTitles.emplace_back(newTitle.empty() ? newPanelId : newTitle);
    newLeaf.activeTab = 0;

    const int firstIdx = static_cast<int>(nodes.size());
    nodes.push_back(newOnSecond ? std::move(originalCopy) : std::move(newLeaf));
    const int secondIdx = static_cast<int>(nodes.size());
    nodes.push_back(newOnSecond ? std::move(newLeaf) : std::move(originalCopy));

    DockLeafNode& split = nodes[static_cast<size_t>(nodeIndex)];
    split.isSplit = true;
    split.splitVertical = vertical;
    split.splitRatio = std::clamp(ratio, 0.1f, 0.9f);
    split.firstChild = firstIdx;
    split.secondChild = secondIdx;
    split.tabIds.clear();
    split.tabTitles.clear();
    split.activeTab = 0;
    return true;
}

bool DockspaceState::dockTabToNode(
    std::string_view panelId,
    int targetNode,
    DockDropZone zone) {
    ensureRoot();
    if (targetNode < 0 || targetNode >= static_cast<int>(nodes.size()) ||
        nodes[static_cast<size_t>(targetNode)].isSplit) {
        return false;
    }
    if (zone == DockDropZone::Center) {
        const int oldLeaf = findLeafContainingTab(*this, panelId);
        if (oldLeaf == targetNode) {
            return false;
        }
        std::string titleCopy(panelId);
        if (oldLeaf >= 0) {
            DockLeafNode& src = nodes[static_cast<size_t>(oldLeaf)];
            for (size_t i = 0; i < src.tabIds.size(); i++) {
                if (src.tabIds[i] == panelId && i < src.tabTitles.size()) {
                    titleCopy = src.tabTitles[i];
                }
            }
            removeTabFromNode(src, panelId);
        }
        DockLeafNode& dst = nodes[static_cast<size_t>(targetNode)];
        dst.tabIds.emplace_back(panelId);
        dst.tabTitles.push_back(std::move(titleCopy));
        dst.activeTab = static_cast<int>(dst.tabIds.size()) - 1;
        return true;
    }

    const int srcLeaf = findLeafContainingTab(*this, panelId);
    if (srcLeaf == targetNode && nodes[static_cast<size_t>(targetNode)].tabIds.size() <= 1u) {
        return false;
    }
    const bool vertical = (zone == DockDropZone::Top || zone == DockDropZone::Bottom);
    const bool newOnSecond = (zone == DockDropZone::Right || zone == DockDropZone::Bottom);
    return splitNode(targetNode, vertical, 0.5f, panelId, panelId, newOnSecond);
}

void DockspaceState::closeTab(int nodeIndex, std::string_view panelId) {
    if (nodeIndex >= 0 && nodeIndex < static_cast<int>(nodes.size())) {
        removeTabFromNode(nodes[static_cast<size_t>(nodeIndex)], panelId);
    }
}

std::string DockspaceState::serializeLayout() const {
    if (rootIndex < 0 || rootIndex >= static_cast<int>(nodes.size())) {
        return std::string();
    }
    std::string out;
    serializeNodeRecursive(*this, rootIndex, out);
    return out;
}

bool DockspaceState::deserializeLayout(std::string_view text) {
    std::vector<DockLeafNode> parsed;
    size_t pos = 0;
    const int root = parseDockNode(text, pos, parsed);
    if (root < 0 || pos != text.size()) {
        return false;
    }
    nodes = std::move(parsed);
    rootIndex = root;
    return true;
}

void beginDockspace(
    std::string_view id,
    DockspaceState& state,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    state.ensureRoot();
    if (!state.draggingTabId.empty() &&
        !ctx->input().isMouseDown(MouseButton::Left) &&
        !ctx->input().wasMouseReleased(MouseButton::Left)) {
        state.draggingTabId.clear();
        state.draggingFromNode = -1;
    }

    ctx->pushId(id);
    box(style()
        .width(percent(100))
        .height(percent(100))
        .grow(1.0f)
        .flex(Column)
        .mergedWith(customStyle));

    ActiveDockspaceScope scope;
    scope.state = &state;
    emitDockNode(*ctx, state, state.rootIndex, scope);
    if (!state.draggingTabId.empty() && !ctx->input().isMouseDown(MouseButton::Left)) {
        state.draggingTabId.clear();
        state.draggingFromNode = -1;
    }
    gDockspaceScopes.push_back(std::move(scope));
}

void endDockspace() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    if (!gDockspaceScopes.empty()) {
        gDockspaceScopes.pop_back();
    }
    end();
    ctx->popId();
}

bool beginDockPanel(
    std::string_view id,
    std::string_view title,
    bool* open) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || gDockspaceScopes.empty()) {
        return false;
    }
    if (open != nullptr && !*open) {
        return false;
    }
    ActiveDockspaceScope& scope = gDockspaceScopes.back();
    if (scope.state != nullptr) {
        scope.state->addPanelToRoot(id, title);
    }
    for (const DockSlotMapping& slot : scope.slots) {
        if (slot.panelId == id) {
            ctx->pushContainerNode(slot.slotNode, slot.panelKey);
            scope.openPanelContainer = true;
            return true;
        }
    }
    scope.openPanelContainer = false;
    return false;
}

void endDockPanel() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || gDockspaceScopes.empty()) {
        return;
    }
    ActiveDockspaceScope& scope = gDockspaceScopes.back();
    if (scope.openPanelContainer) {
        ctx->popContainerNode();
        scope.openPanelContainer = false;
    }
}
}
