#include "Widgets/Widgets.h"

#include "Core/Context.h"
#include "Win32/Win32Platform.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace holo {
namespace {
constexpr float kDisabledOpacity = 0.45f;
constexpr float kPillRadius = 999.0f;

struct TitleBarScope {
    TitleBarStylePreset preset = TitleBarStylePreset::Windows;
    void* nativeHandle = nullptr;
    TitleBarActions actions;
};

struct SplitPaneScope {
    uint64_t id = 0;
    float* ratio = nullptr;
    bool vertical = false;
};

thread_local std::vector<TitleBarScope> gTitleBarScopes;
thread_local std::vector<SplitPaneScope> gSplitPaneScopes;
thread_local std::vector<TreeViewState*> gActiveTreeStates;

void applyInteractionFlags(
    LayoutNode& node,
    const WidgetInteraction& interaction,
    bool enabled,
    bool checked = false) {
    node.flags.hovered = interaction.hovered;
    node.flags.active = interaction.held;
    node.flags.focused = interaction.focused;
    node.flags.focusVisible = interaction.focusVisible;
    node.flags.disabled = !(enabled && interaction.enabled);
    node.flags.checked = checked;
}

bool containsCaseInsensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    size_t nIdx = 0;
    for (char h : haystack) {
        const char hl = static_cast<char>(std::tolower(static_cast<unsigned char>(h)));
        const char nl = static_cast<char>(std::tolower(static_cast<unsigned char>(needle[nIdx])));
        if (hl == nl) {
            nIdx += 1;
            if (nIdx == needle.size()) {
                return true;
            }
        }
    }
    return false;
}

void emitTitleBarControls(
    Context& ctx,
    TitleBarScope& scope,
    bool macStyle) {
    const uint64_t minId = ctx.nextWidgetId("titleMin");
    const uint64_t maxId = ctx.nextWidgetId("titleMax");
    const uint64_t closeId = ctx.nextWidgetId("titleClose");

    const Style macBtnBase = style()
        .width(12)
        .height(12)
        .radius(6)
        .padding(0)
        .borderWidth(0.0f)
        .cursor(Pointer);
    const Style winBtnBase = style()
        .width(42)
        .height(34)
        .padding(0)
        .flex(Row)
        .align(Center)
        .justify(Center)
        .radius(6)
        .background("transparent")
        .borderWidth(0.0f)
        .color(var("text-muted"))
        .hover(style().background(rgba(255, 255, 255, 0.08f)).color(var("text")));

    auto runCtrl = [&](uint64_t id, WindowHitZone zone, IconKind kind, const Style& st) -> bool {
        const WidgetInteraction inter = ctx.interactWidget(id, false, true);
        const NodeId btn = ctx.layout().addNode(ctx.currentParentNode(), WidgetType::Button, st, id);
        LayoutNode& node = ctx.layout().node(btn);
        node.windowHitZone = zone;
        applyInteractionFlags(node, inter, true);
        if (!macStyle && kind != IconKind::None) {
            const NodeId ic = ctx.layout().addNode(
                btn,
                WidgetType::Box,
                style().width(14).height(14).pointerEvents(false));
            ctx.layout().node(ic).overlay = NodeVisualOverlay::Icon;
            ctx.layout().node(ic).iconKind = kind;
        }
        return inter.clicked;
    };

    if (macStyle) {
        box(style().flex(Row).gap(8).align(Center).shrink(0.0f));
        if (runCtrl(closeId, WindowHitZone::CloseButton, IconKind::None,
                macBtnBase.background("#ff5f57"))) {
            scope.actions.closeClicked = true;
        }
        if (runCtrl(minId, WindowHitZone::MinimizeButton, IconKind::None,
                macBtnBase.background("#febc2e"))) {
            scope.actions.minimizeClicked = true;
        }
        if (runCtrl(maxId, WindowHitZone::MaximizeButton, IconKind::None,
                macBtnBase.background("#28c840"))) {
            scope.actions.maximizeClicked = true;
        }
        end();
    } else {
        box(style().flex(Row).gap(2).align(Center).shrink(0.0f));
        if (runCtrl(minId, WindowHitZone::MinimizeButton, IconKind::Minimize, winBtnBase)) {
            scope.actions.minimizeClicked = true;
        }
        if (runCtrl(maxId, WindowHitZone::MaximizeButton, IconKind::Maximize, winBtnBase)) {
            scope.actions.maximizeClicked = true;
        }
        if (runCtrl(closeId, WindowHitZone::CloseButton, IconKind::Close,
                winBtnBase.hover(style().background("#e81123").color("#ffffff")))) {
            scope.actions.closeClicked = true;
        }
        end();
    }

    if (scope.actions.minimizeClicked) {
        if (scope.nativeHandle != nullptr && scope.nativeHandle != ctx.nativeWindowHandle()) {
            Win32Platform::minimizeWindow(scope.nativeHandle);
        } else {
            ctx.minimizeWindow();
        }
    }
    if (scope.actions.maximizeClicked) {
        if (scope.nativeHandle != nullptr && scope.nativeHandle != ctx.nativeWindowHandle()) {
            Win32Platform::toggleMaximizeWindow(scope.nativeHandle);
        } else {
            ctx.toggleMaximizeWindow();
        }
    }
    if (scope.actions.closeClicked) {
        if (scope.nativeHandle != nullptr && scope.nativeHandle != ctx.nativeWindowHandle()) {
            Win32Platform::closeWindow(scope.nativeHandle);
        } else {
            ctx.closeWindow();
        }
    }
}

