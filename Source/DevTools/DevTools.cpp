#include "Widgets/Widgets.h"

#include "Core/Context.h"
#include "DevTools/UiDebugJson.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace holo {
namespace {
bool containsIgnoreCaseAscii(std::string_view text, std::string_view query) {
    if (query.empty()) {
        return true;
    }
    if (query.size() > text.size()) {
        return false;
    }
    for (size_t i = 0; i + query.size() <= text.size(); i++) {
        bool match = true;
        for (size_t j = 0; j < query.size(); j++) {
            const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i + j])));
            const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(query[j])));
            if (a != b) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

void tagLastOverlayChildAsInternal(Context& ctx) {
    const NodeId parentId = ctx.currentParentNode();
    if (parentId == kInvalidNode) {
        return;
    }
    auto nodes = ctx.layout().nodesMutable();
    const auto& children = nodes[static_cast<size_t>(parentId)].children;
    if (!children.empty()) {
        nodes[static_cast<size_t>(children.back())].stableKey = kDevToolsInternalRootKey;
    }
}

void drawNodeBoxModelOverlay(
    const Context& ctx,
    const Rect& borderBox,
    const Rect& contentBox,
    const EdgeValues& margin,
    const EdgeValues& padding,
    std::string_view typeName,
    std::string_view layoutTag) {
    const Rect marginRect(
        borderBox.x - margin.left,
        borderBox.y - margin.top,
        borderBox.width + margin.horizontal(),
        borderBox.height + margin.vertical());

    char infoBuf[220];
    std::snprintf(
        infoBuf,
        sizeof(infoBuf),
        "%.*s [%.*s]  %.0fx%.0f @ (%.0f, %.0f)  pad(%.0f,%.0f,%.0f,%.0f)  mar(%.0f,%.0f,%.0f,%.0f)",
        static_cast<int>(typeName.size()),
        typeName.data(),
        static_cast<int>(layoutTag.size()),
        layoutTag.data(),
        static_cast<double>(borderBox.width),
        static_cast<double>(borderBox.height),
        static_cast<double>(borderBox.x),
        static_cast<double>(borderBox.y),
        static_cast<double>(padding.top),
        static_cast<double>(padding.right),
        static_cast<double>(padding.bottom),
        static_cast<double>(padding.left),
        static_cast<double>(margin.top),
        static_cast<double>(margin.right),
        static_cast<double>(margin.bottom),
        static_cast<double>(margin.left));

    if (!marginRect.isEmpty() && (margin.horizontal() > 0.0f || margin.vertical() > 0.0f)) {
        box(style()
            .position(Absolute)
            .left(marginRect.x)
            .top(marginRect.y)
            .width(marginRect.width)
            .height(marginRect.height)
            .background(rgba(249, 115, 22, 0.14f))
            .border(1, "#f97316")
            .pointerEvents(false));
        end();
    }
    box(style()
        .position(Absolute)
        .left(borderBox.x)
        .top(borderBox.y)
        .width(borderBox.width)
        .height(borderBox.height)
        .background(rgba(74, 140, 255, 0.16f))
        .border(1.5f, "#4a8cff")
        .pointerEvents(false));
    end();
    if (!contentBox.isEmpty()) {
        box(style()
            .position(Absolute)
            .left(contentBox.x)
            .top(contentBox.y)
            .width(contentBox.width)
            .height(contentBox.height)
            .background(rgba(34, 197, 94, 0.14f))
            .pointerEvents(false));
        end();
    }

    const float tipY = borderBox.y > 32.0f ? (borderBox.y - 30.0f) : (borderBox.bottom() + 6.0f);
    box(style()
        .position(Absolute)
        .left(std::clamp(borderBox.x, 8.0f, std::max(8.0f, ctx.viewportSize().x - 360.0f)))
        .top(tipY)
        .padding(4, 8)
        .radius(6)
        .background("#0f172a")
        .border(1, "#4a8cff")
        .pointerEvents(false));
    text(infoBuf, style().fontSize(11).color("#f8fafc").pointerEvents(false));
    end();
}

const UiDebugNodeCache* findHoveredNode(
    const std::vector<UiDebugNodeCache>& nodes,
    const Vec2& mouse) {
    for (size_t i = nodes.size(); i > 0;) {
        i -= 1;
        const UiDebugNodeCache& cand = nodes[i];
        if (!cand.visible || (cand.parentIndex < 0 && cand.widgetType == "Box" && cand.bgHex == "none")) {
            continue;
        }
        const bool insideClip = !cand.hasClip || cand.clipBox.contains(mouse);
        if (insideClip && cand.borderBox.contains(mouse)) {
            return &cand;
        }
    }
    return nullptr;
}

