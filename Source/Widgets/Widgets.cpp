#include "Widgets/Widgets.h"

#include "Core/Context.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace holo {

namespace {

bool isUtf8ContinuationByte(char byte) {
    return (static_cast<uint8_t>(byte) & 0xC0u) == 0x80u;
}

size_t stepUtf8Left(const std::string& textValue, size_t pos) {
    if (pos == 0) {
        return 0;
    }
    size_t next = pos - 1;
    while (next > 0 && isUtf8ContinuationByte(textValue[next])) {
        next -= 1;
    }
    return next;
}

size_t stepUtf8Right(const std::string& textValue, size_t pos) {
    if (pos >= textValue.size()) {
        return textValue.size();
    }
    size_t next = pos + 1;
    while (next < textValue.size() && isUtf8ContinuationByte(textValue[next])) {
        next += 1;
    }
    return next;
}

std::string stripControlCharacters(std::string_view input) {
    std::string clean;
    clean.reserve(input.size());
    for (char ch : input) {
        const uint8_t code = static_cast<uint8_t>(ch);
        if (code >= 32u && code != 127u) {
            clean.push_back(ch);
        }
    }
    return clean;
}

void assignNodeInteraction(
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

Style defaultWindowStyle() {
    return style()
        .width(clamp(320, percent(90), 540))
        .margin(28, Auto)
        .padding(22)
        .flex(Column)
        .gap(14)
        .background(var("surface"))
        .color(var("text"))
        .radius(16)
        .border(1, var("border"))
        .shadow(0.0f, 16.0f, 36.0f, rgba(0, 0, 0, 0.45f));
}

Style defaultButtonStyle() {
    return style()
        .padding(10, 18)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .color(var("text"))
        .border(1, var("border"))
        .fontSize(15)
        .fontWeight(600)
        .textAlign(Center)
        .cursor(Pointer)
        .transition(0.16f, EaseOut)
        .hover(style().background(var("accent-hover")).color("#ffffff").borderColor("transparent"))
        .active(style().background(var("accent")).color("#ffffff").scale(0.98f))
        .focusVisible(style().outline(2, var("accent")))
        .disabled(style().opacity(0.45f));
}

}

void window(std::string_view title, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId(title);
    const NodeId panelId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Window,
        customStyle,
        id,
        defaultWindowStyle());

    if (!title.empty()) {
        const Style headerStyle = style()
            .fontSize(18)
            .fontWeight(700)
            .margin(0, 0, 4, 0);
        const NodeId titleNode = ctx->layout().addNode(panelId, WidgetType::Text, headerStyle);
        ctx->layout().node(titleNode).textContent = std::string(title);
    }

    ctx->pushContainerNode(panelId, id);
}

void box(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("box");
    const NodeId boxId = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Box, customStyle, id);
    ctx->pushContainerNode(boxId, id);
}

void scrollArea(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("scroll");
    const Style defaults = style()
        .flex(Column)
        .gap(10)
        .overflow(Scroll)
        .smoothScroll();
    const NodeId areaId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::ScrollArea,
        customStyle,
        id,
        defaults);
    ctx->pushContainerNode(areaId, id);
}

void end() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    ctx->popContainerNode();
}

void text(std::string_view content, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId(content);
    const NodeId textId = ctx->layout().addNode(ctx->currentParentNode(), WidgetType::Text, customStyle, id);
    ctx->layout().node(textId).textContent = std::string(content);
}

bool button(std::string_view label, const Style& customStyle, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);

    bool activated = interaction.clicked;
    if (enabled && interaction.focused) {
        if (ctx->input().wasKeyPressed(Key::Enter) || ctx->input().wasKeyPressed(Key::Space)) {
            activated = true;
        }
    }

    const NodeId btnId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        customStyle,
        id,
        defaultButtonStyle());
    LayoutNode& btnNode = ctx->layout().node(btnId);
    btnNode.textContent = std::string(label);
    assignNodeInteraction(btnNode, interaction, enabled);

    return activated;
}