bool renderDropdownSelect(
    Context* ctx,
    std::string_view label,
    int& selectedIndex,
    std::span<const std::string_view> items,
    std::string* filterQuery,
    const Style& customStyle,
    bool enabled) {
    const uint64_t id = ctx->nextWidgetId(label);
    PopupRuntimeState& state = ctx->popupState(id);
    const WidgetInteraction inter = ctx->interactWidget(id, true, enabled);

    bool openedByKey = false;
    if (enabled) {
        if (ctx->consumeAccessibleAction(id, AccessibleAction::Expand)) {
            state.open = true;
            state.highlightedIndex = selectedIndex;
        } else if (ctx->consumeAccessibleAction(id, AccessibleAction::Collapse)) {
            state.open = false;
        }
        if (inter.clicked) {
            state.open = !state.open;
            state.highlightedIndex = selectedIndex;
        } else if (inter.focused && !state.open &&
            (ctx->input().wasKeyPressed(Key::Enter) || ctx->input().wasKeyPressed(Key::Space))) {
            state.open = true;
            state.highlightedIndex = selectedIndex;
            openedByKey = true;
        }
    }

    const Style triggerDefaults = style()
        .minHeight(38)
        .padding(6, 12)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1.5f, var("border"))
        .fontSize(14)
        .flex(Row)
        .justify(SpaceBetween)
        .align(Center)
        .gap(8)
        .cursor(enabled ? Pointer : CursorKind::Default)
        .hover(style().borderColor(var("accent-hover")))
        .focusVisible(style().outline(2, var("accent")))
        .disabled(style().opacity(kDisabledOpacity));

    const NodeId trigger = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        customStyle,
        id,
        triggerDefaults);
    LayoutNode& triggerNode = ctx->layout().node(trigger);
    applyInteractionFlags(triggerNode, inter, enabled);
    triggerNode.a11y.roleOverride = AccessibleRole::ComboBox;
    triggerNode.a11y.hasExpandState = true;
    triggerNode.a11y.expanded = state.open;
    ctx->pushContainerNode(trigger, id);

    const bool hasSelection = selectedIndex >= 0 && selectedIndex < static_cast<int>(items.size());
    const std::string_view display = hasSelection
        ? items[static_cast<size_t>(selectedIndex)]
        : ctx->visibleLabel(label);
    triggerNode.a11y.value = std::string(display);
    text(
        display,
        style()
            .color(hasSelection ? var("text") : var("text-muted"))
            .pointerEvents(false));
    icon(
        state.open ? IconKind::ChevronUp : IconKind::ChevronDown,
        14.0f,
        style().color(var("text-muted")).shrink(0.0f).pointerEvents(false));
    ctx->popContainerNode();

    bool changed = false;
    if (!state.open || !enabled) {
        return false;
    }

    const uint64_t menuId = id ^ 0x53454C4DULL;
    const Rect menuBounds = ctx->previousBoundsFor(menuId);
    const Vec2 mouse = ctx->input().mousePosition();
    if (ctx->input().wasKeyPressed(Key::Escape) ||
        (ctx->input().wasMousePressed(MouseButton::Left) &&
            !inter.hovered &&
            !menuBounds.isEmpty() &&
            !menuBounds.contains(mouse))) {
        state.open = false;
        return false;
    }

    std::vector<int> visibleIndices;
    visibleIndices.reserve(items.size());
    for (size_t i = 0; i < items.size(); i++) {
        if (filterQuery == nullptr || containsCaseInsensitive(items[i], *filterQuery)) {
            visibleIndices.push_back(static_cast<int>(i));
        }
    }

    if (visibleIndices.empty()) {
        state.highlightedIndex = -1;
    } else if (filterQuery == nullptr) {
        arrowNavigate(state.highlightedIndex, static_cast<int>(items.size()), false);
    } else {
        auto it = std::find(visibleIndices.begin(), visibleIndices.end(), state.highlightedIndex);
        if (it == visibleIndices.end()) {
            state.highlightedIndex = visibleIndices.front();
        }
        if (ctx->input().wasKeyPressed(Key::Down)) {
            auto cur = std::find(visibleIndices.begin(), visibleIndices.end(), state.highlightedIndex);
            if (cur != visibleIndices.end() && (cur + 1) != visibleIndices.end()) {
                state.highlightedIndex = *(cur + 1);
            }
        } else if (ctx->input().wasKeyPressed(Key::Up)) {
            auto cur = std::find(visibleIndices.begin(), visibleIndices.end(), state.highlightedIndex);
            if (cur != visibleIndices.end() && cur != visibleIndices.begin()) {
                state.highlightedIndex = *(cur - 1);
            }
        }
    }

    if (!openedByKey &&
        !visibleIndices.empty() &&
        ctx->input().wasKeyPressed(Key::Enter) &&
        std::find(visibleIndices.begin(), visibleIndices.end(), state.highlightedIndex) != visibleIndices.end()) {
        changed = selectedIndex != state.highlightedIndex;
        selectedIndex = state.highlightedIndex;
        state.open = false;
        return changed;
    }

    const float wheelY = ctx->input().scrollDelta().y;
    const bool mouseOverDropdown = (!menuBounds.isEmpty() && menuBounds.contains(mouse)) || inter.hovered;
    const Vec2 prevMaxScroll = ctx->previousMaxScrollFor(menuId);
    if (std::fabs(state.scrollBounceY) > 0.05f) {
        state.scrollBounceY *= std::exp(-14.0f * std::clamp(ctx->deltaTime(), 0.0f, 0.1f));
        if (std::fabs(state.scrollBounceY) <= 0.05f) {
            state.scrollBounceY = 0.0f;
        }
    }
    if (mouseOverDropdown && wheelY != 0.0f && prevMaxScroll.y <= 0.5f) {
        state.scrollBounceY = std::clamp(state.scrollBounceY + wheelY * 10.0f, -12.0f, 12.0f);
    }

    const Rect triggerRect = inter.previousBounds;
    const Vec2 vp = ctx->viewportSize();
    const float dropW = std::max(triggerRect.width, 180.0f);
    const float dropX = std::clamp(triggerRect.x, 8.0f, std::max(8.0f, vp.x - dropW - 8.0f));
    float dropY = triggerRect.bottom() + 4.0f;
    if (dropY + 200.0f > vp.y && triggerRect.y > 200.0f) {
        dropY = std::max(8.0f, triggerRect.y - 204.0f);
    }

    ctx->pushOverlay();
    ctx->pushId(menuId);
    const NodeId menuNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        style()
            .position(Absolute)
            .left(dropX)
            .top(dropY)
            .width(dropW)
            .maxHeight(240)
            .padding(6.0f, prevMaxScroll.y > 0.5f ? 14.0f : 6.0f, 6.0f, 6.0f)
            .radius(10)
            .background(var("surface-elevated"))
            .border(1, var("border"))
            .flex(Column)
            .gap(4)
            .overflow(Scroll)
            .overscrollContain(true)
            .scrollbarWidth(8.0f)
            .shadow(0.0f, 12.0f, 28.0f, rgba(0, 0, 0, 0.48f)),
        menuId);
    ctx->layout().node(menuNode).a11y.roleOverride = AccessibleRole::Menu;
    ctx->pushContainerNode(menuNode, menuId);

    const Style listWrapStyle = std::fabs(state.scrollBounceY) > 0.01f
        ? style().width(percent(100)).flex(Column).gap(4).translate(0.0f, state.scrollBounceY)
        : style().width(percent(100)).flex(Column).gap(4);
    box(listWrapStyle);

    if (filterQuery != nullptr) {
        textInput("Filter...", *filterQuery, style().minHeight(32).padding(6, 10));
    }

    const Color accentCol = ctx->styleStore().resolveColorVar("accent", Color(0.95f, 0.42f, 0.05f, 1.0f));
    for (size_t i = 0; i < items.size(); i++) {
        if (filterQuery != nullptr && !containsCaseInsensitive(items[i], *filterQuery)) {
            continue;
        }
        ctx->pushId(static_cast<uint64_t>(i));
        const bool isSelected = static_cast<int>(i) == selectedIndex;
        const bool isHighlighted = static_cast<int>(i) == state.highlightedIndex;
        const uint64_t optId = ctx->nextWidgetId(items[i]);
        const WidgetInteraction optInt = ctx->interactWidget(optId, true, true);
        Style rowSt = style()
            .padding(7, 10)
            .radius(6)
            .border(1.0f, "transparent")
            .flex(Row)
            .justify(SpaceBetween)
            .align(Center)
            .cursor(Pointer)
            .hover(style().background(var("accent")).color("#ffffff"));
        if (isSelected) {
            rowSt = rowSt
                .background(accentCol.withOpacity(0.22f))
                .borderColor(accentCol.withOpacity(0.70f));
        } else if (isHighlighted) {
            rowSt = rowSt
                .background(accentCol.withOpacity(0.14f))
                .borderColor(accentCol.withOpacity(0.45f));
        }
        const NodeId rowNode = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Button, rowSt, optId);
        LayoutNode& optNode = ctx->layout().node(rowNode);
        applyInteractionFlags(optNode, optInt, true, isSelected);
        optNode.a11y.roleOverride = AccessibleRole::ListItem;
        optNode.a11y.selected = isSelected;
        ctx->pushContainerNode(rowNode, optId);
        text(items[i], style().fontSize(14).pointerEvents(false));
        if (isSelected) {
            icon(IconKind::Check, 14.0f, style().color(var("accent")).pointerEvents(false));
        }
        ctx->popContainerNode();
        if (optInt.clicked) {
            changed = selectedIndex != static_cast<int>(i);
            selectedIndex = static_cast<int>(i);
            state.open = false;
        }
        ctx->popId();
    }

    end();
    end();
    ctx->popId();
    ctx->popOverlay();
    return changed;
}
}