const UiDebugNodeCache* findSelectedNode(
    const DevToolsState& state,
    const std::vector<UiDebugNodeCache>& nodes) {
    if (state.selectedNodeKey != 0) {
        for (const UiDebugNodeCache& n : nodes) {
            if (n.stableKey == state.selectedNodeKey) {
                return &n;
            }
        }
    }
    for (const UiDebugNodeCache& n : nodes) {
        if (n.nodeIndex == state.selectedNodeIndex) {
            return &n;
        }
    }
    return nullptr;
}

const char* scaleModeLabel(ScaleMode mode) {
    switch (mode) {
    case ScaleMode::FixedLogical:
        return "FixedLogical";
    case ScaleMode::DpiAware:
        return "DpiAware";
    case ScaleMode::ReferenceHeight:
        return "ReferenceHeight";
    case ScaleMode::ReferenceFit:
        return "ReferenceFit";
    default:
        return "Custom";
    }
}
}

void showInspector() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !ctx->uiDevMode()) {
        return;
    }

    const Vec2 mouse = ctx->input().mousePosition();
    const UiDebugNodeCache* hovered = findHoveredNode(ctx->devToolsState().lastNodes, mouse);
    if (hovered != nullptr) {
        pushOverlay();
        box(style()
            .position(Absolute)
            .left(0)
            .top(0)
            .width(ctx->viewportSize().x)
            .height(ctx->viewportSize().y)
            .pointerEvents(false));
        drawNodeBoxModelOverlay(
            *ctx,
            hovered->borderBox,
            hovered->contentBox,
            hovered->margin,
            hovered->padding,
            hovered->widgetType,
            hovered->layoutTag);
        end();
        tagLastOverlayChildAsInternal(*ctx);
        popOverlay();
        return;
    }

    const auto nodes = ctx->layout().nodes();
    const LayoutNode* hoveredNode = nullptr;
    for (size_t i = nodes.size(); i > 0;) {
        i -= 1;
        const LayoutNode& cand = nodes[i];
        if (!cand.computed.visible || cand.computed.display == DisplayMode::None ||
            cand.stableKey == kDevToolsInternalRootKey) {
            continue;
        }
        if (cand.borderBox.contains(mouse)) {
            hoveredNode = &cand;
            break;
        }
    }
    if (hoveredNode == nullptr) {
        return;
    }

    const char* layoutTag = hoveredNode->computed.display == DisplayMode::Grid
        ? "Grid"
        : (hoveredNode->computed.flexDirection == FlexDirection::Row ? "Row" : "Col");
    pushOverlay();
    box(style()
        .position(Absolute)
        .left(0)
        .top(0)
        .width(ctx->viewportSize().x)
        .height(ctx->viewportSize().y)
        .pointerEvents(false));
    drawNodeBoxModelOverlay(
        *ctx,
        hoveredNode->borderBox,
        hoveredNode->contentBox,
        hoveredNode->computed.margin,
        hoveredNode->computed.padding,
        UiDebugJson::widgetTypeName(static_cast<int>(hoveredNode->widgetType)),
        layoutTag);
    end();
    tagLastOverlayChildAsInternal(*ctx);
    popOverlay();
}

void debugMetrics() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !ctx->uiDevMode()) {
        return;
    }

    const FrameMetrics& m = ctx->metrics();
    char line1[96];
    char line2[96];
    char line3[96];
    std::snprintf(
        line1,
        sizeof(line1),
        "Frame: %.2f ms  |  Layout: %.2f ms",
        static_cast<double>(m.frameMs),
        static_cast<double>(m.layoutMs));
    std::snprintf(
        line2,
        sizeof(line2),
        "Nodes: %u  |  Cmds: %u  |  Layers: %u",
        m.nodeCount,
        m.drawCommandCount,
        m.layerCount);
    std::snprintf(
        line3,
        sizeof(line3),
        "Verts: %u  |  Indices: %u  |  Atlas: %dx%d",
        m.vertexCount,
        m.indexCount,
        m.atlasWidth,
        m.atlasHeight);

    pushOverlay();
    box(style()
        .position(Absolute)
        .left(12)
        .bottom(12)
        .padding(10, 12)
        .radius(10)
        .background(rgba(15, 23, 42, 0.90f))
        .border(1, var("accent"))
        .flex(Column)
        .gap(3)
        .pointerEvents(false)
        .shadow(0.0f, 8.0f, 20.0f, rgba(0, 0, 0, 0.45f)));
    text("HoloUI Dev Metrics", style().fontSize(12).fontWeight(700).color(var("accent")));
    text(line1, style().fontSize(11).tabularNums(true).color("#f8fafc"));
    text(line2, style().fontSize(11).tabularNums(true).color("#cbd5e1"));
    text(line3, style().fontSize(11).tabularNums(true).color("#cbd5e1"));
    end();
    tagLastOverlayChildAsInternal(*ctx);
    popOverlay();
}