bool checkbox(std::string_view label, bool& checked, const Style& customStyle, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);

    bool changed = false;
    if (enabled) {
        const bool keyToggle = interaction.focused &&
            (ctx->input().wasKeyPressed(Key::Space) || ctx->input().wasKeyPressed(Key::Enter));
        if (interaction.clicked || keyToggle) {
            checked = !checked;
            changed = true;
        }
    }

    const Style rowDefaults = style()
        .flex(Row)
        .align(Center)
        .gap(10)
        .cursor(Pointer)
        .disabled(style().opacity(0.45f));

    const NodeId rowId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Checkbox,
        customStyle,
        id,
        rowDefaults);
    assignNodeInteraction(ctx->layout().node(rowId), interaction, enabled, checked);

    const Style indicatorStyle = style()
        .width(20)
        .height(20)
        .radius(6)
        .background(var("surface-elevated"))
        .border(1.5f, var("border"))
        .hover(style().borderColor(var("accent")))
        .focusVisible(style().outline(2, var("accent")))
        .checked(style().background(var("accent")).borderColor(var("accent")));

    const NodeId boxNodeId = ctx->layout().addNode(rowId, WidgetType::Box, indicatorStyle);
    LayoutNode& boxNode = ctx->layout().node(boxNodeId);
    assignNodeInteraction(boxNode, interaction, enabled, checked);
    if (checked) {
        boxNode.overlay = NodeVisualOverlay::Checkmark;
    }

    if (!label.empty()) {
        const NodeId labelId = ctx->layout().addNode(rowId, WidgetType::Text, style().fontSize(15));
        ctx->layout().node(labelId).textContent = std::string(label);
    }

    return changed;
}

bool toggle(std::string_view label, bool& value, const Style& customStyle, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);

    bool changed = false;
    if (enabled) {
        const bool keyToggle = interaction.focused &&
            (ctx->input().wasKeyPressed(Key::Space) || ctx->input().wasKeyPressed(Key::Enter));
        if (interaction.clicked || keyToggle) {
            value = !value;
            changed = true;
        }
    }

    const Style rowDefaults = style()
        .flex(Row)
        .align(Center)
        .justify(SpaceBetween)
        .gap(12)
        .cursor(Pointer)
        .disabled(style().opacity(0.45f));

    const NodeId rowId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Toggle,
        customStyle,
        id,
        rowDefaults);
    assignNodeInteraction(ctx->layout().node(rowId), interaction, enabled, value);

    if (!label.empty()) {
        const NodeId labelId = ctx->layout().addNode(rowId, WidgetType::Text, style().fontSize(15));
        ctx->layout().node(labelId).textContent = std::string(label);
    }

    const Style trackStyle = style()
        .width(42)
        .height(24)
        .padding(3)
        .radius(999)
        .flex(Row)
        .align(Center)
        .justify(value ? End : Start)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .focusVisible(style().outline(2, var("accent")))
        .checked(style().background(var("accent")).borderColor(var("accent")));

    const NodeId trackId = ctx->layout().addNode(rowId, WidgetType::Box, trackStyle);
    assignNodeInteraction(ctx->layout().node(trackId), interaction, enabled, value);

    const Style knobStyle = style()
        .width(16)
        .height(16)
        .radius(999)
        .background("#ffffff")
        .shadow(0.0f, 1.0f, 3.0f, rgba(0, 0, 0, 0.35f));
    ctx->layout().addNode(trackId, WidgetType::Box, knobStyle);

    return changed;
}