void beginTitleBar(
    std::string_view title,
    TitleBarStylePreset preset,
    void* nativeWindowHandle,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t barId = ctx->nextWidgetId(title);
    const Style barDefaults = style()
        .width(percent(100))
        .height(38)
        .padding(0, 12)
        .background(var("surface"))
        .borderBottom(1, var("border"))
        .flex(Row)
        .align(Center)
        .justify(SpaceBetween)
        .gap(12)
        .shrink(0.0f)
        .windowDragRegion(true);

    const NodeId barNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        barId,
        barDefaults);
    ctx->pushContainerNode(barNode, barId);

    TitleBarScope scope;
    scope.preset = preset;
    scope.nativeHandle = nativeWindowHandle != nullptr ? nativeWindowHandle : ctx->nativeWindowHandle();
    if (ctx->input().wasMousePressed(MouseButton::Left) &&
        ctx->wantsWindowDrag(
            ctx->input().mousePosition().x,
            ctx->input().mousePosition().y)) {
        scope.actions.dragging = true;
        if (nativeWindowHandle != nullptr && nativeWindowHandle != ctx->nativeWindowHandle()) {
            Win32Platform::startWindowDrag(nativeWindowHandle);
        } else {
            ctx->startWindowDrag();
        }
    }

    if (preset == TitleBarStylePreset::MacOS) {
        emitTitleBarControls(*ctx, scope, true);
    }

    if (!title.empty()) {
        text(
            ctx->visibleLabel(title),
            style().fontSize(13).fontWeight(600).color(var("text")).shrink(0.0f).pointerEvents(false));
    }

    box(style()
        .flex(Row)
        .gap(8)
        .align(Center)
        .justify(End)
        .padding(0, 6)
        .grow(1.0f)
        .shrink(1.0f)
        .minWidth(0.0f)
        .overflow(Hidden)
        .windowDragRegion(true));
    gTitleBarScopes.push_back(scope);
}

TitleBarActions endTitleBar() {
    TitleBarActions result;
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return result;
    }

    end();
    if (!gTitleBarScopes.empty()) {
        TitleBarScope scope = gTitleBarScopes.back();
        gTitleBarScopes.pop_back();
        if (scope.preset == TitleBarStylePreset::Windows) {
            emitTitleBarControls(*ctx, scope, false);
        }
        result = scope.actions;
    }
    end();
    return result;
}

TitleBarActions titleBar(
    std::string_view title,
    void* nativeWindowHandle,
    TitleBarStylePreset preset,
    const Style& customStyle) {
    beginTitleBar(title, preset, nativeWindowHandle, customStyle);
    return endTitleBar();
}

bool select(
    std::string_view label,
    int& selectedIndex,
    std::span<const std::string_view> items,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    return renderDropdownSelect(ctx, label, selectedIndex, items, nullptr, customStyle, enabled);
}

bool combobox(
    std::string_view label,
    int& selectedIndex,
    std::span<const std::string_view> items,
    std::string& filterQuery,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    return renderDropdownSelect(ctx, label, selectedIndex, items, &filterQuery, customStyle, enabled);
}

bool tabs(
    std::string_view id,
    int& activeIndex,
    std::span<const std::string_view> labels,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    bool changed = false;
    ctx->pushId(id);
    box(style()
        .flex(Row)
        .gap(4)
        .border(1, var("border"))
        .padding(0, 4)
        .mergedWith(customStyle));
    for (size_t i = 0; i < labels.size(); i++) {
        ctx->pushId(static_cast<uint64_t>(i));
        const bool isActive = static_cast<int>(i) == activeIndex;
        const uint64_t tabId = ctx->nextWidgetId(labels[i]);
        const WidgetInteraction inter = ctx->interactWidget(tabId, true, true);
        Style tabSt = style()
            .padding(10, 14)
            .flex(Column)
            .gap(6)
            .align(Center)
            .cursor(Pointer)
            .color(isActive ? var("text") : var("text-muted"))
            .hover(style().color(var("text")));
        const NodeId tabNode = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Button, tabSt, tabId);
        LayoutNode& tabLayout = ctx->layout().node(tabNode);
        applyInteractionFlags(tabLayout, inter, true, isActive);
        tabLayout.a11y.roleOverride = AccessibleRole::Tab;
        tabLayout.a11y.selected = isActive;
        ctx->pushContainerNode(tabNode, tabId);
        text(labels[i], style().fontSize(14).fontWeight(isActive ? 600 : 400).pointerEvents(false));
        box(style()
            .height(2)
            .width(percent(100))
            .radius(1)
            .background(isActive ? var("accent") : ColorSpec("transparent"))
            .layoutTransition(0.18f, EaseOut));
        end();
        ctx->popContainerNode();
        if (inter.clicked) {
            changed = activeIndex != static_cast<int>(i);
            activeIndex = static_cast<int>(i);
        }
        ctx->popId();
    }
    end();
    ctx->popId();
    return changed;
}

bool segmentedControl(
    std::string_view id,
    int& activeIndex,
    std::span<const std::string_view> labels,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    bool changed = false;
    ctx->pushId(id);
    box(style()
        .flex(Row)
        .gap(4)
        .padding(4)
        .radius(10)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .mergedWith(customStyle));
    for (size_t i = 0; i < labels.size(); i++) {
        ctx->pushId(static_cast<uint64_t>(i));
        const bool isActive = static_cast<int>(i) == activeIndex;
        const uint64_t segId = ctx->nextWidgetId(labels[i]);
        const WidgetInteraction inter = ctx->interactWidget(segId, true, true);
        const Style segSt = style()
            .grow(1.0f)
            .padding(6, 12)
            .radius(7)
            .justify(Center)
            .align(Center)
            .cursor(Pointer)
            .background(isActive ? var("accent") : ColorSpec("transparent"))
            .color(isActive ? ColorSpec("#ffffff") : var("text-muted"))
            .transition(0.15f, EaseOut);
        const NodeId segNode = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Button, segSt, segId);
        applyInteractionFlags(ctx->layout().node(segNode), inter, true, isActive);
        ctx->pushContainerNode(segNode, segId);
        text(labels[i], style().fontSize(13).fontWeight(600).pointerEvents(false));
        ctx->popContainerNode();
        if (inter.clicked) {
            changed = activeIndex != static_cast<int>(i);
            activeIndex = static_cast<int>(i);
        }
        ctx->popId();
    }
    end();
    ctx->popId();
    return changed;
}

