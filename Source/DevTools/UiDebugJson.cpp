#include "DevTools/UiDebugJson.h"

#include "Core/Context.h"
#include "Layout/LayoutEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace holo {
namespace {
void appendJsonEscaped(std::string& out, std::string_view text) {
    out.push_back('"');
    for (unsigned char ch : text) {
        if (ch == '"') {
            out.append("\\\"");
        } else if (ch == '\\') {
            out.append("\\\\");
        } else if (ch == '\b') {
            out.append("\\b");
        } else if (ch == '\f') {
            out.append("\\f");
        } else if (ch == '\n') {
            out.append("\\n");
        } else if (ch == '\r') {
            out.append("\\r");
        } else if (ch == '\t') {
            out.append("\\t");
        } else if (ch < 32u) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(ch));
            out.append(buf);
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    out.push_back('"');
}

void appendJsonFloat(std::string& out, float value) {
    if (!std::isfinite(value)) {
        out.append("0");
        return;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(value));
    out.append(buf);
}

void appendJsonRect(std::string& out, const Rect& r) {
    out.append("{\"x\":");
    appendJsonFloat(out, r.x);
    out.append(",\"y\":");
    appendJsonFloat(out, r.y);
    out.append(",\"w\":");
    appendJsonFloat(out, r.width);
    out.append(",\"h\":");
    appendJsonFloat(out, r.height);
    out.push_back('}');
}

std::string colorToHexString(const Color& c) {
    auto byteOf = [](float v) -> unsigned int {
        const long clamped = std::clamp(std::lround(v * 255.0f), 0L, 255L);
        return static_cast<unsigned int>(clamped);
    };
    char buf[16];
    std::snprintf(
        buf,
        sizeof(buf),
        "#%02x%02x%02x%02x",
        byteOf(c.r),
        byteOf(c.g),
        byteOf(c.b),
        byteOf(c.a));
    return std::string(buf);
}

const char* scaleModeName(ScaleMode mode) {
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
        return "Unknown";
    }
}

const char* justifyName(JustifyContent j) {
    switch (j) {
    case JustifyContent::Start:
        return "Start";
    case JustifyContent::Center:
        return "Center";
    case JustifyContent::End:
        return "End";
    case JustifyContent::SpaceBetween:
        return "SpaceBetween";
    case JustifyContent::SpaceAround:
        return "SpaceAround";
    case JustifyContent::SpaceEvenly:
        return "SpaceEvenly";
    default:
        return "Start";
    }
}

const char* alignName(AlignMode a) {
    switch (a) {
    case AlignMode::Start:
        return "Start";
    case AlignMode::Center:
        return "Center";
    case AlignMode::End:
        return "End";
    case AlignMode::Stretch:
        return "Stretch";
    case AlignMode::Baseline:
        return "Baseline";
    default:
        return "Stretch";
    }
}

const char* themeName(Theme t) {
    switch (t) {
    case Theme::Dark:
        return "Dark";
    case Theme::Light:
        return "Light";
    case Theme::HighContrast:
        return "HighContrast";
    case Theme::Midnight:
        return "Midnight";
    case Theme::Nord:
        return "Nord";
    default:
        return "Custom";
    }
}

bool isDevToolsSubtreeNode(std::span<const LayoutNode> nodes, NodeId nodeId) {
    NodeId cur = nodeId;
    while (cur != kInvalidNode && static_cast<size_t>(cur) < nodes.size()) {
        if (nodes[static_cast<size_t>(cur)].stableKey == kDevToolsInternalRootKey) {
            return true;
        }
        cur = nodes[static_cast<size_t>(cur)].parent;
    }
    return false;
}

bool hasScrollAncestor(std::span<const LayoutNode> nodes, NodeId nodeId) {
    NodeId cur = nodes[static_cast<size_t>(nodeId)].parent;
    while (cur != kInvalidNode && static_cast<size_t>(cur) < nodes.size()) {
        const LayoutNode& anc = nodes[static_cast<size_t>(cur)];
        if (anc.computed.rare->overflow == OverflowMode::Scroll ||
            anc.computed.rare->overflow == OverflowMode::Hidden) {
            return true;
        }
        cur = anc.parent;
    }
    return false;
}