void devThemeEditor() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !ctx->uiDevMode()) {
        return;
    }

    pushOverlay();
    box(style()
        .position(Absolute)
        .right(12)
        .top(12)
        .width(260)
        .padding(12)
        .radius(12)
        .background(var("surface"))
        .border(1, var("border"))
        .flex(Column)
        .gap(8)
        .shadow(0.0f, 12.0f, 28.0f, rgba(0, 0, 0, 0.5f)));
    text("Theme & Token Editor (Dev)", style().fontSize(13).fontWeight(700).color(var("accent")));

    box(style().flex(Row).wrap(true).gap(4));
    auto themeBtn = [&](const char* lbl, Theme t) {
        const bool active = ctx->theme() == t;
        const Style st = style()
            .padding(4, 8)
            .fontSize(11)
            .background(active ? var("accent") : var("surface-elevated"))
            .color(active ? ColorSpec("#ffffff") : var("text"));
        if (button(lbl, st)) {
            ctx->setTheme(t);
        }
    };
    themeBtn("Dark", Theme::Dark);
    themeBtn("Light", Theme::Light);
    themeBtn("Contrast", Theme::HighContrast);
    themeBtn("Midnight", Theme::Midnight);
    themeBtn("Nord", Theme::Nord);
    end();

    box(style().flex(Row).gap(6));
    if (button("Radius 4", style().padding(4, 8).fontSize(11))) {
        ctx->setVar("radius", 4);
    }
    if (button("Radius 14", style().padding(4, 8).fontSize(11))) {
        ctx->setVar("radius", 14);
    }
    if (button("Reset", style().padding(4, 8).fontSize(11))) {
        ctx->styleStore().resetUserVars();
    }
    if (button("Copy JSON", style().padding(4, 8).fontSize(11))) {
        ctx->writeClipboard(ctx->styleStore().exportThemeJson());
        toastSuccess("Theme JSON copied", "Exported active tokens to clipboard.");
    }
    end();

    end();
    tagLastOverlayChildAsInternal(*ctx);
    popOverlay();
}

