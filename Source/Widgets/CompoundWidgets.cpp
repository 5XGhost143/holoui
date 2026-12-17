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

void applyInteractionFlags(
    LayoutNode& node,
    const WidgetInteraction& interaction,
    bool enabled,
    bool checked = false) {
    node.flags.hovered = interaction.hovered;
    node.flags.active = interaction.held;
    node.flags.focused = interaction.focused;
    node.flags.focusVisible = interaction.focusVisible;
    node.flags.disabled = !enabled;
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
        .padding(9)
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
        box(style().flex(Row).gap(8).align(Center));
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
        box(style().flex(Row).gap(2).align(Center));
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

    if (scope.nativeHandle != nullptr) {
        if (scope.actions.minimizeClicked) {
            Win32Platform::minimizeWindow(scope.nativeHandle);
        }
        if (scope.actions.maximizeClicked) {
            Win32Platform::toggleMaximizeWindow(scope.nativeHandle);
        }
        if (scope.actions.closeClicked) {
            Win32Platform::closeWindow(scope.nativeHandle);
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

    if (enabled && inter.clicked) {
        state.open = !state.open;
        state.highlightedIndex = selectedIndex;
    }

    const Style triggerDefaults = style()
        .minHeight(38)
        .padding(8, 12)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1.5f, var("border"))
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
    applyInteractionFlags(ctx->layout().node(trigger), inter, enabled);
    ctx->pushContainerNode(trigger, id);

    const bool hasSelection = selectedIndex >= 0 && selectedIndex < static_cast<int>(items.size());
    const std::string_view display = hasSelection
        ? items[static_cast<size_t>(selectedIndex)]
        : ctx->visibleLabel(label);
    text(
        display,
        style()
            .fontSize(14)
            .color(hasSelection ? var("text") : var("text-muted"))
            .pointerEvents(false));
    icon(
        state.open ? IconKind::ChevronUp : IconKind::ChevronDown,
        16.0f,
        style().color(var("text-muted")).pointerEvents(false));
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

    arrowNavigate(state.highlightedIndex, static_cast<int>(items.size()), false);
    if (filterQuery == nullptr && ctx->input().wasKeyPressed(Key::Enter) &&
        state.highlightedIndex >= 0 &&
        state.highlightedIndex < static_cast<int>(items.size())) {
        changed = selectedIndex != state.highlightedIndex;
        selectedIndex = state.highlightedIndex;
        state.open = false;
        return changed;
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
            .padding(6)
            .radius(10)
            .background(var("surface-elevated"))
            .border(1, var("border"))
            .flex(Column)
            .gap(4)
            .overflow(Scroll)
            .scrollbarWidth(6.0f)
            .shadow(0.0f, 12.0f, 28.0f, rgba(0, 0, 0, 0.48f)),
        menuId);
    ctx->pushContainerNode(menuNode, menuId);

    if (filterQuery != nullptr) {
        textInput("Filter...", *filterQuery, style().minHeight(32).padding(6, 10));
    }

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
            .flex(Row)
            .justify(SpaceBetween)
            .align(Center)
            .cursor(Pointer)
            .hover(style().background(var("accent")).color("#ffffff"));
        if (isHighlighted || isSelected) {
            rowSt = rowSt.background(rgba(74, 140, 255, 0.18f));
        }
        const NodeId rowNode = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Button, rowSt, optId);
        applyInteractionFlags(ctx->layout().node(rowNode), optInt, true, isSelected);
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
    const WidgetInteraction inter = ctx->interactWidget(barId, false, true);
    const Style barDefaults = style()
        .width(percent(100))
        .height(38)
        .padding(0, 10)
        .background(var("surface"))
        .border(1, var("border"))
        .flex(Row)
        .align(Center)
        .justify(SpaceBetween)
        .gap(12)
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
    scope.nativeHandle = nativeWindowHandle;
    if (inter.hovered && ctx->input().wasMousePressed(MouseButton::Left)) {
        scope.actions.dragging = true;
        if (nativeWindowHandle != nullptr && ctx->wantsWindowDrag(
                ctx->input().mousePosition().x,
                ctx->input().mousePosition().y)) {
            Win32Platform::startWindowDrag(nativeWindowHandle);
        }
    }

    if (preset == TitleBarStylePreset::MacOS) {
        emitTitleBarControls(*ctx, scope, true);
    }

    if (!title.empty()) {
        text(
            ctx->visibleLabel(title),
            style().fontSize(13).fontWeight(600).color(var("text")).pointerEvents(false));
    }

    box(style().flex(Row).gap(8).align(Center).grow(1.0f).windowDragRegion(true));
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
        applyInteractionFlags(ctx->layout().node(tabNode), inter, true, isActive);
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
    text(ctx->visibleLabel(label), style().fontSize(12).fontWeight(600).color(textCol));
    end();
}

bool chip(std::string_view label, bool& removedOut, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    removedOut = false;
    const uint64_t id = ctx->nextWidgetId(label);
    const WidgetInteraction inter = ctx->interactWidget(id, true, true);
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
    ctx->popContainerNode();
    return inter.clicked;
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

int commandPalette(
    std::string_view id,
    bool& open,
    std::string& query,
    std::span<const CommandItem> items,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !open) {
        return -1;
    }

    const uint64_t paletteId = ctx->nextWidgetId(id);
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

    SplitPaneScope scope;
    scope.id = key;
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
}