bool isInteractiveType(WidgetType type) {
    switch (type) {
    case WidgetType::Button:
    case WidgetType::Checkbox:
    case WidgetType::Toggle:
    case WidgetType::Slider:
    case WidgetType::TextInput:
        return true;
    default:
        return false;
    }
}

bool isMeaningfulLeafOrContainer(const LayoutNode& n) {
    if (!n.textContent.empty() || !n.richSpans.empty() || !n.children.empty()) {
        return true;
    }
    if (isInteractiveType(n.widgetType) || n.widgetType == WidgetType::Image ||
        n.widgetType == WidgetType::ScrollArea) {
        return true;
    }
    return n.computed.background.isVisible() || n.computed.hasAnyBorder();
}

std::string nodeLabelPreview(const LayoutNode& n) {
    if (!n.textContent.empty()) {
        if (n.textContent.size() > 64) {
            size_t cut = 61;
            while (cut > 0 && (static_cast<uint8_t>(n.textContent[cut]) & 0xC0u) == 0x80u) {
                cut -= 1;
            }
            return n.textContent.substr(0, cut) + "...";
        }
        return n.textContent;
    }
    if (!n.richSpans.empty()) {
        return n.richSpans[0].text;
    }
    return std::string();
}

bool isNodeClippedAgainstParentClip(const LayoutNode& n) {
    if (!n.hasClip || n.clipBox.isEmpty() || n.borderBox.isEmpty()) {
        return false;
    }
    constexpr float kTol = 2.0f;
    return n.borderBox.x + kTol < n.clipBox.x ||
        n.borderBox.y + kTol < n.clipBox.y ||
        n.borderBox.right() - kTol > n.clipBox.right() ||
        n.borderBox.bottom() - kTol > n.clipBox.bottom();
}

void appendAnomalyJson(std::string& out, const UiLayoutAnomaly& a) {
    out.append("{\"code\":");
    appendJsonEscaped(out, a.code);
    out.append(",\"nodeIndex\":");
    out.append(std::to_string(a.nodeIndex));
    out.append(",\"stableKey\":");
    out.append(std::to_string(a.stableKey));
    out.append(",\"type\":");
    appendJsonEscaped(out, a.widgetType);
    out.append(",\"label\":");
    appendJsonEscaped(out, a.label);
    out.append(",\"bounds\":");
    appendJsonRect(out, a.bounds);
    out.append(",\"detail\":");
    appendJsonEscaped(out, a.detail);
    out.push_back('}');
}