bool collapsingHeader(std::string_view title, bool& open, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(title);
    const WidgetInteraction inter = ctx->interactWidget(id, true, true);
    if (inter.clicked || (inter.focused && ctx->input().wasKeyPressed(Key::Enter))) {
        open = !open;
    }

    const Style hdrDefaults = style()
        .padding(8, 12)
        .radius(8)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Row)
        .align(Center)
        .justify(SpaceBetween)
        .cursor(Pointer)
        .hover(style().borderColor(var("accent-hover")));
    const NodeId hdr = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        customStyle,
        id,
        hdrDefaults);
    applyInteractionFlags(ctx->layout().node(hdr), inter, true, open);
    ctx->pushContainerNode(hdr, id);
    text(ctx->visibleLabel(title), style().fontSize(14).fontWeight(600).pointerEvents(false));
    icon(
        open ? IconKind::ChevronDown : IconKind::ChevronRight,
        16.0f,
        style().color(var("text-muted")).pointerEvents(false));
    ctx->popContainerNode();
    return open;
}

void progressBar(float fraction, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("progress");
    const bool indeterminate = fraction < 0.0f;
    const float clamped = indeterminate ? 0.3f : std::clamp(fraction, 0.0f, 1.0f);

    const Style trackDefaults = style()
        .height(8)
        .radius(kPillRadius)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .overflow(Hidden);
    const NodeId track = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        trackDefaults);
    LayoutNode& trackNode = ctx->layout().node(track);
    trackNode.a11y.roleOverride = AccessibleRole::ProgressBar;
    trackNode.a11y.readOnly = true;
    if (!indeterminate) {
        trackNode.a11y.hasRangeValue = true;
        trackNode.a11y.minValue = 0.0;
        trackNode.a11y.maxValue = 1.0;
        trackNode.a11y.numericValue = static_cast<double>(clamped);
    }
    ctx->pushContainerNode(track, id);

    if (indeterminate) {
        const float phase = ctx->prefersReducedMotion()
            ? 0.35f
            : std::fmod(static_cast<float>(ctx->frameIndex()) * ctx->deltaTime() * 0.85f, 1.0f);
        box(style()
            .position(Absolute)
            .left(percent((phase * 130.0f) - 30.0f))
            .top(0)
            .bottom(0)
            .width(percent(35.0f))
            .radius(kPillRadius)
            .background(var("accent")));
        end();
    } else {
        box(style()
            .height(percent(100))
            .width(percent(clamped * 100.0f))
            .radius(kPillRadius)
            .background(var("accent"))
            .transition(0.15f, EaseOut));
        end();
    }
    ctx->popContainerNode();
}

void badge(std::string_view label, BadgeVariant variant, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    Style badgeStyle = style()
        .padding(3, 9)
        .radius(kPillRadius)
        .align(Center)
        .justify(Center);
    ColorSpec textCol = var("text");

    if (variant == BadgeVariant::Accent) {
        badgeStyle = badgeStyle.background(withAlpha(var("accent"), 0.18f)).border(1, var("accent"));
        textCol = var("accent");
    } else if (variant == BadgeVariant::Success) {
        badgeStyle = badgeStyle.background(withAlpha(var("success"), 0.18f)).border(1, var("success"));
        textCol = var("success");
    } else if (variant == BadgeVariant::Warning) {
        badgeStyle = badgeStyle.background(withAlpha(var("warning"), 0.18f)).border(1, var("warning"));
        textCol = var("warning");
    } else if (variant == BadgeVariant::Danger) {
        badgeStyle = badgeStyle.background(withAlpha(var("danger"), 0.18f)).border(1, var("danger"));
        textCol = var("danger");
    } else if (variant == BadgeVariant::Outline) {
        badgeStyle = badgeStyle.background("transparent").border(1, var("border"));
        textCol = var("text-muted");
    } else {
        badgeStyle = badgeStyle.background(var("surface-elevated")).border(1, var("border"));
    }

    box(badgeStyle.mergedWith(customStyle));
    text(ctx->visibleLabel(label), style().fontSize(12).fontWeight(600).textWrap(false).color(textCol));
    end();
}

bool chip(std::string_view label, bool& removedOut, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    removedOut = false;
    const uint64_t id = ctx->nextWidgetId(label);
    PopupRuntimeState& chipState = ctx->popupState(id);
    const Rect closePrevBounds = chipState.activeChildId != 0
        ? ctx->previousBoundsFor(chipState.activeChildId)
        : Rect();
    const bool overClose = !closePrevBounds.isEmpty() &&
        closePrevBounds.contains(ctx->input().mousePosition());
    const WidgetInteraction inter = ctx->interactWidget(id, true, !overClose);
    const Style defaults = style()
        .padding(4, 10)
        .radius(kPillRadius)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Row)
        .gap(6)
        .align(Center)
        .cursor(Pointer)
        .hover(style().borderColor(var("accent")));
    const NodeId node = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        defaults);
    applyInteractionFlags(ctx->layout().node(node), inter, true);
    ctx->pushContainerNode(node, id);
    text(ctx->visibleLabel(label), style().fontSize(12).fontWeight(500).pointerEvents(false));
    if (iconButton(IconKind::Close, style().width(16).height(16).padding(2).background("transparent")
            .borderWidth(0.0f))) {
        removedOut = true;
    }
    chipState.activeChildId = ctx->lastWidgetId();
    ctx->popContainerNode();
    return inter.clicked && !overClose;
}

void avatar(
    TextureId texture,
    std::string_view initials,
    float size,
    bool online,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    box(style()
        .width(size)
        .height(size)
        .radius(size * 0.5f)
        .background(var("accent"))
        .align(Center)
        .justify(Center)
        .shrink(0.0f)
        .mergedWith(customStyle));
    if (texture != kNoTexture) {
        image(texture, Vec2(size, size), style().width(size).height(size).clipCircle().objectFit(Cover));
    } else if (!initials.empty()) {
        text(initials, style().fontSize(size * 0.38f).fontWeight(700).color("#ffffff"));
    }
    if (online) {
        const float dotSize = std::max(8.0f, size * 0.28f);
        box(style()
            .position(Absolute)
            .right(0)
            .bottom(0)
            .width(dotSize)
            .height(dotSize)
            .radius(dotSize * 0.5f)
            .background(var("success"))
            .border(2, var("surface")));
        end();
    }
    end();
}

