#include "Widgets/Widgets.h"

#include "Core/Context.h"
#include "Text/Utf8.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace holo {
namespace {
constexpr uint8_t kAsciiControlLimit = 32u;
constexpr uint8_t kAsciiDeleteCode = 127u;
constexpr float kDisabledOpacity = 0.45f;
constexpr float kSliderValueEpsilon = 0.00001f;
constexpr float kSliderKeyboardStepRatio = 0.05f;
constexpr float kPercentMultiplier = 100.0f;
constexpr float kPillRadius = 999.0f;
constexpr float kSliderThumbHalfSize = 8.0f;
constexpr float kCaretScrollPadding = 8.0f;
constexpr uint64_t kSliderTrackKeySalt = 0x51DE8001ULL;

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
    size_t cursor = pos;
    (void)Utf8::decodeNext(textValue, cursor);
    return cursor;
}

std::string stripControlCharacters(std::string_view input) {
    std::string clean;
    clean.reserve(input.size());
    for (char ch : input) {
        const uint8_t code = static_cast<uint8_t>(ch);
        if (code >= kAsciiControlLimit && code != kAsciiDeleteCode) {
            clean.push_back(ch);
        }
    }
    return clean;
}

size_t findCaretByteAtX(
    Context& ctx,
    std::string_view textValue,
    const TextStyle& measureStyle,
    float localTargetX) {
    if (textValue.empty() || localTargetX <= 0.0f) {
        return 0;
    }
    size_t cursor = 0;
    size_t bestByte = 0;
    float prevWidth = 0.0f;
    while (cursor < textValue.size()) {
        (void)Utf8::decodeNext(textValue, cursor);
        const float nextWidth = ctx.measureText(textValue.substr(0, cursor), measureStyle).x;
        const float midPoint = (prevWidth + nextWidth) * 0.5f;
        if (localTargetX < midPoint) {
            return bestByte;
        }
        bestByte = cursor;
        prevWidth = nextWidth;
    }
    return textValue.size();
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
        .disabled(style().opacity(kDisabledOpacity));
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

    bool isActivated = interaction.clicked;
    if (enabled && interaction.focused) {
        if (ctx->input().wasKeyPressed(Key::Enter) || ctx->input().wasKeyPressed(Key::Space)) {
            isActivated = true;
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

    return isActivated;
}

bool checkbox(std::string_view label, bool& checked, const Style& customStyle, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);

    bool hasChanged = false;
    if (enabled) {
        const bool isKeyToggle = interaction.focused &&
            (ctx->input().wasKeyPressed(Key::Space) || ctx->input().wasKeyPressed(Key::Enter));
        if (interaction.clicked || isKeyToggle) {
            checked = !checked;
            hasChanged = true;
        }
    }

    const Style rowDefaults = style()
        .flex(Row)
        .align(Center)
        .gap(10)
        .cursor(Pointer)
        .disabled(style().opacity(kDisabledOpacity));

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

    return hasChanged;
}

bool toggle(std::string_view label, bool& value, const Style& customStyle, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);

    bool hasChanged = false;
    if (enabled) {
        const bool isKeyToggle = interaction.focused &&
            (ctx->input().wasKeyPressed(Key::Space) || ctx->input().wasKeyPressed(Key::Enter));
        if (interaction.clicked || isKeyToggle) {
            value = !value;
            hasChanged = true;
        }
    }

    const Style rowDefaults = style()
        .flex(Row)
        .align(Center)
        .justify(SpaceBetween)
        .gap(12)
        .cursor(Pointer)
        .disabled(style().opacity(kDisabledOpacity));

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
        .radius(kPillRadius)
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
        .radius(kPillRadius)
        .background("#ffffff")
        .shadow(0.0f, 1.0f, 3.0f, rgba(0, 0, 0, 0.35f));
    ctx->layout().addNode(trackId, WidgetType::Box, knobStyle);

    return hasChanged;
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
    const float rawSpan = safeMax - safeMin;
    const bool hasValidSpan = rawSpan > kSliderValueEpsilon;
    if (enabled) {
        value = std::clamp(value, safeMin, safeMax);
    }
    const float displayValue = std::clamp(value, safeMin, safeMax);

    const uint64_t containerId = ctx->nextWidgetId(label);
    const uint64_t trackKey = containerId ^ kSliderTrackKeySalt;
    WidgetInteraction interaction = ctx->interactWidget(trackKey, true, enabled);

    bool hasChanged = false;
    if (enabled && hasValidSpan && interaction.held && interaction.hasBounds &&
        interaction.previousBounds.width > 1.0f) {
        const float rel = (ctx->input().mousePosition().x - interaction.previousBounds.x) /
            interaction.previousBounds.width;
        const float nextVal = std::clamp(safeMin + std::clamp(rel, 0.0f, 1.0f) * rawSpan, safeMin, safeMax);
        if (std::fabs(nextVal - value) > kSliderValueEpsilon) {
            value = nextVal;
            hasChanged = true;
        }
    }

    if (enabled && hasValidSpan && interaction.focused) {
        const float step = rawSpan * kSliderKeyboardStepRatio;
        if (ctx->input().wasKeyPressed(Key::Left)) {
            const float nextVal = std::clamp(value - step, safeMin, safeMax);
            hasChanged = std::fabs(nextVal - value) > kSliderValueEpsilon;
            value = nextVal;
        } else if (ctx->input().wasKeyPressed(Key::Right)) {
            const float nextVal = std::clamp(value + step, safeMin, safeMax);
            hasChanged = std::fabs(nextVal - value) > kSliderValueEpsilon;
            value = nextVal;
        }
    }

    const float activeValue = enabled ? value : displayValue;
    const float ratio = hasValidSpan
        ? std::clamp((activeValue - safeMin) / rawSpan, 0.0f, 1.0f)
        : 0.0f;

    const Style wrapperDefaults = style()
        .flex(Column)
        .gap(6)
        .disabled(style().opacity(kDisabledOpacity));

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
        std::snprintf(valueBuf, sizeof(valueBuf), "%.2f", static_cast<double>(activeValue));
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
        .radius(kPillRadius)
        .background(var("surface-elevated"))
        .border(1, var("border"));
    ctx->layout().addNode(trackArea, WidgetType::Box, railStyle);

    const Style fillStyle = style()
        .position(Absolute)
        .left(0)
        .top(7)
        .width(percent(ratio * kPercentMultiplier))
        .height(6)
        .radius(kPillRadius)
        .background(var("accent"));
    ctx->layout().addNode(trackArea, WidgetType::Box, fillStyle);

    const Style thumbStyle = style()
        .position(Absolute)
        .left(calc(percent(ratio * kPercentMultiplier) - kSliderThumbHalfSize))
        .top(2)
        .width(16)
        .height(16)
        .radius(kPillRadius)
        .background("#ffffff")
        .border(2, var("accent"))
        .shadow(0.0f, 2.0f, 6.0f, rgba(0, 0, 0, 0.35f));
    ctx->layout().addNode(trackArea, WidgetType::Box, thumbStyle);

    return hasChanged;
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
        .disabled(style().opacity(kDisabledOpacity));

    const NodeId parentId = ctx->currentParentNode();
    const ComputedStyle* parentComputed = parentId != kInvalidNode
        ? &ctx->layout().node(parentId).computed
        : nullptr;
    const ComputedStyle preview = ctx->resolveStyle(
        fieldDefaults.mergedWith(customStyle),
        parentComputed,
        interaction.previousBounds.isEmpty()
            ? ctx->viewportSize()
            : Vec2(interaction.previousBounds.width, interaction.previousBounds.height));
    TextStyle measureStyle = preview.toTextStyle();
    measureStyle.wrap = false;

    if (interaction.pressed && interaction.hasBounds && !value.empty()) {
        const float contentLeft = interaction.previousBounds.x +
            preview.borderWidth + preview.padding.left;
        const float localClickX = ctx->input().mousePosition().x - contentLeft + edit.scrollX;
        edit.caretByte = findCaretByteAtX(*ctx, value, measureStyle, localClickX);
        edit.selectAll = false;
    } else if (interaction.pressed || (interaction.focused && !edit.wasFocused)) {
        edit.caretByte = value.size();
        edit.selectAll = false;
    }

    bool hasChanged = false;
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
                hasChanged = true;
            } else if (edit.caretByte > 0) {
                const size_t prev = stepUtf8Left(value, edit.caretByte);
                value.erase(prev, edit.caretByte - prev);
                edit.caretByte = prev;
                hasChanged = true;
            }
        }

        if (input.wasKeyPressed(Key::Delete)) {
            if (edit.selectAll && !value.empty()) {
                value.clear();
                edit.caretByte = 0;
                edit.selectAll = false;
                hasChanged = true;
            } else if (edit.caretByte < value.size()) {
                const size_t next = stepUtf8Right(value, edit.caretByte);
                value.erase(edit.caretByte, next - edit.caretByte);
                hasChanged = true;
            }
        }

        if (!input.isCtrlDown() || input.isAltDown()) {
            const std::string typed = stripControlCharacters(input.textInput());
            if (!typed.empty()) {
                if (edit.selectAll) {
                    value.clear();
                    edit.caretByte = 0;
                    edit.selectAll = false;
                }
                value.insert(edit.caretByte, typed);
                edit.caretByte += typed.size();
                hasChanged = true;
            }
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

    const bool finalShowPlaceholder = value.empty() && !interaction.focused;
    const NodeId fieldId = ctx->layout().addNode(
        parentId,
        WidgetType::TextInput,
        customStyle,
        id,
        fieldDefaults);
    LayoutNode& fieldNode = ctx->layout().node(fieldId);
    fieldNode.textContent = finalShowPlaceholder ? std::string(placeholder) : value;
    assignNodeInteraction(fieldNode, interaction, enabled);

    if (interaction.focused) {
        const std::string_view prefix(value.data(), edit.caretByte);
        const float caretX = ctx->measureText(prefix, measureStyle).x;
        if (interaction.hasBounds) {
            const float visibleContentW = std::max(
                1.0f,
                interaction.previousBounds.width -
                    (preview.borderWidth * 2.0f + preview.padding.horizontal()));
            if (caretX - edit.scrollX > visibleContentW - kCaretScrollPadding) {
                edit.scrollX = std::max(0.0f, caretX - (visibleContentW - kCaretScrollPadding));
            } else if (caretX < edit.scrollX) {
                edit.scrollX = caretX;
            }
            const float fullTextW = ctx->measureText(value, measureStyle).x;
            const float maxScrollX = std::max(0.0f, fullTextW - visibleContentW + kCaretScrollPadding);
            edit.scrollX = std::clamp(edit.scrollX, 0.0f, maxScrollX);
        } else {
            edit.scrollX = 0.0f;
        }
        fieldNode.overlay = NodeVisualOverlay::Caret;
        fieldNode.caretOffsetX = caretX;
        fieldNode.scrollOffset.x = edit.scrollX;
    } else {
        edit.scrollX = 0.0f;
    }

    return hasChanged;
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