void appendNodeJson(
    std::string& out,
    const Context& ctx,
    std::span<const LayoutNode> nodes,
    NodeId nodeId,
    int depth,
    const UiDebugOptions& options) {
    const LayoutNode& n = nodes[static_cast<size_t>(nodeId)];
    out.append("{\"nodeIndex\":");
    out.append(std::to_string(nodeId));
    out.append(",\"stableKey\":");
    out.append(std::to_string(n.stableKey));
    out.append(",\"type\":");
    appendJsonEscaped(out, UiDebugJson::widgetTypeName(static_cast<int>(n.widgetType)));
    out.append(",\"label\":");
    appendJsonEscaped(out, nodeLabelPreview(n));
    out.append(",\"selected\":");
    out.append((options.selectedNodeKey != 0 && n.stableKey == options.selectedNodeKey) ? "true" : "false");

    out.append(",\"bounds\":{\"border\":");
    appendJsonRect(out, n.borderBox);
    out.append(",\"content\":");
    appendJsonRect(out, n.contentBox);
    if (n.hasClip) {
        out.append(",\"clip\":");
        appendJsonRect(out, n.clipBox);
    }
    out.append(",\"margin\":{\"t\":");
    appendJsonFloat(out, n.computed.margin.top);
    out.append(",\"r\":");
    appendJsonFloat(out, n.computed.margin.right);
    out.append(",\"b\":");
    appendJsonFloat(out, n.computed.margin.bottom);
    out.append(",\"l\":");
    appendJsonFloat(out, n.computed.margin.left);
    out.append("},\"padding\":{\"t\":");
    appendJsonFloat(out, n.computed.padding.top);
    out.append(",\"r\":");
    appendJsonFloat(out, n.computed.padding.right);
    out.append(",\"b\":");
    appendJsonFloat(out, n.computed.padding.bottom);
    out.append(",\"l\":");
    appendJsonFloat(out, n.computed.padding.left);
    out.append("}}");

    const char* dispStr = n.computed.display == DisplayMode::None
        ? "None"
        : (n.computed.display == DisplayMode::Grid ? "Grid" : "Flex");
    const char* dirStr = n.computed.flexDirection == FlexDirection::Row ? "Row" : "Column";
    out.append(",\"layout\":{\"display\":");
    appendJsonEscaped(out, dispStr);
    out.append(",\"flexDir\":");
    appendJsonEscaped(out, dirStr);
    out.append(",\"wrap\":");
    out.append(n.computed.flexWrap ? "true" : "false");
    out.append(",\"justify\":");
    appendJsonEscaped(out, justifyName(n.computed.justifyContent));
    out.append(",\"align\":");
    appendJsonEscaped(out, alignName(n.computed.alignItems));
    out.append(",\"grow\":");
    appendJsonFloat(out, n.computed.flexGrow);
    out.append(",\"shrink\":");
    appendJsonFloat(out, n.computed.flexShrink);
    if (!n.resolvedGridTrackWidths.empty()) {
        out.append(",\"gridCols\":");
        out.append(std::to_string(n.resolvedGridTrackWidths.size()));
    }
    if (n.computed.rare->overflow == OverflowMode::Scroll) {
        out.append(",\"scroll\":{\"offsetX\":");
        appendJsonFloat(out, n.scrollOffset.x);
        out.append(",\"offsetY\":");
        appendJsonFloat(out, n.scrollOffset.y);
        out.append(",\"maxX\":");
        appendJsonFloat(out, n.maxScroll.x);
        out.append(",\"maxY\":");
        appendJsonFloat(out, n.maxScroll.y);
        out.append(",\"extentW\":");
        appendJsonFloat(out, n.contentExtent.x);
        out.append(",\"extentH\":");
        appendJsonFloat(out, n.contentExtent.y);
        out.push_back('}');
    }
    out.push_back('}');

    out.append(",\"flags\":{\"visible\":");
    out.append(n.computed.visible ? "true" : "false");
    out.append(",\"hovered\":");
    out.append(n.flags.hovered ? "true" : "false");
    out.append(",\"active\":");
    out.append(n.flags.active ? "true" : "false");
    out.append(",\"focused\":");
    out.append(n.flags.focused ? "true" : "false");
    out.append(",\"disabled\":");
    out.append(n.flags.disabled ? "true" : "false");
    out.append(",\"clipped\":");
    out.append(isNodeClippedAgainstParentClip(n) ? "true" : "false");
    out.append(",\"pointerEvents\":");
    out.append(n.computed.pointerEvents ? "true" : "false");
    out.push_back('}');

    if (options.includeStyles) {
        out.append(",\"style\":{\"fontSize\":");
        appendJsonFloat(out, n.computed.fontSize);
        out.append(",\"fontWeight\":");
        out.append(std::to_string(n.computed.fontWeight));
        out.append(",\"opacity\":");
        appendJsonFloat(out, n.computed.opacity);
        out.append(",\"zIndex\":");
        out.append(std::to_string(n.computed.zIndex));
        out.append(",\"color\":");
        appendJsonEscaped(out, colorToHexString(n.computed.textColor));
        if (n.computed.background.isVisible()) {
            out.append(",\"bg\":");
            appendJsonEscaped(out, colorToHexString(n.computed.background.startColor));
        }
        if (n.computed.hasAnyBorder()) {
            out.append(",\"borderColor\":");
            appendJsonEscaped(out, colorToHexString(n.computed.borderColor));
        }
        out.push_back('}');
    }

    out.append(",\"children\":[");
    if (depth < options.maxTreeDepth) {
        bool firstChild = true;
        for (NodeId childId : n.children) {
            if (childId < 0 || static_cast<size_t>(childId) >= nodes.size()) {
                continue;
            }
            if (nodes[static_cast<size_t>(childId)].stableKey == kDevToolsInternalRootKey) {
                continue;
            }
            if (!firstChild) {
                out.push_back(',');
            }
            firstChild = false;
            appendNodeJson(out, ctx, nodes, childId, depth + 1, options);
        }
    }
    out.append("]}");
}