bool radio(
    std::string_view label,
    int& selectedValue,
    int optionValue,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    const WidgetInteraction inter = ctx->interactWidget(id, true, enabled);
    const bool selected = selectedValue == optionValue;

    bool changed = false;
    if (enabled && (inter.clicked || (inter.focused && ctx->input().wasKeyPressed(Key::Space)))) {
        changed = !selected;
        selectedValue = optionValue;
    }

    const Style rowDefaults = style()
        .flex(Row)
        .gap(10)
        .align(Center)
        .cursor(Pointer)
        .disabled(style().opacity(kDisabledOpacity));
    const NodeId rowNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        rowDefaults);
    applyInteractionFlags(ctx->layout().node(rowNode), inter, enabled, selected);

    const Style circleDefaults = style()
        .width(20)
        .height(20)
        .radius(10)
        .background(selected ? var("accent") : var("surface-elevated"))
        .border(1.5f, selected ? var("accent") : var("border"))
        .shrink(0.0f)
        .focusVisible(style().outline(2, var("accent")));
    const NodeId circleNode = ctx->layout().addNode(rowNode, WidgetType::Box, circleDefaults);
    LayoutNode& circleRef = ctx->layout().node(circleNode);
    applyInteractionFlags(circleRef, inter, enabled, selected);
    if (selected) {
        circleRef.overlay = NodeVisualOverlay::RadioDot;
    }

    const std::string_view vis = ctx->visibleLabel(label);
    if (!vis.empty()) {
        const NodeId lbl = ctx->layout().addNode(rowNode, WidgetType::Text, Style());
        ctx->layout().node(lbl).textContent = std::string(vis);
    }
    return changed;
}

bool numberInput(
    std::string_view label,
    float& value,
    float minValue,
    float maxValue,
    float step,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    bool changed = false;
    const float safeStep = step > 0.0f ? step : 1.0f;

    ctx->pushId(id);
    box(style()
        .flex(Row)
        .gap(6)
        .align(Center)
        .padding(4)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .mergedWith(customStyle));

    const std::string_view vis = ctx->visibleLabel(label);
    if (!vis.empty()) {
        const uint64_t scrubId = ctx->nextWidgetId("numScrub");
        const WidgetInteraction scrubInt = ctx->interactWidget(scrubId, false, enabled);
        if (enabled && scrubInt.held) {
            const float dx = ctx->input().mouseDelta().x;
            if (std::fabs(dx) > 0.1f) {
                value = std::clamp(value + dx * safeStep * 0.25f, minValue, maxValue);
                changed = true;
            }
        }
        const NodeId lblNode = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Box,
            style().padding(4, 8).cursor(CursorKind::Grab),
            scrubId);
        const NodeId txt = ctx->layout().addNode(
            lblNode,
            WidgetType::Text,
            style().fontSize(13).color(var("text-muted")).pointerEvents(false));
        ctx->layout().node(txt).textContent = std::string(vis);
    }

    if (iconButton(IconKind::Minus, style().width(28).height(28).padding(4), enabled)) {
        const float nextVal = std::clamp(value - safeStep, minValue, maxValue);
        changed = changed || (nextVal != value);
        value = nextVal;
    }

    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(value));
    text(buf, style().minWidth(56).textAlign(Center).fontSize(14).tabularNums(true));

    if (iconButton(IconKind::Plus, style().width(28).height(28).padding(4), enabled)) {
        const float nextVal = std::clamp(value + safeStep, minValue, maxValue);
        changed = changed || (nextVal != value);
        value = nextVal;
    }

    end();
    ctx->popId();
    return changed;
}

bool colorPicker(std::string_view label, Color& color, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    bool changed = false;
    ctx->pushId(id);
    box(style()
        .padding(12)
        .radius(var("radius"))
        .background(var("surface"))
        .border(1, var("border"))
        .flex(Column)
        .gap(8)
        .mergedWith(customStyle));

    box(style().flex(Row).justify(SpaceBetween).align(Center));
    text(ctx->visibleLabel(label), style().fontSize(14).fontWeight(600));
    box(style().flex(Row).gap(8).align(Center));
    box(style().width(24).height(24).radius(6).background(color).border(1, var("border")));
    end();
    char hexBuf[16];
    std::snprintf(
        hexBuf,
        sizeof(hexBuf),
        "#%02X%02X%02X",
        static_cast<int>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f + 0.5f),
        static_cast<int>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f + 0.5f),
        static_cast<int>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f + 0.5f));
    text(hexBuf, style().fontSize(12).tabularNums(true).color(var("text-muted")));
    end();
    end();

    changed = slider("R", color.r, 0.0f, 1.0f) || changed;
    changed = slider("G", color.g, 0.0f, 1.0f) || changed;
    changed = slider("B", color.b, 0.0f, 1.0f) || changed;
    changed = slider("A", color.a, 0.0f, 1.0f) || changed;

    end();
    ctx->popId();
    return changed;
}

