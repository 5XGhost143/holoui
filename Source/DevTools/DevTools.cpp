#include "Widgets/Widgets.h"

#include "Core/Context.h"

#include <algorithm>
#include <cstdio>

namespace holo {
namespace {
const char* widgetTypeName(WidgetType type) {
    switch (type) {
    case WidgetType::Window:
        return "Window";
    case WidgetType::Box:
        return "Box";
    case WidgetType::Text:
        return "Text";
    case WidgetType::Button:
        return "Button";
    case WidgetType::Checkbox:
        return "Checkbox";
    case WidgetType::Toggle:
        return "Toggle";
    case WidgetType::Slider:
        return "Slider";
    case WidgetType::TextInput:
        return "TextInput";
    case WidgetType::Image:
        return "Image";
    case WidgetType::ScrollArea:
        return "ScrollArea";
    case WidgetType::Separator:
        return "Separator";
    default:
        return "Node";
    }
}
}

void showInspector() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !ctx->uiDevMode()) {
        return;
    }

    const Vec2 mouse = ctx->input().mousePosition();
    const auto nodes = ctx->layout().nodes();
    const LayoutNode* hoveredNode = nullptr;
    for (size_t i = nodes.size(); i > 0;) {
        i -= 1;
        const LayoutNode& cand = nodes[i];
        if (!cand.computed.visible || cand.computed.display == DisplayMode::None) {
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

    const Rect b = hoveredNode->borderBox;
    const Rect c = hoveredNode->contentBox;
    char infoBuf[160];
    std::snprintf(
        infoBuf,
        sizeof(infoBuf),
        "%s  %.0fx%.0f @ (%.0f, %.0f)  pad(%.0f,%.0f,%.0f,%.0f)",
        widgetTypeName(hoveredNode->widgetType),
        static_cast<double>(b.width),
        static_cast<double>(b.height),
        static_cast<double>(b.x),
        static_cast<double>(b.y),
        static_cast<double>(hoveredNode->computed.padding.top),
        static_cast<double>(hoveredNode->computed.padding.right),
        static_cast<double>(hoveredNode->computed.padding.bottom),
        static_cast<double>(hoveredNode->computed.padding.left));

    pushOverlay();
    box(style()
        .position(Absolute)
        .left(b.x)
        .top(b.y)
        .width(b.width)
        .height(b.height)
        .background(rgba(74, 140, 255, 0.16f))
        .border(1, "#4a8cff")
        .pointerEvents(false));
    end();
    if (!c.isEmpty()) {
        box(style()
            .position(Absolute)
            .left(c.x)
            .top(c.y)
            .width(c.width)
            .height(c.height)
            .background(rgba(34, 197, 94, 0.14f))
            .pointerEvents(false));
        end();
    }

    const float tipY = b.y > 32.0f ? (b.y - 30.0f) : (b.bottom() + 6.0f);
    box(style()
        .position(Absolute)
        .left(std::clamp(b.x, 8.0f, std::max(8.0f, ctx->viewportSize().x - 320.0f)))
        .top(tipY)
        .padding(4, 8)
        .radius(6)
        .background("#0f172a")
        .border(1, "#4a8cff")
        .pointerEvents(false));
    text(infoBuf, style().fontSize(11).color("#f8fafc"));
    end();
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
    end();

    end();
    popOverlay();
}
}