void collectSummaries(
    std::span<const LayoutNode> nodes,
    std::unordered_map<uint64_t, UiDebugNodeSummary>& out) {
    out.clear();
    for (size_t i = 0; i < nodes.size(); i++) {
        const LayoutNode& n = nodes[i];
        if (isDevToolsSubtreeNode(nodes, static_cast<NodeId>(i))) {
            continue;
        }
        const uint64_t key = n.stableKey != 0
            ? n.stableKey
            : (0xF000000000000000ULL | static_cast<uint64_t>(i));
        UiDebugNodeSummary s;
        s.stableKey = key;
        s.nodeIndex = static_cast<uint32_t>(i);
        s.widgetType = UiDebugJson::widgetTypeName(static_cast<int>(n.widgetType));
        s.label = nodeLabelPreview(n);
        s.borderBox = n.borderBox;
        s.visible = n.computed.visible;
        s.hovered = n.flags.hovered;
        s.focused = n.flags.focused;
        s.active = n.flags.active;
        s.clipped = isNodeClippedAgainstParentClip(n);
        out[key] = std::move(s);
    }
}

bool rectChanged(const Rect& a, const Rect& b) {
    return std::fabs(a.x - b.x) > 0.5f ||
        std::fabs(a.y - b.y) > 0.5f ||
        std::fabs(a.width - b.width) > 0.5f ||
        std::fabs(a.height - b.height) > 0.5f;
}