bool vec2Input(
    std::string_view label,
    Vec2& value,
    float step,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    const uint64_t id = ctx->nextWidgetId(label);
    ctx->pushId(id);
    box(style().width(percent(100)).flex(Column).gap(4).mergedWith(customStyle));
    const std::string_view vis = ctx->visibleLabel(label);
    if (!vis.empty()) {
        text(vis, style().fontSize(13).color(var("text-muted")));
    }
    bool changed = false;
    box(style().width(percent(100)).flex(Row).gap(6));
    changed = numberInput("X", value.x, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    changed = numberInput("Y", value.y, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    end();
    end();
    ctx->popId();
    return changed;
}

bool vec3Input(
    std::string_view label,
    float& x,
    float& y,
    float& z,
    float step,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    const uint64_t id = ctx->nextWidgetId(label);
    ctx->pushId(id);
    box(style().width(percent(100)).flex(Column).gap(4).mergedWith(customStyle));
    const std::string_view vis = ctx->visibleLabel(label);
    if (!vis.empty()) {
        text(vis, style().fontSize(13).color(var("text-muted")));
    }
    bool changed = false;
    box(style().width(percent(100)).flex(Row).gap(6));
    changed = numberInput("X", x, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    changed = numberInput("Y", y, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    changed = numberInput("Z", z, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    end();
    end();
    ctx->popId();
    return changed;
}

bool vec4Input(
    std::string_view label,
    float& x,
    float& y,
    float& z,
    float& w,
    float step,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    const uint64_t id = ctx->nextWidgetId(label);
    ctx->pushId(id);
    box(style().width(percent(100)).flex(Column).gap(4).mergedWith(customStyle));
    const std::string_view vis = ctx->visibleLabel(label);
    if (!vis.empty()) {
        text(vis, style().fontSize(13).color(var("text-muted")));
    }
    bool changed = false;
    box(style().width(percent(100)).flex(Row).gap(6));
    changed = numberInput("X", x, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    changed = numberInput("Y", y, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    changed = numberInput("Z", z, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    changed = numberInput("W", w, -1000000.0f, 1000000.0f, step, style().grow(1.0f), enabled) || changed;
    end();
    end();
    ctx->popId();
    return changed;
}

bool breadcrumbs(
    std::span<const std::string_view> items,
    int& clickedIndexOut,
    const Style& customStyle) {
    clickedIndexOut = -1;
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || items.empty()) {
        return false;
    }
    bool clicked = false;
    ctx->pushId("breadcrumbs");
    box(style().flex(Row).align(Center).gap(6).mergedWith(customStyle));
    for (int i = 0; i < static_cast<int>(items.size()); i++) {
        if (i > 0) {
            icon(IconKind::ChevronRight, 13.0f, style().color(var("text-muted")).pointerEvents(false));
        }
        const bool isLast = (i + 1 == static_cast<int>(items.size()));
        const uint64_t id = ctx->nextWidgetId(items[static_cast<size_t>(i)]);
        const WidgetInteraction inter = ctx->interactWidget(id, !isLast, !isLast);
        const Style crumbStyle = style()
            .padding(2, 6)
            .radius(4)
            .background("transparent")
            .borderWidth(0.0f)
            .cursor(isLast ? CursorKind::Default : Pointer)
            .hover(style().background(var("surface-elevated")));
        const NodeId node = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Button,
            crumbStyle,
            id);
        applyInteractionFlags(ctx->layout().node(node), inter, !isLast);
        ctx->pushContainerNode(node, id);
        text(
            items[static_cast<size_t>(i)],
            style()
                .fontSize(13)
                .fontWeight(isLast ? 600 : 400)
                .color(isLast ? var("text") : var("text-muted"))
                .pointerEvents(false));
        ctx->popContainerNode();
        if (inter.clicked && !isLast) {
            clickedIndexOut = i;
            clicked = true;
        }
    }
    end();
    ctx->popId();
    return clicked;
}

bool pagination(
    std::string_view id,
    int& currentPage,
    int totalPages,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || totalPages <= 0) {
        return false;
    }
    currentPage = std::clamp(currentPage, 1, totalPages);
    const int prevPage = currentPage;
    ctx->pushId(id);
    box(style().flex(Row).align(Center).gap(4).mergedWith(customStyle));
    if (button("Prev##pgPrev", style().padding(4, 10), currentPage > 1)) {
        currentPage -= 1;
    }
    const int windowStart = std::max(1, currentPage - 2);
    const int windowEnd = std::min(totalPages, windowStart + 4);
    for (int p = windowStart; p <= windowEnd; p++) {
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "%d##pg%d", p, p);
        const bool isActive = (p == currentPage);
        if (button(
                buf,
                style()
                    .padding(4, 10)
                    .background(isActive ? var("accent") : var("surface-elevated"))
                    .color(isActive ? ColorSpec("#ffffff") : var("text")))) {
            currentPage = p;
        }
    }
    if (button("Next##pgNext", style().padding(4, 10), currentPage < totalPages)) {
        currentPage += 1;
    }
    end();
    ctx->popId();
    return currentPage != prevPage;
}

int stepper(
    std::string_view id,
    std::span<const std::string_view> steps,
    int activeStep,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || steps.empty()) {
        return -1;
    }
    int clickedStep = -1;
    ctx->pushId(id);
    box(style().width(percent(100)).flex(Row).align(Center).gap(8).mergedWith(customStyle));
    for (int i = 0; i < static_cast<int>(steps.size()); i++) {
        if (i > 0) {
            box(style()
                .grow(1.0f)
                .height(2.0f)
                .background(i <= activeStep ? var("accent") : var("border")));
            end();
        }
        const bool done = i < activeStep;
        const bool current = i == activeStep;
        const uint64_t stepId = ctx->nextWidgetId(steps[static_cast<size_t>(i)]);
        const WidgetInteraction inter = ctx->interactWidget(stepId, true, true);
        if (inter.clicked) {
            clickedStep = i;
        }
        const NodeId stepNode = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Button,
            style().flex(Row).align(Center).gap(6).background("transparent").borderWidth(0.0f).cursor(Pointer),
            stepId);
        applyInteractionFlags(ctx->layout().node(stepNode), inter, true);
        ctx->pushContainerNode(stepNode, stepId);
        box(style()
            .width(22)
            .height(22)
            .radius(11)
            .align(Center)
            .justify(Center)
            .background(done || current ? var("accent") : var("surface-elevated"))
            .border(1, done || current ? var("accent") : var("border")));
        char numBuf[12]{};
        std::snprintf(numBuf, sizeof(numBuf), "%d", i + 1);
        text(
            done ? "v" : numBuf,
            style()
                .fontSize(11)
                .fontWeight(700)
                .color(done || current ? ColorSpec("#ffffff") : var("text-muted"))
                .pointerEvents(false));
        end();
        text(
            steps[static_cast<size_t>(i)],
            style()
                .fontSize(13)
                .fontWeight(current ? 600 : 400)
                .color(current || done ? var("text") : var("text-muted"))
                .pointerEvents(false));
        ctx->popContainerNode();
    }
    end();
    ctx->popId();
    return clickedStep;
}

namespace {
int daysInCalendarMonth(int year, int month) {
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const int idx = std::clamp(month, 1, 12) - 1;
    int days = kDays[idx];
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))) {
        days = 29;
    }
    return days;
}

int dayOfWeekMondayFirst(int year, int month, int day) {
    static constexpr int kOffsets[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = year;
    if (month < 3) {
        y -= 1;
    }
    const int sunFirst = (y + y / 4 - y / 100 + y / 400 + kOffsets[month - 1] + day) % 7;
    return (sunFirst + 6) % 7;
}
}

bool calendar(
    std::string_view id,
    int& year,
    int& month,
    int& day,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    month = std::clamp(month, 1, 12);
    const int maxDay = daysInCalendarMonth(year, month);
    day = std::clamp(day, 1, maxDay);
    bool changed = false;

    ctx->pushId(id);
    box(style()
        .width(248)
        .padding(10)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Column)
        .gap(6)
        .mergedWith(customStyle));

    static constexpr const char* kMonthNames[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    box(style().width(percent(100)).flex(Row).justify(SpaceBetween).align(Center));
    if (button("<##calPrev", style().padding(3, 8))) {
        month -= 1;
        if (month < 1) {
            month = 12;
            year -= 1;
        }
        day = std::clamp(day, 1, daysInCalendarMonth(year, month));
        changed = true;
    }
    char hdr[32]{};
    std::snprintf(hdr, sizeof(hdr), "%s %d", kMonthNames[month - 1], year);
    text(hdr, style().fontSize(13).fontWeight(600));
    if (button(">##calNext", style().padding(3, 8))) {
        month += 1;
        if (month > 12) {
            month = 1;
            year += 1;
        }
        day = std::clamp(day, 1, daysInCalendarMonth(year, month));
        changed = true;
    }
    end();

    static constexpr const char* kWeekdays[7] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
    box(style().width(percent(100)).grid(repeat(7, fr(1))).gap(2));
    for (const char* wd : kWeekdays) {
        box(style().height(22).align(Center).justify(Center));
        text(wd, style().fontSize(11).color(var("text-muted")));
        end();
    }
    const int lead = dayOfWeekMondayFirst(year, month, 1);
    for (int e = 0; e < lead; e++) {
        box(style().height(26));
        end();
    }
    const int monthDays = daysInCalendarMonth(year, month);
    for (int d = 1; d <= monthDays; d++) {
        const bool isSel = (d == day);
        char dBuf[24]{};
        std::snprintf(dBuf, sizeof(dBuf), "%d##d%d", d, d);
        if (button(
                dBuf,
                style()
                    .height(26)
                    .padding(0)
                    .radius(6)
                    .align(Center)
                    .justify(Center)
                    .fontSize(12)
                    .background(isSel ? var("accent") : ColorSpec("transparent"))
                    .color(isSel ? ColorSpec("#ffffff") : var("text")))) {
            day = d;
            changed = true;
        }
    }
    end();

    end();
    ctx->popId();
    return changed;
}