void devDebuggerOverlay() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !ctx->uiDevMode()) {
        return;
    }

    DevToolsState& state = ctx->devToolsState();
    if (ctx->input().wasKeyPressed(Key::F12)) {
        state.open = !state.open;
    }
    if (!state.open) {
        return;
    }

    const Vec2 vp = ctx->viewportSize();
    const Vec2 fb = ctx->framebufferSize();
    const float panelWidth = std::min(385.0f, std::max(280.0f, vp.x * 0.36f));
    const float panelLeft = std::max(8.0f, vp.x - panelWidth - 12.0f);
    const float panelMaxH = std::max(240.0f, vp.y - 64.0f);
    const Rect panelRect(panelLeft, 50.0f, panelWidth, panelMaxH);
    const Vec2 mouse = ctx->input().mousePosition();
    const bool mouseInsidePanel = panelRect.contains(mouse);

    const UiDebugNodeCache* activeTarget = nullptr;
    if (state.followHover && !mouseInsidePanel) {
        activeTarget = findHoveredNode(state.lastNodes, mouse);
        if (activeTarget != nullptr && ctx->input().wasMousePressed(MouseButton::Left) &&
            ctx->input().isAltDown()) {
            state.selectedNodeKey = activeTarget->stableKey;
            state.selectedNodeIndex = activeTarget->nodeIndex;
            state.followHover = false;
        }
    }
    if (activeTarget == nullptr) {
        activeTarget = findSelectedNode(state, state.lastNodes);
    }

    pushOverlay();
    ctx->pushId("__holo_dev_dbg_root__");
    box(style()
        .position(Absolute)
        .left(0)
        .top(0)
        .width(vp.x)
        .height(vp.y)
        .pointerEvents(false));

    if (state.showIssues) {
        for (const UiLayoutAnomaly& a : state.lastAnomalies) {
            if (a.bounds.isEmpty()) {
                continue;
            }
            box(style()
                .position(Absolute)
                .left(a.bounds.x)
                .top(a.bounds.y)
                .width(a.bounds.width)
                .height(a.bounds.height)
                .border(1.5f, "#ef4444")
                .background(rgba(239, 68, 68, 0.12f))
                .pointerEvents(false));
            end();
        }
    }

    if (state.showBoxModel && activeTarget != nullptr) {
        drawNodeBoxModelOverlay(
            *ctx,
            activeTarget->borderBox,
            activeTarget->contentBox,
            activeTarget->margin,
            activeTarget->padding,
            activeTarget->widgetType,
            activeTarget->layoutTag);
    }

    const Style chipBtn = style()
        .padding(4, 8)
        .radius(6)
        .fontSize(11)
        .background("#1a1a24")
        .border(1, "#2f3142")
        .color("#e2e8f0")
        .hover(style().borderColor("#ff6a00"));

    box(style()
        .position(Absolute)
        .left(panelRect.x)
        .top(panelRect.y)
        .width(panelRect.width)
        .maxHeight(panelRect.height)
        .padding(12)
        .radius(12)
        .background(rgba(12, 13, 18, 0.96f))
        .border(1, "#ff6a00")
        .flex(Column)
        .gap(8)
        .pointerEvents(true)
        .shadow(0.0f, 16.0f, 36.0f, rgba(0, 0, 0, 0.65f)));

    box(style().width(percent(100)).flex(Row).justify(SpaceBetween).align(Center));
    text("LIVE UI DEBUGGER [F12]", style().fontSize(13).fontWeight(700).color("#ff6a00"));
    box(style().flex(Row).gap(6));
    if (button("Copy JSON", chipBtn)) {
        UiDebugOptions opts;
        opts.selectedNodeKey = state.selectedNodeKey;
        ctx->writeClipboard(UiDebugJson::exportSnapshot(*ctx, opts));
        toastSuccess("Debug JSON Copied", "Copied live snapshot & anomalies.");
    }
    if (button("Close", chipBtn)) {
        state.open = false;
    }
    end();
    end();

    char metaBuf[160];
    std::snprintf(
        metaBuf,
        sizeof(metaBuf),
        "VP %.0fx%.0f  |  FB %.0fx%.0f  |  Scale %.2fx (%s)",
        static_cast<double>(vp.x),
        static_cast<double>(vp.y),
        static_cast<double>(fb.x),
        static_cast<double>(fb.y),
        static_cast<double>(ctx->effectiveScale()),
        scaleModeLabel(ctx->scaleMode()));
    text(metaBuf, style().fontSize(11).tabularNums(true).color("#cbd5e1"));

    char perfBuf[160];
    const LiveDebugBridge* bridge = ctx->liveDebugBridge();
    if (bridge != nullptr && bridge->isHttpRunning()) {
        std::snprintf(
            perfBuf,
            sizeof(perfBuf),
            "Frame %.2fms  |  Nodes %zu  |  Issues %zu  |  HTTP :%u",
            static_cast<double>(ctx->metrics().frameMs),
            state.lastNodes.size(),
            state.lastAnomalies.size(),
            static_cast<unsigned int>(bridge->httpPort()));
    } else {
        std::snprintf(
            perfBuf,
            sizeof(perfBuf),
            "Frame %.2fms  |  Nodes %zu  |  Issues %zu",
            static_cast<double>(ctx->metrics().frameMs),
            state.lastNodes.size(),
            state.lastAnomalies.size());
    }
    text(perfBuf, style().fontSize(11).tabularNums(true).color("#94a3b8"));

    static constexpr std::string_view kTabs[] = {"Tree", "Issues", "Scale", "Theme"};
    segmentedControl("DbgTab", state.activeTab, kTabs, style().width(percent(100)));

    if (state.activeTab == 0) {
        box(style().width(percent(100)).flex(Row).gap(6).align(Center));
        textInput(
            "Filter type or label...",
            state.treeFilter,
            style().grow(1.0f).minHeight(28).padding(4, 8).fontSize(11));
        if (button(state.followHover ? "Hover:ON" : "Hover:OFF", chipBtn)) {
            state.followHover = !state.followHover;
        }
        if (button(state.showIssues ? "Issues:ON" : "Issues:OFF", chipBtn)) {
            state.showIssues = !state.showIssues;
        }
        end();

        scrollArea(style().width(percent(100)).height(210).padding(4).gap(3).scrollbarWidth(6.0f));
        for (size_t i = 0; i < state.lastNodes.size(); i++) {
            const UiDebugNodeCache& n = state.lastNodes[i];
            if (!state.treeFilter.empty() &&
                !containsIgnoreCaseAscii(n.widgetType, state.treeFilter) &&
                !containsIgnoreCaseAscii(n.label, state.treeFilter)) {
                continue;
            }
            const bool isSelected = activeTarget != nullptr && activeTarget->nodeIndex == n.nodeIndex;
            char rowLabel[128];
            const int indent = std::min(n.depth, 8) * 10;
            std::snprintf(
                rowLabel,
                sizeof(rowLabel),
                "%.*s [%s] %.0fx%.0f  %.*s##n%u",
                static_cast<int>(n.widgetType.size()),
                n.widgetType.data(),
                n.layoutTag.c_str(),
                static_cast<double>(n.borderBox.width),
                static_cast<double>(n.borderBox.height),
                static_cast<int>(std::min<size_t>(n.label.size(), 22)),
                n.label.data(),
                n.nodeIndex);
            const Style rowSt = style()
                .width(percent(100))
                .padding(3.0f, 6.0f, 3.0f, 6.0f + static_cast<float>(indent))
                .radius(4)
                .fontSize(11)
                .textAlign(TextAlign::Left)
                .borderWidth(0.0f)
                .justify(Start)
                .background(isSelected ? "#ff6a00" : (n.clipped ? "#3b1719" : "transparent"))
                .color(isSelected ? "#ffffff" : (n.visible ? "#e2e8f0" : "#64748b"));
            if (button(rowLabel, rowSt)) {
                state.selectedNodeKey = n.stableKey;
                state.selectedNodeIndex = n.nodeIndex;
                state.followHover = false;
            }
        }
        end();

        if (activeTarget != nullptr) {
            separator();
            char boxBuf[160];
            std::snprintf(
                boxBuf,
                sizeof(boxBuf),
                "#%u %s (%s)  %.1f,%.1f %.1fx%.1f  font %.0f",
                activeTarget->nodeIndex,
                activeTarget->widgetType.c_str(),
                activeTarget->layoutTag.c_str(),
                static_cast<double>(activeTarget->borderBox.x),
                static_cast<double>(activeTarget->borderBox.y),
                static_cast<double>(activeTarget->borderBox.width),
                static_cast<double>(activeTarget->borderBox.height),
                static_cast<double>(activeTarget->fontSize));
            text(boxBuf, style().fontSize(11).color("#f8fafc").wrap(true));
            char colBuf[128];
            std::snprintf(
                colBuf,
                sizeof(colBuf),
                "bg %s  |  color %s  |  scroll max %.0fx%.0f",
                activeTarget->bgHex.c_str(),
                activeTarget->colorHex.c_str(),
                static_cast<double>(activeTarget->maxScroll.x),
                static_cast<double>(activeTarget->maxScroll.y));
            text(colBuf, style().fontSize(11).color("#94a3b8").wrap(true));
        }
    } else if (state.activeTab == 1) {
        if (state.lastAnomalies.empty()) {
            badge("0 Layout Anomalies Detected", BadgeVariant::Success);
        } else {
            scrollArea(style().width(percent(100)).height(270).gap(6).scrollbarWidth(6.0f));
            for (size_t i = 0; i < state.lastAnomalies.size(); i++) {
                const UiLayoutAnomaly& a = state.lastAnomalies[i];
                char issueBuf[160];
                std::snprintf(
                    issueBuf,
                    sizeof(issueBuf),
                    "[%s] %s #%u##iss%zu",
                    a.code.c_str(),
                    a.widgetType.c_str(),
                    a.nodeIndex,
                    i);
                if (button(
                        issueBuf,
                        chipBtn.width(percent(100)).justify(Start).borderColor("#ef4444"))) {
                    state.selectedNodeKey = a.stableKey;
                    state.selectedNodeIndex = a.nodeIndex;
                    state.followHover = false;
                }
                text(a.detail, style().fontSize(10).color("#fca5a5").wrap(true));
            }
            end();
        }
    } else if (state.activeTab == 2) {
        text("Scale Mode:", style().fontSize(11).fontWeight(600).color("#cbd5e1"));
        box(style().flex(Row).wrap(true).gap(4));
        auto modeBtn = [&](const char* lbl, ScaleMode m) {
            const bool active = ctx->scaleMode() == m;
            if (button(
                    lbl,
                    chipBtn.background(active ? "#ff6a00" : "#1a1a24")
                        .color(active ? "#ffffff" : "#e2e8f0"))) {
                ctx->setScaleMode(m);
            }
        };
        modeBtn("Fixed", ScaleMode::FixedLogical);
        modeBtn("DPI Aware", ScaleMode::DpiAware);
        modeBtn("Ref Height", ScaleMode::ReferenceHeight);
        modeBtn("Ref Fit", ScaleMode::ReferenceFit);
        end();

        text("Viewport Multiplier:", style().fontSize(11).fontWeight(600).color("#cbd5e1"));
        box(style().flex(Row).wrap(true).gap(4));
        constexpr std::array<float, 5> kScales = {0.75f, 1.0f, 1.25f, 1.5f, 2.0f};
        for (float s : kScales) {
            char sLbl[24];
            std::snprintf(sLbl, sizeof(sLbl), "%.2fx", static_cast<double>(s));
            const bool active = std::fabs(ctx->viewportScale() - s) < 0.02f;
            if (button(
                    sLbl,
                    chipBtn.background(active ? "#ff6a00" : "#1a1a24")
                        .color(active ? "#ffffff" : "#e2e8f0"))) {
                ctx->setViewportScale(s);
            }
        }
        end();

        text("Window Resolution Test:", style().fontSize(11).fontWeight(600).color("#cbd5e1"));
        box(style().flex(Row).wrap(true).gap(4));
        if (button("1280x720", chipBtn)) {
            state.simulatedWidth = 1280;
            state.simulatedHeight = 720;
        }
        if (button("1920x1080", chipBtn)) {
            state.simulatedWidth = 1920;
            state.simulatedHeight = 1080;
        }
        if (button("2560x1440", chipBtn)) {
            state.simulatedWidth = 2560;
            state.simulatedHeight = 1440;
        }
        if (button("3840x2160", chipBtn)) {
            state.simulatedWidth = 3840;
            state.simulatedHeight = 2160;
        }
        end();
    } else {
        box(style().flex(Row).wrap(true).gap(4));
        auto tBtn = [&](const char* lbl, Theme t) {
            const bool active = ctx->theme() == t;
            if (button(
                    lbl,
                    chipBtn.background(active ? "#ff6a00" : "#1a1a24")
                        .color(active ? "#ffffff" : "#e2e8f0"))) {
                ctx->setTheme(t);
            }
        };
        tBtn("Dark", Theme::Dark);
        tBtn("Light", Theme::Light);
        tBtn("Contrast", Theme::HighContrast);
        tBtn("Midnight", Theme::Midnight);
        tBtn("Nord", Theme::Nord);
        end();

        box(style().flex(Row).wrap(true).gap(4));
        if (button("Radius 4", chipBtn)) {
            ctx->setVar("radius", 4);
        }
        if (button("Radius 10", chipBtn)) {
            ctx->setVar("radius", 10);
        }
        if (button("Reset Tokens", chipBtn)) {
            ctx->styleStore().resetUserVars();
        }
        end();
    }

    end();
    end();
    tagLastOverlayChildAsInternal(*ctx);
    ctx->popId();
    popOverlay();
}

std::string debugSnapshotJson(const UiDebugOptions& options) {
    Context* ctx = currentContext();
    if (ctx == nullptr) {
        return std::string("{}");
    }
    return ctx->exportDebugSnapshotJson(options);
}

bool enableLiveDebugger(uint16_t port, std::string_view jsonOutputDir) {
    Context* ctx = currentContext();
    if (ctx == nullptr) {
        return false;
    }
    return ctx->enableLiveDebugger(port, jsonOutputDir);
}

void disableLiveDebugger() {
    Context* ctx = currentContext();
    if (ctx != nullptr) {
        ctx->disableLiveDebugger();
    }
}
}