void appendFrameHeader(std::string& out, const Context& ctx) {
    const Vec2 vp = ctx.viewportSize();
    const Vec2 fb = ctx.framebufferSize();
    const Vec2 mouseL = ctx.input().mousePosition();
    const float effScale = ctx.effectiveScale();
    const FrameMetrics& m = ctx.metrics();

    out.append("{\"index\":");
    out.append(std::to_string(ctx.frameIndex()));
    out.append(",\"logicalViewport\":{\"w\":");
    appendJsonFloat(out, vp.x);
    out.append(",\"h\":");
    appendJsonFloat(out, vp.y);
    out.append("},\"framebufferSize\":{\"w\":");
    appendJsonFloat(out, fb.x);
    out.append(",\"h\":");
    appendJsonFloat(out, fb.y);
    out.append("},\"dpiScale\":");
    appendJsonFloat(out, ctx.platformDpiScale());
    out.append(",\"viewportScale\":");
    appendJsonFloat(out, ctx.viewportScale());
    out.append(",\"effectiveScale\":");
    appendJsonFloat(out, effScale);
    out.append(",\"scaleMode\":");
    appendJsonEscaped(out, scaleModeName(ctx.scaleMode()));
    out.append(",\"mouseLogical\":{\"x\":");
    appendJsonFloat(out, mouseL.x);
    out.append(",\"y\":");
    appendJsonFloat(out, mouseL.y);
    out.append("},\"mousePhysical\":{\"x\":");
    appendJsonFloat(out, mouseL.x * effScale);
    out.append(",\"y\":");
    appendJsonFloat(out, mouseL.y * effScale);
    out.append("},\"focusedId\":");
    out.append(std::to_string(ctx.focusedWidget()));
    out.append(",\"titleBarVisible\":");
    out.append(ctx.isTitleBarVisible() ? "true" : "false");
    out.append(",\"metrics\":{\"frameMs\":");
    appendJsonFloat(out, m.frameMs);
    out.append(",\"layoutMs\":");
    appendJsonFloat(out, m.layoutMs);
    out.append(",\"nodes\":");
    out.append(std::to_string(m.nodeCount));
    out.append(",\"cmds\":");
    out.append(std::to_string(m.drawCommandCount));
    out.append(",\"layers\":");
    out.append(std::to_string(m.layerCount));
    out.append(",\"verts\":");
    out.append(std::to_string(m.vertexCount));
    out.append(",\"indices\":");
    out.append(std::to_string(m.indexCount));
    out.append(",\"atlasW\":");
    out.append(std::to_string(m.atlasWidth));
    out.append(",\"atlasH\":");
    out.append(std::to_string(m.atlasHeight));
    out.append("}}");
}
void collectCacheDfs(
    std::span<const LayoutNode> nodes,
    NodeId nodeId,
    int depth,
    std::vector<UiDebugNodeCache>& outNodes) {
    if (nodeId < 0 || static_cast<size_t>(nodeId) >= nodes.size()) {
        return;
    }
    const LayoutNode& n = nodes[static_cast<size_t>(nodeId)];
    if (n.stableKey == kDevToolsInternalRootKey) {
        return;
    }
    UiDebugNodeCache entry;
    entry.stableKey = n.stableKey;
    entry.parentIndex = n.parent;
    entry.nodeIndex = static_cast<uint32_t>(nodeId);
    entry.depth = depth;
    entry.widgetType = UiDebugJson::widgetTypeName(static_cast<int>(n.widgetType));
    entry.label = nodeLabelPreview(n);
    entry.borderBox = n.borderBox;
    entry.contentBox = n.contentBox;
    entry.clipBox = n.clipBox;
    entry.hasClip = n.hasClip;
    entry.margin = n.computed.margin;
    entry.padding = n.computed.padding;
    entry.layoutTag = n.computed.display == DisplayMode::Grid
        ? "Grid"
        : (n.computed.flexDirection == FlexDirection::Row ? "Row" : "Col");
    entry.visible = n.computed.visible && n.computed.display != DisplayMode::None;
    entry.hovered = n.flags.hovered;
    entry.focused = n.flags.focused;
    entry.active = n.flags.active;
    entry.clipped = isNodeClippedAgainstParentClip(n);
    entry.pointerEvents = n.computed.pointerEvents;
    entry.fontSize = n.computed.fontSize;
    entry.opacity = n.computed.opacity;
    entry.contentExtent = n.contentExtent;
    entry.maxScroll = n.maxScroll;
    entry.bgHex = n.computed.background.isVisible()
        ? colorToHexString(n.computed.background.startColor)
        : std::string("none");
    entry.colorHex = colorToHexString(n.computed.textColor);
    outNodes.push_back(std::move(entry));

    for (NodeId childId : n.children) {
        collectCacheDfs(nodes, childId, depth + 1, outNodes);
    }
}
}

void UiDebugSession::reset() {
    lastFrameIndex = 0;
    previousNodes.clear();
    previousAnomalies.clear();
    previousViewportW = 0.0f;
    previousViewportH = 0.0f;
    previousScale = 0.0f;
}