bool datePicker(
    std::string_view label,
    int& year,
    int& month,
    int& day,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    const uint64_t id = ctx->nextWidgetId(label);
    PopupRuntimeState& pop = ctx->popupState(id);
    const WidgetInteraction inter = ctx->interactWidget(id, true, true);
    if (inter.clicked) {
        pop.open = !pop.open;
    }

    char disp[32]{};
    std::snprintf(disp, sizeof(disp), "%04d-%02d-%02d", year, std::clamp(month, 1, 12), std::clamp(day, 1, 31));
    const Style trigStyle = style()
        .minHeight(36)
        .padding(6, 12)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Row)
        .justify(SpaceBetween)
        .align(Center)
        .gap(8)
        .cursor(Pointer)
        .hover(style().borderColor(var("accent-hover")))
        .mergedWith(customStyle);
    const NodeId trigNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        trigStyle,
        id);
    applyInteractionFlags(ctx->layout().node(trigNode), inter, true);
    ctx->pushContainerNode(trigNode, id);
    text(disp, style().fontSize(13).tabularNums(true).pointerEvents(false));
    icon(IconKind::ChevronDown, 14.0f, style().color(var("text-muted")).pointerEvents(false));
    ctx->popContainerNode();

    if (!pop.open) {
        return false;
    }
    const uint64_t popId = id ^ 0x44415445ULL;
    const Rect popBounds = ctx->previousBoundsFor(popId);
    const Vec2 mouse = ctx->input().mousePosition();
    if (ctx->input().wasKeyPressed(Key::Escape) ||
        (ctx->input().wasMousePressed(MouseButton::Left) &&
            !inter.hovered &&
            !popBounds.isEmpty() &&
            !popBounds.contains(mouse))) {
        pop.open = false;
        return false;
    }

    ctx->pushOverlay();
    ctx->pushId(popId);
    const Rect anchor = inter.hasBounds ? inter.previousBounds : Rect(16.0f, 16.0f, 160.0f, 36.0f);
    const float px = std::clamp(anchor.x, 8.0f, std::max(8.0f, ctx->viewportSize().x - 260.0f));
    const float py = std::clamp(anchor.y + anchor.height + 4.0f, 8.0f,
        std::max(8.0f, ctx->viewportSize().y - 260.0f));
    const NodeId popBox = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        style().position(Absolute).left(px).top(py),
        popId);
    ctx->pushContainerNode(popBox, popId);
    const bool changed = calendar("##dpCal", year, month, day);
    ctx->popContainerNode();
    ctx->popId();
    ctx->popOverlay();
    return changed;
}

int commandPalette(
    std::string_view id,
    bool& open,
    std::string& query,
    std::span<const CommandItem> items,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return -1;
    }

    const uint64_t paletteId = ctx->nextWidgetId(id);
    if (!open) {
        return -1;
    }
    PopupRuntimeState& state = ctx->popupState(paletteId);
    if (ctx->input().wasKeyPressed(Key::Escape)) {
        open = false;
        return -1;
    }

    std::vector<int> filtered;
    filtered.reserve(items.size());
    for (size_t i = 0; i < items.size(); i++) {
        if (containsCaseInsensitive(items[i].label, query) ||
            containsCaseInsensitive(items[i].category, query)) {
            filtered.push_back(static_cast<int>(i));
        }
    }

    if (filtered.empty()) {
        state.highlightedIndex = -1;
    } else {
        if (state.highlightedIndex < 0 || state.highlightedIndex >= static_cast<int>(filtered.size())) {
            state.highlightedIndex = 0;
        }
        arrowNavigate(state.highlightedIndex, static_cast<int>(filtered.size()), false);
    }

    int activatedIndex = -1;
    if (!filtered.empty() && ctx->input().wasKeyPressed(Key::Enter)) {
        activatedIndex = filtered[static_cast<size_t>(state.highlightedIndex)];
        open = false;
        return activatedIndex;
    }

    if (!beginModal(id, open, style().width(clamp(380, percent(70), 560)).padding(14).mergedWith(customStyle))) {
        return -1;
    }

    textInput("Type a command...", query, style().minHeight(40));
    scrollArea(style().maxHeight(260).gap(4));
    for (size_t fi = 0; fi < filtered.size(); fi++) {
        const int origIdx = filtered[fi];
        const CommandItem& item = items[static_cast<size_t>(origIdx)];
        ctx->pushId(static_cast<uint64_t>(origIdx));
        const uint64_t rowKey = ctx->nextWidgetId(item.label);
        const WidgetInteraction rowInt = ctx->interactWidget(rowKey, true, true);
        const bool isHi = static_cast<int>(fi) == state.highlightedIndex;
        Style rowSt = style()
            .padding(8, 10)
            .radius(8)
            .flex(Row)
            .justify(SpaceBetween)
            .align(Center)
            .cursor(Pointer)
            .hover(style().background(var("accent")).color("#ffffff"));
        if (isHi) {
            rowSt = rowSt.background(rgba(74, 140, 255, 0.22f));
        }
        const NodeId rowNode = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Button, rowSt, rowKey);
        applyInteractionFlags(ctx->layout().node(rowNode), rowInt, true);
        ctx->pushContainerNode(rowNode, rowKey);

        box(style().flex(Row).gap(8).align(Center).pointerEvents(false));
        if (item.icon != IconKind::None) {
            icon(item.icon, 16.0f);
        }
        text(item.label, style().fontSize(14));
        end();

        if (!item.shortcut.empty()) {
            text(item.shortcut, style().fontSize(12).color(var("text-muted")).pointerEvents(false));
        }
        ctx->popContainerNode();

        if (rowInt.clicked) {
            activatedIndex = origIdx;
            open = false;
        }
        ctx->popId();
    }
    end();

    endModal();
    return activatedIndex;
}