bool slider(
    std::string_view label,
    float& value,
    float minValue,
    float maxValue,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const float safeMin = std::min(minValue, maxValue);
    const float safeMax = std::max(minValue, maxValue);
    const float span = std::max(0.00001f, safeMax - safeMin);
    value = std::clamp(value, safeMin, safeMax);

    const uint64_t containerId = ctx->nextWidgetId(label);
    const uint64_t trackKey = containerId ^ 0x51DE8001ULL;
    WidgetInteraction interaction = ctx->interactWidget(trackKey, true, enabled);

    bool changed = false;
    if (enabled && interaction.held && interaction.hasBounds &&
        interaction.previousBounds.width > 1.0f) {
        const float rel = (ctx->input().mousePosition().x - interaction.previousBounds.x) /
            interaction.previousBounds.width;
        const float nextVal = safeMin + std::clamp(rel, 0.0f, 1.0f) * span;
        if (std::fabs(nextVal - value) > 0.00001f) {
            value = nextVal;
            changed = true;
        }
    }

    if (enabled && interaction.focused) {
        const float step = span * 0.05f;
        if (ctx->input().wasKeyPressed(Key::Left)) {
            const float nextVal = std::clamp(value - step, safeMin, safeMax);
            changed = std::fabs(nextVal - value) > 0.00001f;
            value = nextVal;
        } else if (ctx->input().wasKeyPressed(Key::Right)) {
            const float nextVal = std::clamp(value + step, safeMin, safeMax);
            changed = std::fabs(nextVal - value) > 0.00001f;
            value = nextVal;
        }
    }

    const float ratio = std::clamp((value - safeMin) / span, 0.0f, 1.0f);

    const Style wrapperDefaults = style()
        .flex(Column)
        .gap(6)
        .disabled(style().opacity(0.45f));

    const NodeId wrapperNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Slider,
        customStyle,
        containerId,
        wrapperDefaults);
    assignNodeInteraction(ctx->layout().node(wrapperNode), interaction, enabled);

    if (!label.empty()) {
        const NodeId headerRow = ctx->layout().addNode(
            wrapperNode,
            WidgetType::Box,
            style().flex(Row).justify(SpaceBetween).align(Center));
        const NodeId titleId = ctx->layout().addNode(headerRow, WidgetType::Text, style().fontSize(14));
        ctx->layout().node(titleId).textContent = std::string(label);

        char valueBuf[32];
        std::snprintf(valueBuf, sizeof(valueBuf), "%.2f", static_cast<double>(value));
        const NodeId valId = ctx->layout().addNode(
            headerRow,
            WidgetType::Text,
            style().fontSize(13).color(var("text-muted")));
        ctx->layout().node(valId).textContent = valueBuf;
    }

    const Style trackAreaStyle = style()
        .height(20)
        .cursor(Pointer)
        .focusVisible(style().outline(2, var("accent")));
    const NodeId trackArea = ctx->layout().addNode(wrapperNode, WidgetType::Box, trackAreaStyle, trackKey);
    assignNodeInteraction(ctx->layout().node(trackArea), interaction, enabled);

    const Style railStyle = style()
        .position(Absolute)
        .left(0)
        .right(0)
        .top(7)
        .height(6)
        .radius(999)
        .background(var("surface-elevated"))
        .border(1, var("border"));
    ctx->layout().addNode(trackArea, WidgetType::Box, railStyle);

    const Style fillStyle = style()
        .position(Absolute)
        .left(0)
        .top(7)
        .width(percent(ratio * 100.0f))
        .height(6)
        .radius(999)
        .background(var("accent"));
    ctx->layout().addNode(trackArea, WidgetType::Box, fillStyle);

    const Style thumbStyle = style()
        .position(Absolute)
        .left(calc(percent(ratio * 100.0f) - 8))
        .top(2)
        .width(16)
        .height(16)
        .radius(999)
        .background("#ffffff")
        .border(2, var("accent"))
        .shadow(0.0f, 2.0f, 6.0f, rgba(0, 0, 0, 0.35f));
    ctx->layout().addNode(trackArea, WidgetType::Box, thumbStyle);

    return changed;
}