const char* UiDebugJson::widgetTypeName(int widgetTypeValue) {
    switch (static_cast<WidgetType>(widgetTypeValue)) {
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

void UiDebugJson::captureNodeCache(const Context& ctx, std::vector<UiDebugNodeCache>& outNodes) {
    outNodes.clear();
    const auto nodes = ctx.layout().nodes();
    outNodes.reserve(nodes.size());
    for (size_t i = 0; i < nodes.size(); i++) {
        if (nodes[i].parent == kInvalidNode && nodes[i].stableKey != kDevToolsInternalRootKey) {
            collectCacheDfs(nodes, static_cast<NodeId>(i), 0, outNodes);
        }
    }
}

std::vector<UiLayoutAnomaly> UiDebugJson::detectAnomalies(const Context& ctx) {
    std::vector<UiLayoutAnomaly> result;
    const auto nodes = ctx.layout().nodes();
    const Vec2 vp = ctx.viewportSize();
    const Vec2 fb = ctx.framebufferSize();

    if (vp.x > 0.0f && vp.y > 0.0f && fb.x > 0.0f && fb.y > 0.0f) {
        const float actualRatioX = fb.x / vp.x;
        if (std::fabs(actualRatioX - ctx.effectiveScale()) > 0.05f) {
            UiLayoutAnomaly a;
            a.code = "SCALE_MISMATCH";
            a.widgetType = "Viewport";
            a.bounds = Rect(0.0f, 0.0f, vp.x, vp.y);
            a.detail = "Framebuffer-to-logical scale differs from Context::effectiveScale().";
            result.push_back(std::move(a));
        }
    }

    for (size_t i = 0; i < nodes.size(); i++) {
        const NodeId id = static_cast<NodeId>(i);
        const LayoutNode& n = nodes[i];
        if (!n.computed.visible || n.computed.display == DisplayMode::None) {
            continue;
        }
        if (isDevToolsSubtreeNode(nodes, id)) {
            continue;
        }

        if ((n.borderBox.width <= 0.1f || n.borderBox.height <= 0.1f) &&
            isMeaningfulLeafOrContainer(n) &&
            n.widgetType != WidgetType::Separator) {
            UiLayoutAnomaly a;
            a.code = "ZERO_SIZE";
            a.stableKey = n.stableKey;
            a.nodeIndex = static_cast<uint32_t>(i);
            a.widgetType = widgetTypeName(static_cast<int>(n.widgetType));
            a.label = nodeLabelPreview(n);
            a.bounds = n.borderBox;
            a.detail = "Visible node collapsed to zero width or height.";
            result.push_back(std::move(a));
        }

        if (n.parent != kInvalidNode && !hasScrollAncestor(nodes, id) &&
            vp.x > 0.0f && vp.y > 0.0f && n.borderBox.width > 0.0f && n.borderBox.height > 0.0f) {
            constexpr float kEdgeTol = 2.0f;
            if (n.borderBox.x < -kEdgeTol || n.borderBox.y < -kEdgeTol ||
                n.borderBox.right() > vp.x + kEdgeTol || n.borderBox.bottom() > vp.y + kEdgeTol) {
                UiLayoutAnomaly a;
                a.code = "OUT_OF_VIEWPORT";
                a.stableKey = n.stableKey;
                a.nodeIndex = static_cast<uint32_t>(i);
                a.widgetType = widgetTypeName(static_cast<int>(n.widgetType));
                a.label = nodeLabelPreview(n);
                a.bounds = n.borderBox;
                a.detail = "Non-scrolled widget extends past logical viewport bounds.";
                result.push_back(std::move(a));
            }
        }

        if (n.hasClip && !n.clipBox.isEmpty() && n.borderBox.width > 0.0f && n.borderBox.height > 0.0f &&
            (isInteractiveType(n.widgetType) || !n.textContent.empty())) {
            bool insideScroll = false;
            NodeId ancId = n.parent;
            while (ancId != kInvalidNode && static_cast<size_t>(ancId) < nodes.size()) {
                if (nodes[static_cast<size_t>(ancId)].computed.rare->overflow == OverflowMode::Scroll) {
                    insideScroll = true;
                    break;
                }
                ancId = nodes[static_cast<size_t>(ancId)].parent;
            }
            if (!insideScroll && isNodeClippedAgainstParentClip(n)) {
                UiLayoutAnomaly a;
                a.code = "OVERFLOW_CLIPPED";
                a.stableKey = n.stableKey;
                a.nodeIndex = static_cast<uint32_t>(i);
                a.widgetType = widgetTypeName(static_cast<int>(n.widgetType));
                a.label = nodeLabelPreview(n);
                a.bounds = n.borderBox;
                a.detail = "Interactive or text widget is clipped by a non-scrollable container.";
                result.push_back(std::move(a));
            }
        }

        if (n.children.size() > 1 && n.computed.display == DisplayMode::Flex) {
            for (size_t aIdx = 0; aIdx < n.children.size(); aIdx++) {
                const NodeId cidA = n.children[aIdx];
                if (cidA < 0 || static_cast<size_t>(cidA) >= nodes.size()) {
                    continue;
                }
                const LayoutNode& childA = nodes[static_cast<size_t>(cidA)];
                if (!childA.computed.visible ||
                    childA.computed.display == DisplayMode::None ||
                    childA.computed.positionMode != PositionMode::Relative ||
                    childA.borderBox.width <= 4.0f ||
                    childA.borderBox.height <= 4.0f ||
                    std::fabs(childA.computed.translate.x) > 0.1f ||
                    std::fabs(childA.computed.translate.y) > 0.1f) {
                    continue;
                }
                for (size_t bIdx = aIdx + 1; bIdx < n.children.size(); bIdx++) {
                    const NodeId cidB = n.children[bIdx];
                    if (cidB < 0 || static_cast<size_t>(cidB) >= nodes.size()) {
                        continue;
                    }
                    const LayoutNode& childB = nodes[static_cast<size_t>(cidB)];
                    if (!childB.computed.visible ||
                        childB.computed.display == DisplayMode::None ||
                        childB.computed.positionMode != PositionMode::Relative ||
                        childB.borderBox.width <= 4.0f ||
                        childB.borderBox.height <= 4.0f ||
                        std::fabs(childB.computed.translate.x) > 0.1f ||
                        std::fabs(childB.computed.translate.y) > 0.1f) {
                        continue;
                    }
                    const Rect inter = childA.borderBox.intersect(childB.borderBox);
                    if (inter.width > 3.0f && inter.height > 3.0f) {
                        UiLayoutAnomaly a;
                        a.code = "SIBLING_OVERLAP";
                        a.stableKey = childB.stableKey;
                        a.nodeIndex = static_cast<uint32_t>(cidB);
                        a.widgetType = widgetTypeName(static_cast<int>(childB.widgetType));
                        a.label = nodeLabelPreview(childB);
                        a.bounds = inter;
                        a.detail = "Flow sibling overlaps previous child inside flex container.";
                        result.push_back(std::move(a));
                    }
                }
            }
        }
    }

    return result;
}

std::string UiDebugJson::exportSnapshot(const Context& ctx, const UiDebugOptions& options) {
    std::string out;
    out.reserve(4096);
    out.append("{\"schema\":\"holoui.debug.v1\",\"frame\":");
    appendFrameHeader(out, ctx);

    out.append(",\"selectedNodeKey\":");
    out.append(std::to_string(options.selectedNodeKey));

    if (options.includeTheme) {
        out.append(",\"theme\":{\"name\":");
        appendJsonEscaped(out, themeName(ctx.theme()));
        out.append(",\"tokens\":");
        out.append(ctx.styleStore().exportThemeJson());
        out.push_back('}');
    }

    if (options.includeAnomalies) {
        const std::vector<UiLayoutAnomaly> anomalies = detectAnomalies(ctx);
        out.append(",\"anomalies\":[");
        for (size_t i = 0; i < anomalies.size(); i++) {
            if (i > 0) {
                out.push_back(',');
            }
            appendAnomalyJson(out, anomalies[i]);
        }
        out.push_back(']');
    }

    if (options.includeDrawSummary) {
        const DrawList& dl = ctx.drawList();
        const FrameMetrics& m = ctx.metrics();
        out.append(",\"drawSummary\":{\"commands\":");
        out.append(std::to_string(dl.commands().size()));
        out.append(",\"vertices\":");
        out.append(std::to_string(dl.vertices().size()));
        out.append(",\"indices\":");
        out.append(std::to_string(dl.indices().size()));
        out.append(",\"layers\":");
        out.append(std::to_string(m.layerCount));
        out.append(",\"frameHash\":");
        out.append(std::to_string(dl.frameHash()));
        out.push_back('}');
    }

    if (options.includeTree) {
        const auto nodes = ctx.layout().nodes();
        out.append(",\"tree\":[");
        bool firstRoot = true;
        for (size_t i = 0; i < nodes.size(); i++) {
            if (nodes[i].parent == kInvalidNode && nodes[i].stableKey != kDevToolsInternalRootKey) {
                if (!firstRoot) {
                    out.push_back(',');
                }
                firstRoot = false;
                appendNodeJson(out, ctx, nodes, static_cast<NodeId>(i), 0, options);
            }
        }
        out.push_back(']');
    }

    out.push_back('}');
    return out;
}

std::string UiDebugJson::exportAnomaliesOnly(const Context& ctx) {
    const std::vector<UiLayoutAnomaly> anomalies = detectAnomalies(ctx);
    std::string out = "{\"schema\":\"holoui.anomalies.v1\",\"frameIndex\":";
    out.append(std::to_string(ctx.frameIndex()));
    out.append(",\"count\":");
    out.append(std::to_string(anomalies.size()));
    out.append(",\"anomalies\":[");
    for (size_t i = 0; i < anomalies.size(); i++) {
        if (i > 0) {
            out.push_back(',');
        }
        appendAnomalyJson(out, anomalies[i]);
    }
    out.append("]}");
    return out;
}

std::string UiDebugJson::exportDiff(const Context& ctx, UiDebugSession& session) {
    std::unordered_map<uint64_t, UiDebugNodeSummary> current;
    collectSummaries(ctx.layout().nodes(), current);
    const std::vector<UiLayoutAnomaly> anomalies = detectAnomalies(ctx);

    std::vector<const UiDebugNodeSummary*> changed;
    for (const auto& kv : current) {
        const auto prevIt = session.previousNodes.find(kv.first);
        if (prevIt == session.previousNodes.end()) {
            changed.push_back(&kv.second);
        } else {
            const UiDebugNodeSummary& p = prevIt->second;
            const UiDebugNodeSummary& c = kv.second;
            if (rectChanged(p.borderBox, c.borderBox) ||
                p.label != c.label ||
                p.visible != c.visible ||
                p.hovered != c.hovered ||
                p.focused != c.focused ||
                p.active != c.active ||
                p.clipped != c.clipped) {
                changed.push_back(&kv.second);
            }
        }
    }

    std::vector<uint64_t> removedKeys;
    for (const auto& kv : session.previousNodes) {
        if (current.find(kv.first) == current.end()) {
            removedKeys.push_back(kv.first);
        }
    }

    std::string out = "{\"schema\":\"holoui.debug.diff.v1\",\"frame\":";
    appendFrameHeader(out, ctx);
    out.append(",\"changedCount\":");
    out.append(std::to_string(changed.size()));
    out.append(",\"changedNodes\":[");
    for (size_t i = 0; i < changed.size(); i++) {
        const UiDebugNodeSummary& c = *changed[i];
        if (i > 0) {
            out.push_back(',');
        }
        out.append("{\"stableKey\":");
        out.append(std::to_string(c.stableKey));
        out.append(",\"nodeIndex\":");
        out.append(std::to_string(c.nodeIndex));
        out.append(",\"type\":");
        appendJsonEscaped(out, c.widgetType);
        out.append(",\"label\":");
        appendJsonEscaped(out, c.label);
        out.append(",\"bounds\":");
        appendJsonRect(out, c.borderBox);
        out.append(",\"hovered\":");
        out.append(c.hovered ? "true" : "false");
        out.append(",\"focused\":");
        out.append(c.focused ? "true" : "false");
        out.append(",\"clipped\":");
        out.append(c.clipped ? "true" : "false");
        out.push_back('}');
    }
    out.append("],\"removedKeys\":[");
    for (size_t i = 0; i < removedKeys.size(); i++) {
        if (i > 0) {
            out.push_back(',');
        }
        out.append(std::to_string(removedKeys[i]));
    }
    out.append("],\"anomalies\":[");
    for (size_t i = 0; i < anomalies.size(); i++) {
        if (i > 0) {
            out.push_back(',');
        }
        appendAnomalyJson(out, anomalies[i]);
    }
    out.append("]}");

    session.lastFrameIndex = ctx.frameIndex();
    session.previousNodes = std::move(current);
    session.previousAnomalies = anomalies;
    session.previousViewportW = ctx.viewportSize().x;
    session.previousViewportH = ctx.viewportSize().y;
    session.previousScale = ctx.effectiveScale();
    return out;
}
}