void beginSplitPane(
    std::string_view id,
    float& splitRatio,
    bool vertical,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    splitRatio = std::clamp(splitRatio, 0.1f, 0.9f);
    const uint64_t key = ctx->nextWidgetId(id);
    ctx->pushId(key);

    box(style()
        .flex(vertical ? Column : Row)
        .gap(0)
        .mergedWith(customStyle));

    const uint64_t outerBoxKey = ctx->layout().node(ctx->currentParentNode()).stableKey;
    SplitPaneScope scope;
    scope.id = outerBoxKey;
    scope.ratio = &splitRatio;
    scope.vertical = vertical;
    gSplitPaneScopes.push_back(scope);

    const float pct = splitRatio * 100.0f;
    box(vertical ? style().height(percent(pct)).shrink(0.0f) : style().width(percent(pct)).shrink(0.0f));
}

void splitPaneNext() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || gSplitPaneScopes.empty()) {
        return;
    }

    end();
    const SplitPaneScope& scope = gSplitPaneScopes.back();
    const uint64_t divId = ctx->nextWidgetId("splitDivider");
    const WidgetInteraction divInt = ctx->interactWidget(divId, false, true);
    const Rect parentBounds = ctx->previousBoundsFor(scope.id);

    if (divInt.held && scope.ratio != nullptr) {
        const float span = scope.vertical ? parentBounds.height : parentBounds.width;
        if (span > 16.0f) {
            const float delta = scope.vertical
                ? ctx->input().mouseDelta().y
                : ctx->input().mouseDelta().x;
            *scope.ratio = std::clamp(*scope.ratio + delta / span, 0.1f, 0.9f);
        }
    }

    const Style divSize = scope.vertical
        ? style().height(6).width(percent(100))
        : style().width(6).height(percent(100));
    const Style divSt = divSize
        .background(var("border"))
        .cursor(CursorKind::Grab)
        .hover(style().background(var("accent")));
    const NodeId divNode = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Box, divSt, divId);
    applyInteractionFlags(ctx->layout().node(divNode), divInt, true);

    const float remPct = (1.0f - *scope.ratio) * 100.0f;
    box(scope.vertical ? style().height(percent(remPct)).grow(1.0f) : style().width(percent(remPct)).grow(1.0f));
}

void endSplitPane() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    end();
    if (!gSplitPaneScopes.empty()) {
        gSplitPaneScopes.pop_back();
    }
    end();
    ctx->popId();
}

bool TreeViewState::isSelected(uint64_t id) const {
    return std::find(selectedIds.begin(), selectedIds.end(), id) != selectedIds.end();
}

bool TreeViewState::isExpanded(uint64_t id) const {
    return std::find(collapsedIds.begin(), collapsedIds.end(), id) == collapsedIds.end();
}

void TreeViewState::setSelected(uint64_t id, bool selected, bool multiSelect) {
    if (!multiSelect) {
        selectedIds.clear();
    }
    const auto it = std::find(selectedIds.begin(), selectedIds.end(), id);
    if (selected) {
        if (it == selectedIds.end()) {
            selectedIds.push_back(id);
        }
        focusedId = id;
    } else if (it != selectedIds.end()) {
        selectedIds.erase(it);
    }
}

void TreeViewState::setExpanded(uint64_t id, bool expanded) {
    const auto it = std::find(collapsedIds.begin(), collapsedIds.end(), id);
    if (!expanded && it == collapsedIds.end()) {
        collapsedIds.push_back(id);
    } else if (expanded && it != collapsedIds.end()) {
        collapsedIds.erase(it);
    }
}

TreeNodeResult beginTreeNode(
    std::string_view label,
    TreeViewState& state,
    bool hasChildren,
    const Style& customStyle) {
    TreeNodeResult result;
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        gActiveTreeStates.push_back(&state);
        state.depth += 1;
        return result;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    const std::string_view visible = ctx->visibleLabel(label);
    const uint64_t arrowId = id ^ 0x54524152ULL;
    const WidgetInteraction arrowInt = hasChildren ? ctx->interactWidget(arrowId, false, true) : WidgetInteraction{};
    const WidgetInteraction rowInt = ctx->interactWidget(id, true, true);

    result.nodeId = id;
    if (hasChildren && arrowInt.clicked) {
        state.setExpanded(id, !state.isExpanded(id));
        result.toggled = true;
    } else if (rowInt.clicked) {
        const bool multi = ctx->input().isCtrlDown();
        const bool nextSel = multi ? !state.isSelected(id) : true;
        state.setSelected(id, nextSel, multi);
        result.clicked = true;
    }
    if (hasChildren && rowInt.focused &&
        (ctx->input().wasKeyPressed(Key::Right) || ctx->input().wasKeyPressed(Key::Left))) {
        const bool wantExpand = ctx->input().wasKeyPressed(Key::Right);
        if (state.isExpanded(id) != wantExpand) {
            state.setExpanded(id, wantExpand);
            result.toggled = true;
        }
    }

    result.expanded = !hasChildren || state.isExpanded(id);
    result.selected = state.isSelected(id);

    const float indentPx = static_cast<float>(state.depth) * 18.0f + 8.0f;
    const Style rowDefaults = style()
        .width(percent(100))
        .minHeight(28)
        .padding(4, 10, 4, indentPx)
        .radius(6)
        .flex(Row)
        .align(Center)
        .gap(6)
        .cursor(Pointer)
        .background(result.selected ? var("accent-muted") : ColorSpec("transparent"))
        .hover(style().background(result.selected ? var("accent-muted") : var("surface-elevated")));

    const NodeId rowNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        rowDefaults);
    applyInteractionFlags(ctx->layout().node(rowNode), rowInt, true, result.selected);
    ctx->pushContainerNode(rowNode, id);

    if (hasChildren) {
        const NodeId arrowNode = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Box,
            style().width(16).height(16).align(Center).justify(Center).cursor(Pointer),
            arrowId);
        LayoutNode& arrowLayout = ctx->layout().node(arrowNode);
        arrowLayout.overlay = NodeVisualOverlay::Icon;
        arrowLayout.iconKind = result.expanded ? IconKind::ChevronDown : IconKind::ChevronRight;
        arrowLayout.iconStrokeWidth = 2.0f;
    } else {
        box(style().width(16).height(16));
        end();
    }

    text(
        visible,
        style()
            .fontSize(13)
            .fontWeight(result.selected ? 600 : 400)
            .color(result.selected ? var("accent") : var("text"))
            .pointerEvents(false));
    ctx->popContainerNode();

    ctx->recordLastWidget(id, rowInt.previousBounds, rowInt.hovered);
    (void)beginDragSource("holoTreeNode", visible, visible);
    std::string dropPayload;
    if (acceptDropTarget("holoTreeNode", dropPayload) && dropPayload != visible) {
        result.droppedInside = true;
        result.droppedPayload = std::move(dropPayload);
    }

    gActiveTreeStates.push_back(&state);
    state.depth += 1;
    return result;
}

void endTreeNode() {
    if (!gActiveTreeStates.empty()) {
        TreeViewState* st = gActiveTreeStates.back();
        gActiveTreeStates.pop_back();
        if (st != nullptr && st->depth > 0) {
            st->depth -= 1;
        }
    }
}
}