bool textInput(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(placeholder);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);
    TextEditState& edit = ctx->textEditState(id);
    edit.caretByte = std::min(edit.caretByte, value.size());

    if (interaction.pressed || (interaction.focused && !edit.wasFocused)) {
        edit.caretByte = value.size();
        edit.selectAll = false;
    }

    bool changed = false;
    if (enabled && interaction.focused) {
        const InputState& input = ctx->input();

        if (input.isCtrlDown() && input.wasKeyPressed(Key::A)) {
            edit.selectAll = !value.empty();
            edit.caretByte = value.size();
        }

        if (input.wasKeyPressed(Key::Backspace)) {
            if (edit.selectAll && !value.empty()) {
                value.clear();
                edit.caretByte = 0;
                edit.selectAll = false;
                changed = true;
            } else if (edit.caretByte > 0) {
                const size_t prev = stepUtf8Left(value, edit.caretByte);
                value.erase(prev, edit.caretByte - prev);
                edit.caretByte = prev;
                changed = true;
            }
        }

        if (input.wasKeyPressed(Key::Delete)) {
            if (edit.selectAll && !value.empty()) {
                value.clear();
                edit.caretByte = 0;
                edit.selectAll = false;
                changed = true;
            } else if (edit.caretByte < value.size()) {
                const size_t next = stepUtf8Right(value, edit.caretByte);
                value.erase(edit.caretByte, next - edit.caretByte);
                changed = true;
            }
        }

        const std::string typed = stripControlCharacters(input.textInput());
        if (!typed.empty()) {
            if (edit.selectAll) {
                value.clear();
                edit.caretByte = 0;
                edit.selectAll = false;
            }
            value.insert(edit.caretByte, typed);
            edit.caretByte += typed.size();
            changed = true;
        }

        if (input.wasKeyPressed(Key::Left)) {
            edit.selectAll = false;
            edit.caretByte = stepUtf8Left(value, edit.caretByte);
        }
        if (input.wasKeyPressed(Key::Right)) {
            edit.selectAll = false;
            edit.caretByte = stepUtf8Right(value, edit.caretByte);
        }
        if (input.wasKeyPressed(Key::Home)) {
            edit.selectAll = false;
            edit.caretByte = 0;
        }
        if (input.wasKeyPressed(Key::End)) {
            edit.selectAll = false;
            edit.caretByte = value.size();
        }
    } else {
        edit.selectAll = false;
    }
    edit.wasFocused = interaction.focused;

    const bool showPlaceholder = value.empty() && !interaction.focused;
    const Style fieldDefaults = style()
        .minHeight(38)
        .padding(9, 12)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1.5f, var("border"))
        .color(showPlaceholder ? var("text-muted") : var("text"))
        .fontSize(15)
        .textWrap(false)
        .overflow(Hidden)
        .cursor(CursorKind::Text)
        .hover(style().borderColor(var("accent-hover")))
        .focus(style().borderColor(var("accent")).outline(2, rgba(74, 140, 255, 0.25f)))
        .disabled(style().opacity(0.45f));

    const NodeId fieldId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::TextInput,
        customStyle,
        id,
        fieldDefaults);
    LayoutNode& fieldNode = ctx->layout().node(fieldId);
    fieldNode.textContent = showPlaceholder ? std::string(placeholder) : value;
    assignNodeInteraction(fieldNode, interaction, enabled);

    if (interaction.focused) {
        const ComputedStyle preview = ctx->resolveStyle(fieldDefaults.mergedWith(customStyle));
        TextStyle measureStyle = preview.toTextStyle();
        measureStyle.wrap = false;
        const std::string_view prefix(value.data(), edit.caretByte);
        fieldNode.overlay = NodeVisualOverlay::Caret;
        fieldNode.caretOffsetX = ctx->measureText(prefix, measureStyle).x;
    }

    return changed;
}

void image(TextureId textureId, const Vec2& size, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("image");
    const Style defaults = style().width(size.x).height(size.y);
    const NodeId imgId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Image,
        customStyle,
        id,
        defaults);
    LayoutNode& imgNode = ctx->layout().node(imgId);
    imgNode.imageTexture = textureId;
    imgNode.intrinsicContentSize = size;
}

void separator(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("separator");
    const Style defaults = style()
        .height(1)
        .margin(4, 0)
        .background(var("border"));
    ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Separator,
        customStyle,
        id,
        defaults);
}

}
