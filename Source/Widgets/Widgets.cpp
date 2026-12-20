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

std::string stripControlCharacters(std::string_view input, bool allowNewline = false) {
    std::string clean;
    clean.reserve(input.size());
    for (char ch : input) {
        const uint8_t code = static_cast<uint8_t>(ch);
        if ((code >= kAsciiControlLimit && code != kAsciiDeleteCode) ||
            (allowNewline && ch == '\n')) {
            clean.push_back(ch);
        }
    }
    return clean;
}

std::string buildMaskedText(std::string_view textValue, std::vector<size_t>* outByteOffsets = nullptr) {
    std::string masked;
    size_t cursor = 0;
    while (cursor < textValue.size()) {
        if (outByteOffsets != nullptr) {
            outByteOffsets->push_back(cursor);
        }
        (void)Utf8::decodeNext(textValue, cursor);
        masked.push_back('*');
    }
    if (outByteOffsets != nullptr) {
        outByteOffsets->push_back(textValue.size());
    }
    return masked;
}

size_t utf8CountBytesForMaskedOffset(std::string_view raw, size_t maskedPos) {
    size_t cursor = 0;
    size_t count = 0;
    while (cursor < raw.size() && count < maskedPos) {
        (void)Utf8::decodeNext(raw, cursor);
        count += 1;
    }
    return cursor;
}

size_t maskedOffsetForRawByte(std::string_view raw, size_t bytePos) {
    size_t cursor = 0;
    size_t count = 0;
    while (cursor < raw.size() && cursor < bytePos) {
        (void)Utf8::decodeNext(raw, cursor);
        count += 1;
    }
    return count;
}

void pushUndoSnapshot(TextEditState& edit, const std::string& snapshot) {
    constexpr size_t kMaxUndoDepth = 64;
    if (!edit.undoStack.empty() && edit.undoStack.back() == snapshot) {
        return;
    }
    if (edit.undoStack.size() >= kMaxUndoDepth) {
        edit.undoStack.erase(edit.undoStack.begin());
    }
    edit.undoStack.push_back(snapshot);
    edit.redoStack.clear();
}

void selectionBounds(const TextEditState& edit, const std::string& value, size_t& outStart, size_t& outEnd) {
    if (edit.selectAll) {
        outStart = 0;
        outEnd = value.size();
        return;
    }
    const size_t a = std::min(edit.selectionAnchorByte, value.size());
    const size_t b = std::min(edit.caretByte, value.size());
    outStart = std::min(a, b);
    outEnd = std::max(a, b);
}

size_t utf8CountCodepointsRange(std::string_view textValue, size_t startByte, size_t endByte) {
    size_t cursor = std::min(startByte, textValue.size());
    const size_t limit = std::min(endByte, textValue.size());
    size_t count = 0;
    while (cursor < limit) {
        (void)Utf8::decodeNext(textValue, cursor);
        count += 1;
    }
    return count;
}

size_t utf8AdvanceCodepointsInLine(
    std::string_view textValue,
    size_t lineStart,
    size_t lineEnd,
    size_t codepointCount) {
    size_t cursor = std::min(lineStart, textValue.size());
    const size_t limit = std::min(lineEnd, textValue.size());
    size_t count = 0;
    while (cursor < limit && count < codepointCount) {
        (void)Utf8::decodeNext(textValue, cursor);
        count += 1;
    }
    return std::min(cursor, limit);
}

void updateHorizontalTextScroll(
    Context& ctx,
    TextEditState& edit,
    const WidgetInteraction& interaction,
    const ComputedStyle& preview,
    const TextStyle& measureStyle,
    float caretX,
    std::string_view fullText) {
    if (interaction.hasBounds) {
        const float visibleContentW = std::max(
            1.0f,
            interaction.previousBounds.width -
                (preview.effectiveBorderLeft() + preview.effectiveBorderRight() + preview.padding.horizontal()));
        if (caretX - edit.scrollX > visibleContentW - kCaretScrollPadding) {
            edit.scrollX = std::max(0.0f, caretX - (visibleContentW - kCaretScrollPadding));
        } else if (caretX < edit.scrollX) {
            edit.scrollX = caretX;
        }
        const float fullTextW = ctx.measureText(fullText, measureStyle).x;
        const float maxScrollX = std::max(0.0f, fullTextW - visibleContentW + kCaretScrollPadding);
        edit.scrollX = std::clamp(edit.scrollX, 0.0f, maxScrollX);
    } else {
        edit.scrollX = 0.0f;
    }
}

bool eraseSelectedRange(TextEditState& edit, std::string& value) {
    size_t s = 0;
    size_t e = 0;
    selectionBounds(edit, value, s, e);
    if (e <= s) {
        return false;
    }
    value.erase(s, e - s);
    edit.caretByte = s;
    edit.selectionAnchorByte = s;
    edit.selectAll = false;
    return true;
}

size_t findCaretByteAtX(
    Context& ctx,
    std::string_view textValue,
    const TextStyle& measureStyle,
    float localTargetX) {
    return ctx.hitTestTextByte(textValue, measureStyle, localTargetX);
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
    node.flags.disabled = !(enabled && interaction.enabled);
    node.flags.checked = checked;
}

const Style& defaultWindowStyle() {
    static const Style cached = style()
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
    return cached;
}

const Style& defaultButtonStyle() {
    static const Style cached = style()
        .padding(10, 18)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .color(var("text"))
        .border(1, var("border"))
        .fontSize(15)
        .fontWeight(600)
        .align(Center)
        .justify(Center)
        .textAlign(Center)
        .textWrap(false)
        .cursor(Pointer)
        .transition(0.16f, EaseOut)
        .hover(style().background(var("accent-hover")).color("#ffffff").borderColor("transparent"))
        .active(style().background(var("accent")).color("#ffffff").scale(0.98f))
        .focusVisible(style().outline(2, var("accent")))
        .disabled(style().opacity(kDisabledOpacity));
    return cached;
}
}

void window(std::string_view title, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId(title);
    const NodeId panelId = ctx->layout().addNodeWithDefault(
        ctx->currentParentNode(),
        WidgetType::Window,
        customStyle,
        id,
        defaultWindowStyle());

    if (!title.empty()) {
        static const Style headerStyle = style()
            .fontSize(18)
            .fontWeight(700)
            .margin(0, 0, 4, 0);
        const NodeId titleNode = ctx->layout().addNodeWithDefault(
            panelId,
            WidgetType::Text,
            Style(),
            0,
            headerStyle);
        ctx->layout().node(titleNode).textContent.assign(title);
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
    static const Style defaults = style()
        .flex(Column)
        .gap(10)
        .overflow(Scroll)
        .scrollbarWidth(10.0f)
        .smoothScroll();
    const NodeId areaId = ctx->layout().addNodeWithDefault(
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
    const NodeId closingId = ctx->currentParentNode();
    if (closingId != kInvalidNode) {
        const LayoutNode& closingNode = ctx->layout().node(closingId);
        if (closingNode.stableKey != 0 &&
            (closingNode.widgetType == WidgetType::Box || closingNode.widgetType == WidgetType::ScrollArea)) {
            const Rect prevBounds = ctx->previousBoundsFor(closingNode.stableKey);
            const bool prevHovered = !prevBounds.isEmpty() &&
                prevBounds.contains(ctx->input().mousePosition()) &&
                ctx->isWidgetUnobstructedAtMouse(closingNode.stableKey);
            ctx->recordLastWidget(closingNode.stableKey, prevBounds, prevHovered);
        }
    }
    ctx->popContainerNode();
}

void text(std::string_view content, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId(content);
    const std::string_view visible = ctx->visibleLabel(content);
    const NodeId parentId = ctx->currentParentNode();
    const ComputedStyle* parentComputed = parentId != kInvalidNode
        ? &ctx->layout().node(parentId).computed
        : nullptr;
    const bool maybeSelectable =
        customStyle.hasExplicitUserSelect() ||
        (parentComputed != nullptr && parentComputed->rare->userSelectExplicit);

    if (!maybeSelectable) {
        const NodeId textId = ctx->layout().addNode(parentId, WidgetType::Text, customStyle, id);
        ctx->layout().node(textId).textContent.assign(visible);
        return;
    }

    const WidgetInteraction inter = ctx->interactWidget(id, true, true);
    const ComputedStyle preview = ctx->resolveStyle(
        customStyle,
        parentComputed,
        inter.previousBounds.isEmpty()
            ? ctx->viewportSize()
            : Vec2(inter.previousBounds.width, inter.previousBounds.height));
    const NodeId textId = ctx->layout().addNode(
        parentId,
        WidgetType::Text,
        customStyle.cursor(CursorKind::Text),
        id);
    LayoutNode& node = ctx->layout().node(textId);
    node.textContent.assign(visible);
    assignNodeInteraction(node, inter, true);
    if (!preview.rare->userSelect || visible.empty()) {
        return;
    }

    TextEditState& sel = ctx->textEditState(id);
    sel.caretByte = std::min(sel.caretByte, visible.size());
    sel.selectionAnchorByte = std::min(sel.selectionAnchorByte, visible.size());
    const TextStyle measureStyle = preview.toTextStyle();
    const float contentLeft = inter.previousBounds.x + preview.effectiveBorderLeft() + preview.padding.left;
    const float contentTop = inter.previousBounds.y + preview.effectiveBorderTop() + preview.padding.top;
    const float contentMaxWidth = std::max(
        0.0f,
        inter.previousBounds.width -
            preview.effectiveBorderLeft() -
            preview.effectiveBorderRight() -
            preview.padding.horizontal());
    const std::string strVal(visible);

    if (inter.pressed && inter.hasBounds) {
        const float localX = ctx->input().mousePosition().x - contentLeft;
        const float localY = ctx->input().mousePosition().y - contentTop;
        const TextLayoutResult hitLayout = TextLayout::build(
            ctx->fontAtlas(),
            strVal,
            measureStyle,
            contentMaxWidth);
        sel.caretByte = TextLayout::hitTestByteIndexInLayout(hitLayout, strVal, measureStyle, localX, localY);
        if (!ctx->input().isShiftDown()) {
            sel.selectionAnchorByte = sel.caretByte;
        }
        sel.selectAll = false;
    } else if (inter.held && inter.hasBounds) {
        const float localX = ctx->input().mousePosition().x - contentLeft;
        const float localY = ctx->input().mousePosition().y - contentTop;
        const TextLayoutResult hitLayout = TextLayout::build(
            ctx->fontAtlas(),
            strVal,
            measureStyle,
            contentMaxWidth);
        sel.caretByte = TextLayout::hitTestByteIndexInLayout(hitLayout, strVal, measureStyle, localX, localY);
        sel.selectAll = false;
    }

    if (inter.focused) {
        const InputView input = ctx->input();
        if (input.isCtrlDown() && input.wasKeyPressed(Key::A)) {
            sel.selectAll = true;
            sel.selectionAnchorByte = 0;
            sel.caretByte = strVal.size();
        }
        if (input.isCtrlDown() && input.wasKeyPressed(Key::C)) {
            size_t s = 0;
            size_t e = 0;
            selectionBounds(sel, strVal, s, e);
            if (e > s) {
                ctx->writeClipboard(std::string_view(strVal.data() + s, e - s));
            }
        }
        size_t s = 0;
        size_t e = 0;
        selectionBounds(sel, strVal, s, e);
        if (e > s) {
            node.hasTextSelection = true;
            node.hasByteSelection = true;
            node.selectionStartByte = s;
            node.selectionEndByte = e;
        }
    } else {
        sel.selectAll = false;
        sel.selectionAnchorByte = sel.caretByte;
    }
    sel.wasFocused = inter.focused;
}

void beginRichText(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->beginRichTextNode(customStyle);
    }
}

void textSpan(std::string_view utf8Text, const Style& spanStyle) {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->addRichTextSpan(utf8Text, spanStyle);
    }
}

bool textLink(std::string_view label, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    const uint64_t id = ctx->nextWidgetId(label);
    const std::string_view vis = ctx->visibleLabel(label);
    const WidgetInteraction inter = ctx->interactWidget(id, true, true);
    const Style linkStyle = style()
        .color(inter.hovered ? var("accent-hover") : var("accent"))
        .textDecoration(inter.hovered ? Underline : TextDecoration::None)
        .cursor(Pointer)
        .mergedWith(customStyle);

    if (ctx->isInsideRichText()) {
        ctx->addRichTextSpan(vis, linkStyle, id);
        return inter.clicked;
    }

    const NodeId btn = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        style()
            .padding(0)
            .background("transparent")
            .borderWidth(0.0f)
            .cursor(Pointer)
            .mergedWith(linkStyle),
        id);
    assignNodeInteraction(ctx->layout().node(btn), inter, true);
    ctx->pushContainerNode(btn, id);
    text(vis, linkStyle.pointerEvents(false));
    ctx->popContainerNode();
    return inter.clicked;
}

void endRichText() {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->endRichTextNode();
    }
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

    const NodeId btnId = ctx->layout().addNodeWithDefault(
        ctx->currentParentNode(),
        WidgetType::Button,
        customStyle,
        id,
        defaultButtonStyle());
    LayoutNode& btnNode = ctx->layout().node(btnId);
    btnNode.textContent.assign(ctx->visibleLabel(label));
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

    static const Style rowDefaults = style()
        .flex(Row)
        .align(Center)
        .gap(10)
        .cursor(Pointer)
        .disabled(style().opacity(kDisabledOpacity));

    const NodeId rowId = ctx->layout().addNodeWithDefault(
        ctx->currentParentNode(),
        WidgetType::Checkbox,
        customStyle,
        id,
        rowDefaults);
    assignNodeInteraction(ctx->layout().node(rowId), interaction, enabled, checked);

    static const Style indicatorOffStyle = style()
        .width(20)
        .height(20)
        .radius(6)
        .background(var("surface-elevated"))
        .border(1.5f, var("border"))
        .hover(style().borderColor(var("accent")))
        .focusVisible(style().outline(2, var("accent")));
    static const Style indicatorOnStyle = indicatorOffStyle
        .background(var("accent"))
        .borderColor(var("accent"));

    const NodeId boxNodeId = ctx->layout().addNodeWithDefault(
        rowId,
        WidgetType::Box,
        Style(),
        0,
        checked ? indicatorOnStyle : indicatorOffStyle);
    LayoutNode& boxNode = ctx->layout().node(boxNodeId);
    assignNodeInteraction(boxNode, interaction, enabled, checked);
    if (checked) {
        boxNode.overlay = NodeVisualOverlay::Checkmark;
    }

    if (!label.empty()) {
        static const Style labelStyle = style().fontSize(15);
        const NodeId labelId = ctx->layout().addNodeWithDefault(
            rowId,
            WidgetType::Text,
            Style(),
            0,
            labelStyle);
        ctx->layout().node(labelId).textContent.assign(label);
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

    static const Style rowDefaults = style()
        .flex(Row)
        .align(Center)
        .justify(SpaceBetween)
        .gap(12)
        .cursor(Pointer)
        .disabled(style().opacity(kDisabledOpacity));

    const NodeId rowId = ctx->layout().addNodeWithDefault(
        ctx->currentParentNode(),
        WidgetType::Toggle,
        customStyle,
        id,
        rowDefaults);
    assignNodeInteraction(ctx->layout().node(rowId), interaction, enabled, value);

    if (!label.empty()) {
        static const Style labelStyle = style().fontSize(15);
        const NodeId labelId = ctx->layout().addNodeWithDefault(
            rowId,
            WidgetType::Text,
            Style(),
            0,
            labelStyle);
        ctx->layout().node(labelId).textContent.assign(label);
    }

    static const Style trackOffStyle = style()
        .width(42)
        .height(24)
        .padding(3)
        .radius(kPillRadius)
        .flex(Row)
        .align(Center)
        .justify(Start)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .focusVisible(style().outline(2, var("accent")));
    static const Style trackOnStyle = trackOffStyle
        .justify(End)
        .background(var("accent"))
        .borderColor(var("accent"));

    const NodeId trackId = ctx->layout().addNodeWithDefault(
        rowId,
        WidgetType::Box,
        Style(),
        0,
        value ? trackOnStyle : trackOffStyle);
    assignNodeInteraction(ctx->layout().node(trackId), interaction, enabled, value);

    static const Style knobStyle = style()
        .width(16)
        .height(16)
        .radius(kPillRadius)
        .background("#ffffff")
        .shadow(0.0f, 1.0f, 3.0f, rgba(0, 0, 0, 0.35f));
    ctx->layout().addNodeWithDefault(trackId, WidgetType::Box, Style(), 0, knobStyle);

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
    if (enabled && ctx->consumeAccessibleAction(containerId, AccessibleAction::Focus)) {
        ctx->setFocusedWidget(trackKey, true);
    }
    WidgetInteraction interaction = ctx->interactWidget(trackKey, true, enabled);

    bool hasChanged = false;
    double a11yNumeric = 0.0;
    if (enabled && hasValidSpan &&
        ctx->consumeAccessibleAction(containerId, AccessibleAction::SetNumericValue, nullptr, &a11yNumeric)) {
        const float nextVal = std::clamp(static_cast<float>(a11yNumeric), safeMin, safeMax);
        if (std::fabs(nextVal - value) > kSliderValueEpsilon) {
            value = nextVal;
            hasChanged = true;
        }
    }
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

    static const Style wrapperDefaults = style()
        .flex(Column)
        .gap(6)
        .disabled(style().opacity(kDisabledOpacity));

    const NodeId wrapperNode = ctx->layout().addNodeWithDefault(
        ctx->currentParentNode(),
        WidgetType::Slider,
        customStyle,
        containerId,
        wrapperDefaults);
    LayoutNode& sliderNode = ctx->layout().node(wrapperNode);
    assignNodeInteraction(sliderNode, interaction, enabled);
    sliderNode.a11y.roleOverride = AccessibleRole::Slider;
    sliderNode.a11y.hasRangeValue = hasValidSpan;
    sliderNode.a11y.minValue = static_cast<double>(safeMin);
    sliderNode.a11y.maxValue = static_cast<double>(safeMax);
    sliderNode.a11y.numericValue = static_cast<double>(activeValue);
    char sliderValBuf[32]{};
    std::snprintf(sliderValBuf, sizeof(sliderValBuf), "%.2f", activeValue);
    sliderNode.a11y.value = sliderValBuf;

    if (!label.empty()) {
        static const Style headerRowStyle = style().flex(Row).justify(SpaceBetween).align(Center);
        static const Style titleStyle = style().fontSize(14);
        static const Style valStyle = style().fontSize(13).color(var("text-muted"));

        const NodeId headerRow = ctx->layout().addNodeWithDefault(
            wrapperNode,
            WidgetType::Box,
            Style(),
            0,
            headerRowStyle);
        const NodeId titleId = ctx->layout().addNodeWithDefault(
            headerRow,
            WidgetType::Text,
            Style(),
            0,
            titleStyle);
        ctx->layout().node(titleId).textContent.assign(label);

        char valueBuf[32];
        std::snprintf(valueBuf, sizeof(valueBuf), "%.2f", static_cast<double>(activeValue));
        const NodeId valId = ctx->layout().addNodeWithDefault(
            headerRow,
            WidgetType::Text,
            Style(),
            0,
            valStyle);
        ctx->layout().node(valId).textContent.assign(valueBuf);
    }

    static const Style trackAreaStyle = style()
        .height(20)
        .cursor(Pointer)
        .focusVisible(style().outline(2, var("accent")));
    const NodeId trackArea = ctx->layout().addNodeWithDefault(
        wrapperNode,
        WidgetType::Box,
        Style(),
        trackKey,
        trackAreaStyle);
    assignNodeInteraction(ctx->layout().node(trackArea), interaction, enabled);

    static const Style railStyle = style()
        .position(Absolute)
        .left(0)
        .right(0)
        .top(7)
        .height(6)
        .radius(kPillRadius)
        .background(var("surface-elevated"))
        .border(1, var("border"));
    ctx->layout().addNodeWithDefault(trackArea, WidgetType::Box, Style(), 0, railStyle);

    static const Style fillDefaults = style()
        .position(Absolute)
        .left(0)
        .top(7)
        .height(6)
        .radius(kPillRadius)
        .background(var("accent"));
    ctx->layout().addNodeWithDefault(
        trackArea,
        WidgetType::Box,
        style().width(percent(ratio * kPercentMultiplier)),
        0,
        fillDefaults);

    static const Style thumbDefaults = style()
        .position(Absolute)
        .top(2)
        .margin(0, 0, 0, -kSliderThumbHalfSize)
        .width(16)
        .height(16)
        .radius(kPillRadius)
        .background("#ffffff")
        .border(2, var("accent"))
        .shadow(0.0f, 2.0f, 6.0f, rgba(0, 0, 0, 0.35f));
    ctx->layout().addNodeWithDefault(
        trackArea,
        WidgetType::Box,
        style().left(percent(ratio * kPercentMultiplier)),
        0,
        thumbDefaults);

    return hasChanged;
}

bool editTextCommon(
    Context& ctx,
    const WidgetInteraction& interaction,
    TextEditState& edit,
    std::string& value,
    const TextStyle& measureStyle,
    float contentLeft,
    bool enabled,
    bool allowNewline,
    bool masked,
    bool allowSelect = true) {
    edit.caretByte = std::min(edit.caretByte, value.size());
    edit.selectionAnchorByte = std::min(edit.selectionAnchorByte, value.size());
    if (!allowSelect) {
        edit.selectionAnchorByte = edit.caretByte;
        edit.selectAll = false;
    }

    auto byteAtX = [&](float localX) -> size_t {
        if (!masked) {
            return findCaretByteAtX(ctx, value, measureStyle, localX);
        }
        const std::string stars = buildMaskedText(value);
        const size_t maskedIdx = findCaretByteAtX(ctx, stars, measureStyle, localX);
        return utf8CountBytesForMaskedOffset(value, maskedIdx);
    };

    if (!allowNewline && interaction.pressed && interaction.hasBounds && !value.empty()) {
        const float localClickX = ctx.input().mousePosition().x - contentLeft + edit.scrollX;
        edit.caretByte = byteAtX(localClickX);
        if (!allowSelect || !ctx.input().isShiftDown()) {
            edit.selectionAnchorByte = edit.caretByte;
        }
        edit.selectAll = false;
    } else if (!allowNewline && allowSelect && interaction.held && interaction.hasBounds && !value.empty()) {
        const float localDragX = ctx.input().mousePosition().x - contentLeft + edit.scrollX;
        edit.caretByte = byteAtX(localDragX);
        edit.selectAll = false;
    } else if ((!allowNewline && interaction.pressed) ||
        (!interaction.pressed && interaction.focused && !edit.wasFocused)) {
        edit.caretByte = value.size();
        edit.selectionAnchorByte = edit.caretByte;
        edit.selectAll = false;
    }

    bool hasChanged = false;
    if (enabled && interaction.focused) {
        ctx.markTextInputFocused();
        const InputView input = ctx.input();

        if (allowSelect && input.isCtrlDown() && input.wasKeyPressed(Key::A)) {
            edit.selectAll = !value.empty();
            edit.selectionAnchorByte = 0;
            edit.caretByte = value.size();
        }

        if (input.isCtrlDown() && input.wasKeyPressed(Key::C) && !masked) {
            size_t s = 0;
            size_t e = 0;
            selectionBounds(edit, value, s, e);
            if (e > s) {
                ctx.writeClipboard(std::string_view(value.data() + s, e - s));
            }
        }

        if (input.isCtrlDown() && input.wasKeyPressed(Key::X) && !masked) {
            size_t s = 0;
            size_t e = 0;
            selectionBounds(edit, value, s, e);
            if (e > s) {
                ctx.writeClipboard(std::string_view(value.data() + s, e - s));
                pushUndoSnapshot(edit, value);
                eraseSelectedRange(edit, value);
                hasChanged = true;
            }
        }

        if (input.isCtrlDown() && input.wasKeyPressed(Key::V)) {
            const std::string pasted = stripControlCharacters(ctx.readClipboard(), allowNewline);
            if (!pasted.empty()) {
                pushUndoSnapshot(edit, value);
                eraseSelectedRange(edit, value);
                value.insert(edit.caretByte, pasted);
                edit.caretByte += pasted.size();
                edit.selectionAnchorByte = edit.caretByte;
                hasChanged = true;
            }
        }

        if (input.isCtrlDown() && input.wasKeyPressed(Key::Z)) {
            if (input.isShiftDown()) {
                if (!edit.redoStack.empty()) {
                    edit.undoStack.push_back(value);
                    value = std::move(edit.redoStack.back());
                    edit.redoStack.pop_back();
                    edit.caretByte = value.size();
                    edit.selectionAnchorByte = edit.caretByte;
                    edit.selectAll = false;
                    hasChanged = true;
                }
            } else if (!edit.undoStack.empty()) {
                edit.redoStack.push_back(value);
                value = std::move(edit.undoStack.back());
                edit.undoStack.pop_back();
                edit.caretByte = value.size();
                edit.selectionAnchorByte = edit.caretByte;
                edit.selectAll = false;
                hasChanged = true;
            }
        }

        if (input.isCtrlDown() && input.wasKeyPressed(Key::Y)) {
            if (!edit.redoStack.empty()) {
                edit.undoStack.push_back(value);
                value = std::move(edit.redoStack.back());
                edit.redoStack.pop_back();
                edit.caretByte = value.size();
                edit.selectionAnchorByte = edit.caretByte;
                edit.selectAll = false;
                hasChanged = true;
            }
        }

        if (input.wasKeyPressed(Key::Backspace)) {
            size_t s = 0;
            size_t e = 0;
            selectionBounds(edit, value, s, e);
            if (e > s) {
                pushUndoSnapshot(edit, value);
                eraseSelectedRange(edit, value);
                hasChanged = true;
            } else if (edit.caretByte > 0) {
                pushUndoSnapshot(edit, value);
                const size_t prev = stepUtf8Left(value, edit.caretByte);
                value.erase(prev, edit.caretByte - prev);
                edit.caretByte = prev;
                edit.selectionAnchorByte = prev;
                hasChanged = true;
            }
        }

        if (input.wasKeyPressed(Key::Delete)) {
            size_t s = 0;
            size_t e = 0;
            selectionBounds(edit, value, s, e);
            if (e > s) {
                pushUndoSnapshot(edit, value);
                eraseSelectedRange(edit, value);
                hasChanged = true;
            } else if (edit.caretByte < value.size()) {
                pushUndoSnapshot(edit, value);
                const size_t next = stepUtf8Right(value, edit.caretByte);
                value.erase(edit.caretByte, next - edit.caretByte);
                hasChanged = true;
            }
        }

        if (allowNewline && input.wasKeyPressed(Key::Enter)) {
            pushUndoSnapshot(edit, value);
            eraseSelectedRange(edit, value);
            value.insert(edit.caretByte, "\n");
            edit.caretByte += 1;
            edit.selectionAnchorByte = edit.caretByte;
            hasChanged = true;
        }

        if (!input.isCtrlDown() || input.isAltDown()) {
            const std::string typed = stripControlCharacters(input.textInput(), allowNewline);
            if (!typed.empty()) {
                pushUndoSnapshot(edit, value);
                eraseSelectedRange(edit, value);
                value.insert(edit.caretByte, typed);
                edit.caretByte += typed.size();
                edit.selectionAnchorByte = edit.caretByte;
                hasChanged = true;
            }
        }

        if (input.wasKeyPressed(Key::Left)) {
            edit.selectAll = false;
            edit.caretByte = stepUtf8Left(value, edit.caretByte);
            if (!allowSelect || !input.isShiftDown()) {
                edit.selectionAnchorByte = edit.caretByte;
            }
        }
        if (input.wasKeyPressed(Key::Right)) {
            edit.selectAll = false;
            edit.caretByte = stepUtf8Right(value, edit.caretByte);
            if (!allowSelect || !input.isShiftDown()) {
                edit.selectionAnchorByte = edit.caretByte;
            }
        }
        if (input.wasKeyPressed(Key::Home)) {
            edit.selectAll = false;
            if (allowNewline && !input.isCtrlDown()) {
                const size_t prevNl = edit.caretByte > 0 ? value.rfind('\n', edit.caretByte - 1) : std::string::npos;
                edit.caretByte = prevNl == std::string::npos ? 0 : (prevNl + 1);
            } else {
                edit.caretByte = 0;
            }
            if (!allowSelect || !input.isShiftDown()) {
                edit.selectionAnchorByte = edit.caretByte;
            }
        }
        if (input.wasKeyPressed(Key::End)) {
            edit.selectAll = false;
            if (allowNewline && !input.isCtrlDown()) {
                const size_t nextNl = value.find('\n', edit.caretByte);
                edit.caretByte = nextNl == std::string::npos ? value.size() : nextNl;
            } else {
                edit.caretByte = value.size();
            }
            if (!allowSelect || !input.isShiftDown()) {
                edit.selectionAnchorByte = edit.caretByte;
            }
        }
        if (allowNewline && input.wasKeyPressed(Key::Up)) {
            edit.selectAll = false;
            const size_t curStart = edit.caretByte > 0
                ? (value.rfind('\n', edit.caretByte - 1) == std::string::npos
                    ? 0
                    : value.rfind('\n', edit.caretByte - 1) + 1)
                : 0;
            if (curStart > 0) {
                const size_t colCodepoints = utf8CountCodepointsRange(value, curStart, edit.caretByte);
                const size_t prevEnd = curStart - 1;
                const size_t prevStart = prevEnd > 0
                    ? (value.rfind('\n', prevEnd - 1) == std::string::npos
                        ? 0
                        : value.rfind('\n', prevEnd - 1) + 1)
                    : 0;
                edit.caretByte = utf8AdvanceCodepointsInLine(value, prevStart, prevEnd, colCodepoints);
            }
            if (!allowSelect || !input.isShiftDown()) {
                edit.selectionAnchorByte = edit.caretByte;
            }
        }
        if (allowNewline && input.wasKeyPressed(Key::Down)) {
            edit.selectAll = false;
            const size_t curStart = edit.caretByte > 0
                ? (value.rfind('\n', edit.caretByte - 1) == std::string::npos
                    ? 0
                    : value.rfind('\n', edit.caretByte - 1) + 1)
                : 0;
            const size_t curEnd = value.find('\n', edit.caretByte);
            if (curEnd != std::string::npos) {
                const size_t colCodepoints = utf8CountCodepointsRange(value, curStart, edit.caretByte);
                const size_t nextStart = curEnd + 1;
                const size_t nextEndRaw = value.find('\n', nextStart);
                const size_t nextEnd = nextEndRaw == std::string::npos ? value.size() : nextEndRaw;
                edit.caretByte = utf8AdvanceCodepointsInLine(value, nextStart, nextEnd, colCodepoints);
            }
            if (!allowSelect || !input.isShiftDown()) {
                edit.selectionAnchorByte = edit.caretByte;
            }
        }
    } else {
        edit.selectAll = false;
        edit.selectionAnchorByte = edit.caretByte;
    }
    if (!allowSelect) {
        edit.selectAll = false;
        edit.selectionAnchorByte = edit.caretByte;
    }
    edit.wasFocused = interaction.focused;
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

    const float contentLeft = interaction.previousBounds.x + preview.effectiveBorderLeft() + preview.padding.left;
    bool hasChanged = editTextCommon(
        *ctx,
        interaction,
        edit,
        value,
        measureStyle,
        contentLeft,
        enabled,
        false,
        false,
        preview.rare->userSelect);
    std::string a11yText;
    if (enabled && ctx->consumeAccessibleAction(id, AccessibleAction::SetValue, &a11yText)) {
        if (value != a11yText) {
            value = a11yText;
            edit.caretByte = value.size();
            edit.selectionAnchorByte = edit.caretByte;
            edit.selectAll = false;
            hasChanged = true;
        }
    }

    const std::string_view imeText = interaction.focused ? ctx->input().compositionText() : std::string_view();
    std::string renderedText = showPlaceholder ? std::string(ctx->visibleLabel(placeholder)) : value;
    if (!imeText.empty()) {
        const size_t insertByte = std::min(edit.caretByte, value.size());
        renderedText = value;
        renderedText.insert(insertByte, imeText);
    }
    const bool finalShow = renderedText.empty() && !interaction.focused;
    const NodeId fieldId = ctx->layout().addNode(
        parentId,
        WidgetType::TextInput,
        customStyle,
        id,
        fieldDefaults);
    LayoutNode& fieldNode = ctx->layout().node(fieldId);
    fieldNode.textContent = finalShow ? std::string(ctx->visibleLabel(placeholder)) : renderedText;
    assignNodeInteraction(fieldNode, interaction, enabled);
    fieldNode.a11y.value = value;

    if (interaction.focused) {
        const size_t safeCaret = std::min(edit.caretByte, value.size());
        float caretX = ctx->caretOffsetForByte(value, measureStyle, safeCaret);
        if (!imeText.empty()) {
            const int compCur = ctx->input().compositionCursorOffset();
            const size_t compByte = compCur < 0
                ? imeText.size()
                : std::min(static_cast<size_t>(compCur), imeText.size());
            fieldNode.hasImeComposition = true;
            fieldNode.imeStartX = caretX;
            fieldNode.imeEndX = caretX + ctx->measureText(imeText, measureStyle).x;
            caretX += ctx->measureText(imeText.substr(0, compByte), measureStyle).x;
        }
        updateHorizontalTextScroll(*ctx, edit, interaction, preview, measureStyle, caretX, renderedText);
        size_t selStart = 0;
        size_t selEnd = 0;
        selectionBounds(edit, value, selStart, selEnd);
        if (imeText.empty() && selEnd > selStart) {
            fieldNode.hasTextSelection = true;
            fieldNode.textSelectionSpans = ctx->selectionSpansForBytes(value, measureStyle, selStart, selEnd);
            if (!fieldNode.textSelectionSpans.empty()) {
                fieldNode.selectionStartX = fieldNode.textSelectionSpans.front().first;
                fieldNode.selectionEndX = fieldNode.textSelectionSpans.back().second;
            }
        }
        fieldNode.overlay = NodeVisualOverlay::Caret;
        fieldNode.caretOffsetX = caretX;
        fieldNode.scrollOffset.x = edit.scrollX;
        if (interaction.hasBounds) {
            const float caretAbsX = interaction.previousBounds.x +
                preview.effectiveBorderLeft() +
                preview.padding.left +
                caretX -
                edit.scrollX;
            const float caretAbsY = interaction.previousBounds.y +
                preview.effectiveBorderTop() +
                preview.padding.top;
            const float lineH = std::max(14.0f, preview.fontSize * 1.25f);
            ctx->setImeCursorRect(Rect(caretAbsX, caretAbsY, 2.0f, lineH));
        }
    } else {
        edit.scrollX = 0.0f;
    }

    return hasChanged;
}

bool passwordInput(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(placeholder);
    const uint64_t toggleId = id ^ 0x50415353ULL;
    const WidgetInteraction eyeInteract = ctx->interactWidget(toggleId, false, enabled);
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);
    TextEditState& edit = ctx->textEditState(id);
    if (eyeInteract.clicked && enabled) {
        edit.revealPassword = !edit.revealPassword;
    }
    const bool reveal = edit.revealPassword;

    const bool showPlaceholder = value.empty() && !interaction.focused;
    const Style fieldDefaults = style()
        .minHeight(38)
        .padding(9, 36, 9, 12)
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

    const float contentLeft = interaction.previousBounds.x + preview.effectiveBorderLeft() + preview.padding.left;
    bool hasChanged = editTextCommon(
        *ctx,
        interaction,
        edit,
        value,
        measureStyle,
        contentLeft,
        enabled,
        false,
        !reveal,
        preview.rare->userSelect);
    std::string a11yPwd;
    if (enabled && ctx->consumeAccessibleAction(id, AccessibleAction::SetValue, &a11yPwd)) {
        if (value != a11yPwd) {
            value = a11yPwd;
            edit.caretByte = value.size();
            edit.selectionAnchorByte = edit.caretByte;
            edit.selectAll = false;
            hasChanged = true;
        }
    }

    const std::string displayString = reveal ? value : buildMaskedText(value);
    const bool finalShowPlaceholder = value.empty() && !interaction.focused;
    const NodeId fieldId = ctx->layout().addNode(
        parentId,
        WidgetType::TextInput,
        customStyle,
        id,
        fieldDefaults);
    LayoutNode& fieldNode = ctx->layout().node(fieldId);
    fieldNode.textContent = finalShowPlaceholder ? std::string(ctx->visibleLabel(placeholder)) : displayString;
    assignNodeInteraction(fieldNode, interaction, enabled);
    fieldNode.a11y.isPassword = !reveal;
    if (reveal) {
        fieldNode.a11y.value = value;
    }

    if (interaction.focused) {
        const size_t prefixLen = reveal ? edit.caretByte : maskedOffsetForRawByte(value, edit.caretByte);
        const std::string_view prefix(displayString.data(), std::min(prefixLen, displayString.size()));
        const float caretX = ctx->measureText(prefix, measureStyle).x;
        updateHorizontalTextScroll(*ctx, edit, interaction, preview, measureStyle, caretX, displayString);
        size_t selStart = 0;
        size_t selEnd = 0;
        selectionBounds(edit, value, selStart, selEnd);
        if (selEnd > selStart) {
            const size_t visStart = reveal ? selStart : maskedOffsetForRawByte(value, selStart);
            const size_t visEnd = reveal ? selEnd : maskedOffsetForRawByte(value, selEnd);
            fieldNode.hasTextSelection = true;
            fieldNode.selectionStartX = ctx->measureText(
                std::string_view(displayString.data(), std::min(visStart, displayString.size())),
                measureStyle).x;
            fieldNode.selectionEndX = ctx->measureText(
                std::string_view(displayString.data(), std::min(visEnd, displayString.size())),
                measureStyle).x;
        }
        fieldNode.overlay = NodeVisualOverlay::Caret;
        fieldNode.caretOffsetX = caretX;
        fieldNode.scrollOffset.x = edit.scrollX;
        if (interaction.hasBounds) {
            const float caretAbsX = interaction.previousBounds.x +
                preview.effectiveBorderLeft() +
                preview.padding.left +
                caretX -
                edit.scrollX;
            const float caretAbsY = interaction.previousBounds.y +
                preview.effectiveBorderTop() +
                preview.padding.top;
            const float lineH = std::max(14.0f, preview.fontSize * 1.25f);
            ctx->setImeCursorRect(Rect(caretAbsX, caretAbsY, 2.0f, lineH));
        }
    } else {
        edit.scrollX = 0.0f;
    }

    const NodeId eyeBtn = ctx->layout().addNode(
        fieldId,
        WidgetType::Button,
        style()
            .position(Absolute)
            .right(6)
            .top(6)
            .width(24)
            .height(24)
            .padding(4)
            .radius(6)
            .cursor(Pointer)
            .color(var("text-muted"))
            .hover(style().background(rgba(255, 255, 255, 0.08f)).color(var("text"))),
        toggleId);
    LayoutNode& eyeNode = ctx->layout().node(eyeBtn);
    eyeNode.overlay = NodeVisualOverlay::Icon;
    eyeNode.iconKind = edit.revealPassword ? IconKind::EyeOff : IconKind::Eye;
    assignNodeInteraction(eyeNode, eyeInteract, enabled);

    return hasChanged;
}

bool textArea(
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

    const bool showPlaceholder = value.empty() && !interaction.focused;
    const Style areaDefaults = style()
        .minHeight(96)
        .padding(10, 12)
        .radius(var("radius"))
        .background(var("surface-elevated"))
        .border(1.5f, var("border"))
        .color(showPlaceholder ? var("text-muted") : var("text"))
        .fontSize(15)
        .whiteSpace(WhiteSpace::PreWrap)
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
        areaDefaults.mergedWith(customStyle),
        parentComputed,
        interaction.previousBounds.isEmpty()
            ? ctx->viewportSize()
            : Vec2(interaction.previousBounds.width, interaction.previousBounds.height));
    TextStyle measureStyle = preview.toTextStyle();
    measureStyle.wrap = false;

    const float contentLeft = interaction.previousBounds.x + preview.effectiveBorderLeft() + preview.padding.left;
    const float contentTop = interaction.previousBounds.y + preview.effectiveBorderTop() + preview.padding.top;
    const float lineHeight = std::max(14.0f, measureStyle.fontSize * measureStyle.lineHeightMultiplier * 1.18f);

    if (enabled && interaction.hasBounds && !value.empty() &&
        (interaction.pressed || interaction.held)) {
        const float relY = std::max(0.0f, ctx->input().mousePosition().y - contentTop + edit.scrollY);
        const float relX = ctx->input().mousePosition().x - contentLeft;
        const size_t targetLine = static_cast<size_t>(relY / lineHeight);
        size_t lineStart = 0;
        size_t lineIdx = 0;
        while (lineIdx < targetLine) {
            const size_t nl = value.find('\n', lineStart);
            if (nl == std::string::npos) {
                break;
            }
            lineStart = nl + 1;
            lineIdx += 1;
        }
        const size_t nlEnd = value.find('\n', lineStart);
        const size_t lineEnd = nlEnd == std::string::npos ? value.size() : nlEnd;
        const std::string lineStr = value.substr(lineStart, lineEnd - lineStart);
        const size_t localByte = findCaretByteAtX(*ctx, lineStr, measureStyle, relX);
        edit.caretByte = lineStart + localByte;
        if (interaction.pressed && !ctx->input().isShiftDown()) {
            edit.selectionAnchorByte = edit.caretByte;
        }
        edit.selectAll = false;
    }

    bool hasChanged = editTextCommon(
        *ctx,
        interaction,
        edit,
        value,
        measureStyle,
        contentLeft,
        enabled,
        true,
        false,
        preview.rare->userSelect);
    std::string a11yAreaText;
    if (enabled && ctx->consumeAccessibleAction(id, AccessibleAction::SetValue, &a11yAreaText)) {
        if (value != a11yAreaText) {
            value = a11yAreaText;
            edit.caretByte = value.size();
            edit.selectionAnchorByte = edit.caretByte;
            edit.selectAll = false;
            hasChanged = true;
        }
    }

    const bool finalShowPlaceholder = value.empty() && !interaction.focused;
    const NodeId fieldId = ctx->layout().addNode(
        parentId,
        WidgetType::TextInput,
        customStyle,
        id,
        areaDefaults);
    LayoutNode& fieldNode = ctx->layout().node(fieldId);
    fieldNode.textContent = finalShowPlaceholder ? std::string(ctx->visibleLabel(placeholder)) : value;
    assignNodeInteraction(fieldNode, interaction, enabled);
    fieldNode.a11y.multiLine = true;
    fieldNode.a11y.value = value;

    if (interaction.focused) {
        size_t lineIdx = 0;
        size_t lineStart = 0;
        for (size_t i = 0; i < edit.caretByte && i < value.size(); i++) {
            if (value[i] == '\n') {
                lineIdx += 1;
                lineStart = i + 1;
            }
        }
        const size_t lineCountTotal = static_cast<size_t>(std::count(value.begin(), value.end(), '\n')) + 1u;
        const size_t lineEndPos = value.find('\n', lineStart);
        const size_t lineLen = lineEndPos == std::string::npos
            ? (value.size() - lineStart)
            : (lineEndPos - lineStart);
        const std::string_view curLine(value.data() + lineStart, lineLen);
        const float caretX = ctx->caretOffsetForByte(curLine, measureStyle, edit.caretByte - lineStart);
        const float caretY = static_cast<float>(lineIdx) * lineHeight;
        if (interaction.hasBounds) {
            const float visibleH = std::max(
                lineHeight,
                interaction.previousBounds.height -
                    (preview.effectiveBorderTop() + preview.effectiveBorderBottom() + preview.padding.vertical()));
            if (caretY + lineHeight - edit.scrollY > visibleH) {
                edit.scrollY = caretY + lineHeight - visibleH;
            } else if (caretY < edit.scrollY) {
                edit.scrollY = caretY;
            }
            const float maxScrollY = std::max(0.0f, static_cast<float>(lineCountTotal) * lineHeight - visibleH);
            edit.scrollY = std::clamp(edit.scrollY, 0.0f, maxScrollY);
        } else {
            edit.scrollY = 0.0f;
        }
        fieldNode.overlay = NodeVisualOverlay::Caret;
        fieldNode.caretOffsetX = caretX;
        fieldNode.caretOffsetY = caretY;
        fieldNode.hasExplicitCaretY = true;
        fieldNode.scrollOffset.y = edit.scrollY;
    } else {
        edit.scrollY = 0.0f;
    }
    return hasChanged;
}

void beginField(std::string_view label, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    box(style().flex(Column).gap(6).mergedWith(customStyle));
    if (!label.empty()) {
        text(label, style().fontSize(13).fontWeight(600).color(var("text-muted")));
    }
}

void endField(std::string_view errorText, std::string_view helperText) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    if (!errorText.empty()) {
        text(errorText, style().fontSize(12).color(var("danger")));
    } else if (!helperText.empty()) {
        text(helperText, style().fontSize(12).color(var("text-muted")));
    }
    end();
}

void virtualList(
    std::string_view id,
    size_t itemCount,
    float itemHeight,
    const std::function<void(size_t index)>& renderItem,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const float safeItemH = std::max(1.0f, itemHeight);
    ctx->pushId(id);
    const uint64_t key = ctx->peekWidgetId("scroll");
    const Vec2 scroll = ctx->scrollOffsetFor(key);
    const Rect prevBounds = ctx->previousBoundsFor(key);
    const float viewH = prevBounds.height > 0.0f ? prevBounds.height : 320.0f;

    const size_t firstVisible = itemCount > 0
        ? std::min(itemCount - 1, static_cast<size_t>(std::max(0.0f, std::floor(scroll.y / safeItemH))))
        : 0;
    const size_t visibleSpan = static_cast<size_t>(std::ceil(viewH / safeItemH)) + 2;
    const size_t endVisible = itemCount > 0
        ? std::min(itemCount, firstVisible + visibleSpan)
        : 0;

    const float topSpacerH = static_cast<float>(firstVisible) * safeItemH;
    const float bottomSpacerH = static_cast<float>(itemCount - endVisible) * safeItemH;

    scrollArea(style().gap(0).mergedWith(customStyle));
    if (topSpacerH > 0.0f) {
        box(style().height(topSpacerH).shrink(0.0f));
        end();
    }
    if (renderItem) {
        for (size_t i = firstVisible; i < endVisible; i++) {
            ctx->pushId(static_cast<uint64_t>(i));
            renderItem(i);
            ctx->popId();
        }
    }
    if (bottomSpacerH > 0.0f) {
        box(style().height(bottomSpacerH).shrink(0.0f));
        end();
    }
    end();
    ctx->popId();
}

void beginTable(
    std::string_view id,
    std::span<const TableColumn> columns,
    TableState& state,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    if (state.columnWidths.size() != columns.size()) {
        state.columnWidths.resize(columns.size());
        for (size_t i = 0; i < columns.size(); i++) {
            state.columnWidths[i] = std::max(40.0f, columns[i].width);
        }
    }

    ctx->pushId(id);
    const Style wrapperDefaults = style()
        .flex(Column)
        .gap(0)
        .overflow(Scroll)
        .scrollbarWidth(6.0f)
        .border(1, var("border"))
        .radius(var("radius"))
        .background(var("surface"));
    scrollArea(wrapperDefaults.mergedWith(customStyle));

    box(style()
        .flex(Row)
        .sticky()
        .top(0)
        .zIndex(2)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .align(Center));
    for (size_t c = 0; c < columns.size(); c++) {
        ctx->pushId(static_cast<uint64_t>(c));
        const float colW = state.columnWidths[c];
        const Style cellStyle = style()
            .width(colW)
            .flex(Row)
            .justify(SpaceBetween)
            .align(Center);
        const NodeId cellNode = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Box,
            cellStyle);
        ctx->pushContainerNode(cellNode, ctx->nextWidgetId("hdrCell"));

        const uint64_t hdrId = ctx->nextWidgetId(columns[c].title);
        const WidgetInteraction hdrInt = ctx->interactWidget(
            hdrId,
            columns[c].sortable,
            columns[c].sortable);
        if (columns[c].sortable && hdrInt.clicked) {
            if (state.sortColumn == static_cast<int>(c)) {
                state.sortAscending = !state.sortAscending;
            } else {
                state.sortColumn = static_cast<int>(c);
                state.sortAscending = true;
            }
        }
        const Style titleBtnStyle = style()
            .grow(1.0f)
            .padding(8, 10)
            .flex(Row)
            .justify(SpaceBetween)
            .align(Center)
            .cursor(columns[c].sortable ? Pointer : CursorKind::Default);
        const NodeId hdrNode = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Box,
            titleBtnStyle,
            hdrId);
        assignNodeInteraction(ctx->layout().node(hdrNode), hdrInt, columns[c].sortable);
        ctx->pushContainerNode(hdrNode, hdrId);
        text(columns[c].title, style().fontSize(13).fontWeight(600).pointerEvents(false));
        if (columns[c].sortable && state.sortColumn == static_cast<int>(c)) {
            icon(
                state.sortAscending ? IconKind::SortAsc : IconKind::SortDesc,
                14.0f,
                style().color(var("accent")).pointerEvents(false));
        }
        ctx->popContainerNode();

        if (columns[c].resizable) {
            const uint64_t resId = ctx->nextWidgetId("colResize");
            const WidgetInteraction resInt = ctx->interactWidget(resId, false, true);
            if (resInt.pressed) {
                state.resizingColumn = static_cast<int>(c);
                state.resizeStartX = ctx->input().mousePosition().x;
                state.resizeStartWidth = state.columnWidths[c];
            }
            if (state.resizingColumn == static_cast<int>(c)) {
                if (ctx->input().isMouseDown()) {
                    const float dx = ctx->input().mousePosition().x - state.resizeStartX;
                    state.columnWidths[c] = std::max(48.0f, state.resizeStartWidth + dx);
                } else {
                    state.resizingColumn = -1;
                }
            }
            const NodeId handleId = ctx->layout().addNode(
                ctx->currentParentNode(),
                WidgetType::Box,
                style().width(6).height(18).background(var("border")).cursor(CursorKind::Grab),
                resId);
            assignNodeInteraction(ctx->layout().node(handleId), resInt, true);
        }
        ctx->popContainerNode();
        ctx->popId();
    }
    end();
}

void beginTableRow(const Style& customStyle) {
    box(style()
        .flex(Row)
        .align(Center)
        .hover(style().background(rgba(255, 255, 255, 0.04f)))
        .mergedWith(customStyle));
}

void tableCell(std::string_view content, float width, const Style& customStyle) {
    Style base = style().padding(8, 10);
    if (width > 0.0f) {
        base = base.width(width);
    }
    box(base.mergedWith(customStyle));
    text(content, style().fontSize(14));
    end();
}

void beginTableCell(float width, const Style& customStyle) {
    Style base = style().padding(8, 10).flex(Row).align(Center).gap(6);
    if (width > 0.0f) {
        base = base.width(width);
    }
    box(base.mergedWith(customStyle));
}

void endTableCell() {
    end();
}

void endTableRow() {
    end();
}

void endTable() {
    Context* ctx = currentContext();
    end();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->popId();
    }
}

bool TableState::isRowSelected(size_t row) const {
    return std::find(selectedRows.begin(), selectedRows.end(), row) != selectedRows.end();
}

void TableState::selectRow(size_t row, bool multiSelect, bool rangeSelect) {
    if (rangeSelect && selectionAnchorRow >= 0) {
        if (!multiSelect) {
            selectedRows.clear();
        }
        const size_t lo = std::min(static_cast<size_t>(selectionAnchorRow), row);
        const size_t hi = std::max(static_cast<size_t>(selectionAnchorRow), row);
        for (size_t r = lo; r <= hi; r++) {
            if (!isRowSelected(r)) {
                selectedRows.push_back(r);
            }
        }
        focusedRow = static_cast<int>(row);
        return;
    }
    if (!multiSelect) {
        selectedRows.clear();
    }
    const auto it = std::find(selectedRows.begin(), selectedRows.end(), row);
    if (multiSelect && it != selectedRows.end()) {
        selectedRows.erase(it);
    } else if (it == selectedRows.end()) {
        selectedRows.push_back(row);
    }
    selectionAnchorRow = static_cast<int>(row);
    focusedRow = static_cast<int>(row);
}

void virtualTable(
    std::string_view id,
    std::span<const TableColumn> columns,
    TableState& state,
    size_t rowCount,
    float rowHeight,
    const std::function<void(size_t rowIndex, bool selected)>& renderRowCells,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    beginTable(id, columns, state, customStyle);
    const NodeId scrollNode = ctx->currentParentNode();
    const uint64_t scrollKey = scrollNode != kInvalidNode
        ? ctx->layout().node(scrollNode).stableKey
        : 0;
    const Vec2 scroll = ctx->scrollOffsetFor(scrollKey);
    const Rect prevBounds = ctx->previousBoundsFor(scrollKey);
    const float viewH = prevBounds.height > 40.0f ? prevBounds.height - 34.0f : 280.0f;
    const float safeRowH = std::max(20.0f, rowHeight);

    const size_t firstVisible = rowCount > 0
        ? std::min(rowCount - 1, static_cast<size_t>(std::max(0.0f, std::floor(scroll.y / safeRowH))))
        : 0;
    const size_t visibleSpan = static_cast<size_t>(std::ceil(viewH / safeRowH)) + 2;
    const size_t endVisible = rowCount > 0
        ? std::min(rowCount, firstVisible + visibleSpan)
        : 0;

    PopupRuntimeState& tableFocusState = ctx->popupState(scrollKey);
    const bool tableFocused = ctx->focusedWidget() != 0 &&
        tableFocusState.activeChildId == ctx->focusedWidget();
    if (tableFocused && rowCount > 0 && state.focusedRow >= 0) {
        int nextRow = state.focusedRow;
        if (ctx->input().wasKeyPressed(Key::Down)) {
            nextRow = std::min(static_cast<int>(rowCount) - 1, nextRow + 1);
        } else if (ctx->input().wasKeyPressed(Key::Up)) {
            nextRow = std::max(0, nextRow - 1);
        } else if (ctx->input().wasKeyPressed(Key::End)) {
            nextRow = static_cast<int>(rowCount) - 1;
        } else if (ctx->input().wasKeyPressed(Key::Home)) {
            nextRow = 0;
        }
        if (nextRow != state.focusedRow) {
            state.selectRow(
                static_cast<size_t>(nextRow),
                ctx->input().isCtrlDown(),
                ctx->input().isShiftDown());
        }
    }

    const float topSpacerH = static_cast<float>(firstVisible) * safeRowH;
    const float bottomSpacerH = static_cast<float>(rowCount - endVisible) * safeRowH;

    if (topSpacerH > 0.0f) {
        box(style().width(percent(100)).height(topSpacerH).shrink(0.0f));
        end();
    }

    bool anyRowFocused = false;
    for (size_t i = firstVisible; i < endVisible; i++) {
        ctx->pushId(static_cast<uint64_t>(i));
        const uint64_t rowId = ctx->nextWidgetId("##vtRow");
        const WidgetInteraction rowInt = ctx->interactWidget(rowId, true, true);
        if (rowInt.focused) {
            tableFocusState.activeChildId = rowId;
            anyRowFocused = true;
        }
        if (rowInt.clicked) {
            state.selectRow(i, ctx->input().isCtrlDown(), ctx->input().isShiftDown());
        }
        const bool selected = state.isRowSelected(i);
        const Style rowStyle = style()
            .height(safeRowH)
            .shrink(0.0f)
            .flex(Row)
            .align(Center)
            .cursor(Pointer)
            .background(selected ? var("accent-muted") : ColorSpec("transparent"))
            .hover(style().background(selected
                ? ColorSpec(var("accent-muted"))
                : ColorSpec(rgba(255, 255, 255, 0.04f))));
        const NodeId rowNode = ctx->layout().addNode(
            ctx->currentParentNode(),
            WidgetType::Box,
            rowStyle,
            rowId);
        assignNodeInteraction(ctx->layout().node(rowNode), rowInt, true, selected);
        ctx->pushContainerNode(rowNode, rowId);
        if (renderRowCells) {
            renderRowCells(i, selected);
        }
        ctx->popContainerNode();
        ctx->popId();
    }
    if (!anyRowFocused && ctx->focusedWidget() != tableFocusState.activeChildId) {
        tableFocusState.activeChildId = 0;
    }

    if (bottomSpacerH > 0.0f) {
        box(style().width(percent(100)).height(bottomSpacerH).shrink(0.0f));
        end();
    }
    endTable();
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

void image(std::string_view filePath, const Vec2& size, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const CachedImageTexture tex = ctx->loadImageTexture(filePath);
    const Vec2 resolvedSize(
        size.x > 0.0f ? size.x : tex.size.x,
        size.y > 0.0f ? size.y : tex.size.y);
    image(tex.textureId, resolvedSize, customStyle);
}

CachedImageTexture loadImage(std::string_view filePath) {
    Context* ctx = currentContext();
    return ctx != nullptr ? ctx->loadImageTexture(filePath) : CachedImageTexture{};
}

CachedImageTexture loadImageFromMemory(
    std::string_view cacheKey,
    std::span<const uint8_t> encodedBytes) {
    Context* ctx = currentContext();
    return ctx != nullptr
        ? ctx->loadImageTextureFromMemory(cacheKey, encodedBytes)
        : CachedImageTexture{};
}

void separator(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("separator");
    static const Style defaults = style()
        .height(1)
        .margin(4, 0)
        .background(var("border"));
    ctx->layout().addNodeWithDefault(
        ctx->currentParentNode(),
        WidgetType::Separator,
        customStyle,
        id,
        defaults);
}

void skeleton(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("skeleton");
    const Keyframes shimmerAnim = keyframes()
        .at(0.0f, style().opacity(0.45f))
        .at(0.5f, style().opacity(0.95f))
        .at(1.0f, style().opacity(0.45f));
    const Color baseColor = ColorSpec(var("surface-elevated")).resolve(
        ctx->theme(),
        &ctx->styleStore(),
        Color::fromHex("#252a34"));
    const Color highlightColor = ColorSpec(var("border")).resolve(
        ctx->theme(),
        &ctx->styleStore(),
        Color::fromHex("#363d4a"));
    const Style defaults = style()
        .height(16)
        .radius(8)
        .background(linearGradient(90.0f, baseColor, highlightColor, baseColor))
        .animation(shimmerAnim, 1.4f, Infinite, EaseInOut);
    ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        defaults);
}

void icon(IconKind kind, float size, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("icon");
    const Style defaults = style().width(size).height(size).shrink(0.0f);
    const NodeId iconNodeId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        defaults);
    LayoutNode& node = ctx->layout().node(iconNodeId);
    node.overlay = NodeVisualOverlay::Icon;
    node.iconKind = kind;
}

void svgIcon(
    std::string_view svgPathData,
    float size,
    bool filled,
    const Style& customStyle,
    float viewBoxSize) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("svgIcon");
    const Style defaults = style().width(size).height(size).shrink(0.0f);
    const NodeId iconNodeId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        defaults);
    LayoutNode& node = ctx->layout().node(iconNodeId);
    node.overlay = NodeVisualOverlay::Icon;
    node.svgPath = std::string(svgPathData);
    node.svgFilled = filled;
    node.svgViewBox = viewBoxSize;
}

void svgImage(
    std::string_view filePath,
    const Vec2& size,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    const uint64_t docKey = ctx->loadSvgDocument(filePath);
    const SvgDocumentData* doc = ctx->findSvgDocument(docKey);
    const float w = size.x > 0.0f ? size.x : (doc != nullptr ? doc->viewBoxWidth : 24.0f);
    const float h = size.y > 0.0f ? size.y : (doc != nullptr ? doc->viewBoxHeight : 24.0f);
    const uint64_t id = ctx->nextWidgetId("svgImage");
    const NodeId nodeId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        style().width(w).height(h).shrink(0.0f));
    LayoutNode& node = ctx->layout().node(nodeId);
    node.overlay = NodeVisualOverlay::Icon;
    node.svgDocKey = docKey;
}

void svgImageFromMemory(
    std::string_view svgXml,
    const Vec2& size,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    const uint64_t docKey = ctx->loadSvgDocumentFromMemory(svgXml);
    const SvgDocumentData* doc = ctx->findSvgDocument(docKey);
    const float w = size.x > 0.0f ? size.x : (doc != nullptr ? doc->viewBoxWidth : 24.0f);
    const float h = size.y > 0.0f ? size.y : (doc != nullptr ? doc->viewBoxHeight : 24.0f);
    const uint64_t id = ctx->nextWidgetId("svgMemory");
    const NodeId nodeId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        style().width(w).height(h).shrink(0.0f));
    LayoutNode& node = ctx->layout().node(nodeId);
    node.overlay = NodeVisualOverlay::Icon;
    node.svgDocKey = docKey;
}

void iconGlyph(
    std::string_view fontFamily,
    uint32_t codepoint,
    float size,
    const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    std::string encoded;
    if (codepoint <= 0x7Fu) {
        encoded.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FFu) {
        encoded.push_back(static_cast<char>(0xC0u | (codepoint >> 6u)));
        encoded.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0xFFFFu) {
        encoded.push_back(static_cast<char>(0xE0u | (codepoint >> 12u)));
        encoded.push_back(static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu)));
        encoded.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0x10FFFFu) {
        encoded.push_back(static_cast<char>(0xF0u | (codepoint >> 18u)));
        encoded.push_back(static_cast<char>(0x80u | ((codepoint >> 12u) & 0x3Fu)));
        encoded.push_back(static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu)));
        encoded.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    }

    const uint64_t id = ctx->nextWidgetId("iconGlyph");
    const Style defaults = style()
        .font(fontFamily)
        .fontSize(size)
        .textAlign(Center)
        .shrink(0.0f);
    const NodeId glyphNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Text,
        customStyle,
        id,
        defaults);
    ctx->layout().node(glyphNode).textContent = std::move(encoded);
}

bool iconButton(IconKind kind, const Style& customStyle, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId("iconButton");
    WidgetInteraction interaction = ctx->interactWidget(id, true, enabled);

    bool isActivated = interaction.clicked;
    if (enabled && interaction.focused) {
        if (ctx->input().wasKeyPressed(Key::Enter) || ctx->input().wasKeyPressed(Key::Space)) {
            isActivated = true;
        }
    }

    const Style defaults = defaultButtonStyle()
        .padding(8)
        .flex(Row)
        .align(Center)
        .justify(Center);
    const NodeId btnId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        customStyle,
        id,
        defaults);
    LayoutNode& btnNode = ctx->layout().node(btnId);
    assignNodeInteraction(btnNode, interaction, enabled);

    const NodeId iconNodeId = ctx->layout().addNode(
        btnId,
        WidgetType::Box,
        style().width(16).height(16).pointerEvents(false));
    LayoutNode& iconNode = ctx->layout().node(iconNodeId);
    iconNode.overlay = NodeVisualOverlay::Icon;
    iconNode.iconKind = kind;

    return isActivated;
}

bool button(IconKind iconKind, std::string_view label, const Style& customStyle, bool enabled) {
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

    const Style defaults = defaultButtonStyle()
        .flex(Row)
        .gap(8)
        .align(Center)
        .justify(Center);
    const NodeId btnId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        customStyle,
        id,
        defaults);
    LayoutNode& btnNode = ctx->layout().node(btnId);
    assignNodeInteraction(btnNode, interaction, enabled);

    if (iconKind != IconKind::None) {
        const NodeId iconNodeId = ctx->layout().addNode(
            btnId,
            WidgetType::Box,
            style().width(16).height(16).shrink(0.0f).pointerEvents(false));
        LayoutNode& iconNode = ctx->layout().node(iconNodeId);
        iconNode.overlay = NodeVisualOverlay::Icon;
        iconNode.iconKind = iconKind;
    }

    const std::string_view vis = ctx->visibleLabel(label);
    if (!vis.empty()) {
        const NodeId lblId = ctx->layout().addNode(
            btnId,
            WidgetType::Text,
            style().pointerEvents(false));
        ctx->layout().node(lblId).textContent = std::string(vis);
    }

    return isActivated;
}

void spinner(float size, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }

    const uint64_t id = ctx->nextWidgetId("spinner");
    const Style defaults = style().width(size).height(size).shrink(0.0f);
    const NodeId spinNodeId = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        id,
        defaults);
    LayoutNode& node = ctx->layout().node(spinNodeId);
    node.overlay = NodeVisualOverlay::Spinner;
    node.spinnerAngle = ctx->prefersReducedMotion()
        ? 0.0f
        : static_cast<float>(ctx->frameIndex()) * ctx->deltaTime() * 5.2f;
}

void pushOverlay() {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->pushOverlay();
    }
}

void popOverlay() {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->popOverlay();
    }
}

void pushFocusScope(bool trapFocus) {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->pushFocusScope(trapFocus);
    }
}

void popFocusScope() {
    Context* ctx = currentContext();
    if (ctx != nullptr && ctx->isInsideFrame()) {
        ctx->popFocusScope();
    }
}

bool arrowNavigate(int& selectedIndex, int itemCount, bool horizontal) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || itemCount <= 0) {
        return false;
    }

    const Key prevKey = horizontal ? Key::Left : Key::Up;
    const Key nextKey = horizontal ? Key::Right : Key::Down;
    const InputView input = ctx->input();

    int next = selectedIndex;
    if (input.wasKeyPressed(prevKey)) {
        next = selectedIndex <= 0 ? (itemCount - 1) : (selectedIndex - 1);
    } else if (input.wasKeyPressed(nextKey)) {
        next = (selectedIndex + 1) % itemCount;
    } else if (input.wasKeyPressed(Key::Home)) {
        next = 0;
    } else if (input.wasKeyPressed(Key::End)) {
        next = itemCount - 1;
    }

    if (next != selectedIndex) {
        selectedIndex = next;
        return true;
    }
    return false;
}

void tooltip(std::string_view textValue, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || textValue.empty()) {
        return;
    }

    const uint64_t targetId = ctx->lastWidgetId();
    if (targetId == 0) {
        return;
    }
    PopupRuntimeState& tip = ctx->popupState(targetId ^ 0x5449505FULL);
    if (ctx->wasLastWidgetHovered()) {
        tip.hoverSeconds += ctx->deltaTime();
    } else {
        tip.hoverSeconds = 0.0f;
    }
    if (tip.hoverSeconds < 0.35f) {
        return;
    }

    const Rect anchor = ctx->lastWidgetBounds();
    const Vec2 vp = ctx->viewportSize();
    const float approxW = std::clamp(static_cast<float>(textValue.size()) * 7.8f + 22.0f, 80.0f, 300.0f);
    const float approxH = 30.0f;
    float posX = anchor.x + (anchor.width - approxW) * 0.5f;
    posX = std::clamp(posX, 8.0f, std::max(8.0f, vp.x - approxW - 8.0f));
    float posY = anchor.y - approxH - 6.0f;
    if (posY < 8.0f) {
        posY = std::min(vp.y - approxH - 8.0f, anchor.bottom() + 6.0f);
    }

    const Style defaults = style()
        .position(Absolute)
        .left(posX)
        .top(posY)
        .padding(6, 10)
        .radius(6)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .color(var("text"))
        .fontSize(12)
        .pointerEvents(false)
        .shadow(0.0f, 6.0f, 16.0f, rgba(0, 0, 0, 0.4f))
        .startingStyle(style().opacity(0.0f))
        .transition(0.12f, EaseOut);

    ctx->pushOverlay();
    box(defaults.mergedWith(customStyle));
    text(textValue, style().fontSize(12).color(var("text")));
    end();
    ctx->popOverlay();
}

bool beginModal(std::string_view id, bool& open, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !open) {
        return false;
    }

    if (ctx->input().wasKeyPressed(Key::Escape)) {
        open = false;
        return false;
    }

    const uint64_t modalId = ctx->nextWidgetId(id);
    const uint64_t backdropId = modalId ^ 0x424B4450ULL;
    const Rect cardPrevBounds = ctx->previousBoundsFor(modalId);
    const Vec2 mouse = ctx->input().mousePosition();
    if (ctx->input().wasMousePressed() &&
        !cardPrevBounds.isEmpty() &&
        !cardPrevBounds.contains(mouse) &&
        !ctx->isOccludedByOverlayAbove(modalId)) {
        open = false;
        return false;
    }

    ctx->pushOverlay();
    ctx->pushFocusScope(true);

    const Vec2 vp = ctx->viewportSize();
    const Style backdropStyle = style()
        .position(Absolute)
        .left(0)
        .top(0)
        .width(vp.x)
        .height(vp.y)
        .background(rgba(0, 0, 0, 0.56f))
        .flex(Column)
        .align(Center)
        .justify(Center)
        .startingStyle(style().opacity(0.0f))
        .transition(0.16f, EaseOut);
    const NodeId backdropNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        backdropStyle,
        backdropId);
    ctx->pushContainerNode(backdropNode, backdropId);

    const Style cardDefaults = style()
        .width(clamp(320, percent(85), 520))
        .padding(20)
        .radius(14)
        .background(var("surface"))
        .border(1, var("border"))
        .flex(Column)
        .gap(14)
        .shadow(0.0f, 20.0f, 44.0f, rgba(0, 0, 0, 0.55f))
        .startingStyle(style().opacity(0.0f).scale(0.95f))
        .transition(0.18f, EaseOut);
    const NodeId cardNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        modalId,
        cardDefaults);
    ctx->layout().node(cardNode).a11y.roleOverride = AccessibleRole::Dialog;
    ctx->pushContainerNode(cardNode, modalId);

    const std::string_view title = ctx->visibleLabel(id);
    if (!title.empty()) {
        box(style().flex(Row).justify(SpaceBetween).align(Center));
        text(title, style().fontSize(17).fontWeight(700));
        if (iconButton(IconKind::Close, style().padding(6).background("transparent").borderWidth(0.0f))) {
            open = false;
        }
        end();
    }
    return true;
}

void endModal() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    end();
    end();
    ctx->popFocusScope();
    ctx->popOverlay();
}

bool beginDrawer(std::string_view id, bool& open, DrawerSide side, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || !open) {
        return false;
    }

    if (ctx->input().wasKeyPressed(Key::Escape)) {
        open = false;
        return false;
    }

    const uint64_t drawerId = ctx->nextWidgetId(id);
    const uint64_t backdropId = drawerId ^ 0x44525742ULL;
    const Rect panelPrev = ctx->previousBoundsFor(drawerId);
    if (ctx->input().wasMousePressed() &&
        !panelPrev.isEmpty() &&
        !panelPrev.contains(ctx->input().mousePosition()) &&
        !ctx->isOccludedByOverlayAbove(drawerId)) {
        open = false;
        return false;
    }

    ctx->pushOverlay();
    ctx->pushFocusScope(true);

    const Vec2 vp = ctx->viewportSize();
    const NodeId backdropNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        style()
            .position(Absolute)
            .left(0)
            .top(0)
            .width(vp.x)
            .height(vp.y)
            .background(rgba(0, 0, 0, 0.45f)),
        backdropId);
    ctx->pushContainerNode(backdropNode, backdropId);

    Style panelDefaults = style()
        .position(Absolute)
        .padding(20)
        .background(var("surface"))
        .border(1, var("border"))
        .flex(Column)
        .gap(12)
        .shadow(0.0f, 12.0f, 36.0f, rgba(0, 0, 0, 0.5f))
        .transition(0.22f, EaseOut);

    if (side == DrawerSide::Left) {
        panelDefaults = panelDefaults.left(0).top(0).bottom(0).width(320)
            .startingStyle(style().translate(-320, 0));
    } else if (side == DrawerSide::Right) {
        panelDefaults = panelDefaults.right(0).top(0).bottom(0).width(320)
            .startingStyle(style().translate(320, 0));
    } else if (side == DrawerSide::Top) {
        panelDefaults = panelDefaults.left(0).right(0).top(0).height(260)
            .startingStyle(style().translate(0, -260));
    } else {
        panelDefaults = panelDefaults.left(0).right(0).bottom(0).height(260)
            .startingStyle(style().translate(0, 260));
    }

    const NodeId panelNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        drawerId,
        panelDefaults);
    ctx->pushContainerNode(panelNode, drawerId);

    const std::string_view title = ctx->visibleLabel(id);
    if (!title.empty()) {
        box(style().flex(Row).justify(SpaceBetween).align(Center));
        text(title, style().fontSize(17).fontWeight(700));
        if (iconButton(IconKind::Close, style().padding(6).background("transparent").borderWidth(0.0f))) {
            open = false;
        }
        end();
    }
    return true;
}

void endDrawer() {
    endModal();
}

namespace {
thread_local std::vector<uint64_t> gActiveContextMenuIds;
}

bool beginContextMenu(std::string_view id, const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t menuId = ctx->nextWidgetId(id);
    PopupRuntimeState& menu = ctx->popupState(menuId);
    const Rect targetBounds = ctx->lastWidgetBounds();
    const Vec2 mouse = ctx->input().mousePosition();

    if (!targetBounds.isEmpty() &&
        targetBounds.contains(mouse) &&
        ctx->isWidgetUnobstructedAtMouse(ctx->lastWidgetId()) &&
        ctx->input().wasMousePressed(MouseButton::Right)) {
        menu.open = true;
        menu.anchorPos = mouse;
    }

    if (!menu.open) {
        return false;
    }

    const Rect menuBounds = ctx->previousBoundsFor(menuId);
    if (ctx->input().wasKeyPressed(Key::Escape) ||
        (ctx->input().wasMousePressed(MouseButton::Left) &&
            !menuBounds.isEmpty() &&
            !menuBounds.contains(mouse) &&
            !ctx->isOccludedByOverlayAbove(menuId))) {
        menu.open = false;
        return false;
    }

    gActiveContextMenuIds.push_back(menuId);
    ctx->pushOverlay();
    ctx->pushId(menuId);
    const Vec2 vp = ctx->viewportSize();
    const float w = 210.0f;
    const float x = std::clamp(menu.anchorPos.x, 8.0f, std::max(8.0f, vp.x - w - 8.0f));
    const float y = std::clamp(menu.anchorPos.y, 8.0f, std::max(8.0f, vp.y - 180.0f));

    const Style defaults = style()
        .position(Absolute)
        .left(x)
        .top(y)
        .width(w)
        .padding(6)
        .radius(10)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Column)
        .gap(2)
        .shadow(0.0f, 12.0f, 28.0f, rgba(0, 0, 0, 0.5f));
    const NodeId panel = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        menuId,
        defaults);
    ctx->pushContainerNode(panel, menuId);
    return true;
}

namespace {
struct MenuBarRuntime {
    uint64_t barId = 0;
    uint64_t activeMenuId = 0;
    uint64_t frameIndex = 0;
    std::vector<uint64_t> openSubMenuIds;
};

struct ActiveMenuScope {
    uint64_t menuId = 0;
    uint64_t activeSubMenuId = 0;
    bool isSubMenu = false;
};

thread_local std::vector<MenuBarRuntime> gMenuBarRuntimes;
thread_local std::vector<ActiveMenuScope> gActiveMenuScopes;
thread_local uint64_t gPrevMenuFrame = 0;
thread_local std::vector<uint64_t> gPrevMenuPopups;
thread_local std::vector<uint64_t> gCurMenuPopups;

bool isPointInAnyOpenMenu(Context& ctx, const Vec2& point) {
    for (uint64_t popupId : gPrevMenuPopups) {
        const Rect b = ctx.previousBoundsFor(popupId);
        if (!b.isEmpty() && b.contains(point)) {
            return true;
        }
    }
    return false;
}

void closeAllActiveMenus(Context& ctx) {
    for (const ActiveMenuScope& scope : gActiveMenuScopes) {
        ctx.popupState(scope.menuId).open = false;
    }
    for (uint64_t ctxMenuId : gActiveContextMenuIds) {
        ctx.popupState(ctxMenuId).open = false;
    }
    for (MenuBarRuntime& bar : gMenuBarRuntimes) {
        ctx.popupState(bar.barId).activeChildId = 0;
        bar.activeMenuId = 0;
    }
}
}

bool beginMenuBar(const Style& customStyle) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }
    if (gPrevMenuFrame != ctx->frameIndex()) {
        gPrevMenuFrame = ctx->frameIndex();
        gPrevMenuPopups = std::move(gCurMenuPopups);
        gCurMenuPopups.clear();
    }

    const uint64_t barId = ctx->nextWidgetId("##HoloMenuBar");
    const PopupRuntimeState& barState = ctx->popupState(barId);
    const Style defaults = style()
        .width(percent(100))
        .height(30)
        .padding(2, 6)
        .background(var("surface"))
        .borderBottom(1.0f, var("border"))
        .flex(Row)
        .align(Center)
        .gap(2);
    const NodeId barNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        customStyle,
        barId,
        defaults);
    ctx->pushContainerNode(barNode, barId);
    gMenuBarRuntimes.push_back(MenuBarRuntime{barId, barState.activeChildId, ctx->frameIndex(), {}});
    return true;
}

void endMenuBar() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    if (!gMenuBarRuntimes.empty()) {
        gMenuBarRuntimes.pop_back();
    }
    end();
}

bool beginMenu(std::string_view label, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame() || gMenuBarRuntimes.empty()) {
        return false;
    }

    MenuBarRuntime& bar = gMenuBarRuntimes.back();
    const uint64_t id = ctx->nextWidgetId(label);
    const uint64_t menuId = id ^ 0x4D454E55ULL;
    const WidgetInteraction inter = ctx->interactWidget(id, true, enabled);

    PopupRuntimeState& barPopup = ctx->popupState(bar.barId);
    if (inter.clicked && enabled) {
        barPopup.activeChildId = (barPopup.activeChildId == menuId) ? 0 : menuId;
        bar.activeMenuId = barPopup.activeChildId;
    } else if (enabled && barPopup.activeChildId != 0 && barPopup.activeChildId != menuId && inter.hovered) {
        barPopup.activeChildId = menuId;
        bar.activeMenuId = menuId;
    }

    const bool isOpen = enabled && barPopup.activeChildId == menuId;
    const Style itemStyle = style()
        .height(24)
        .padding(3, 10)
        .radius(5)
        .background(isOpen ? var("surface-elevated") : ColorSpec("transparent"))
        .flex(Row)
        .align(Center)
        .cursor(enabled ? Pointer : CursorKind::Default)
        .hover(style().background(var("surface-elevated")))
        .disabled(style().opacity(kDisabledOpacity));

    const NodeId btn = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        itemStyle,
        id);
    assignNodeInteraction(ctx->layout().node(btn), inter, enabled);
    ctx->pushContainerNode(btn, id);
    text(ctx->visibleLabel(label), style().fontSize(13).color(var("text")).pointerEvents(false));
    ctx->popContainerNode();

    if (!isOpen) {
        return false;
    }

    const Vec2 mouse = ctx->input().mousePosition();
    if (ctx->input().wasKeyPressed(Key::Escape) ||
        (ctx->input().wasMousePressed(MouseButton::Left) &&
            !inter.hovered &&
            !isPointInAnyOpenMenu(*ctx, mouse))) {
        barPopup.activeChildId = 0;
        bar.activeMenuId = 0;
        return false;
    }

    gCurMenuPopups.push_back(menuId);
    ctx->pushOverlay();
    ctx->pushId(menuId);
    const Rect anchor = inter.hasBounds ? inter.previousBounds : Rect(8.0f, 32.0f, 80.0f, 24.0f);
    const Vec2 vp = ctx->viewportSize();
    const float w = 210.0f;
    const float x = std::clamp(anchor.x, 4.0f, std::max(4.0f, vp.x - w - 4.0f));
    const float y = std::clamp(anchor.y + anchor.height + 2.0f, 4.0f, std::max(4.0f, vp.y - 60.0f));

    const Style panelStyle = style()
        .position(Absolute)
        .left(x)
        .top(y)
        .width(w)
        .padding(5)
        .radius(8)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Column)
        .gap(2)
        .shadow(0.0f, 12.0f, 26.0f, rgba(0, 0, 0, 0.45f));
    const NodeId panel = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        panelStyle,
        menuId);
    ctx->pushContainerNode(panel, menuId);
    gActiveMenuScopes.push_back(ActiveMenuScope{menuId, 0, false});
    return true;
}

void endMenu() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    if (!gActiveMenuScopes.empty()) {
        gActiveMenuScopes.pop_back();
    }
    end();
    ctx->popId();
    ctx->popOverlay();
}

bool beginSubMenu(std::string_view label, bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    const uint64_t subId = id ^ 0x5355424DULL;
    const WidgetInteraction inter = ctx->interactWidget(id, true, enabled);
    PopupRuntimeState& subState = ctx->popupState(subId);

    const Style rowStyle = style()
        .padding(7, 10)
        .radius(6)
        .flex(Row)
        .justify(SpaceBetween)
        .align(Center)
        .cursor(enabled ? Pointer : CursorKind::Default)
        .background(subState.open ? var("accent-muted") : ColorSpec("transparent"))
        .hover(style().background(var("accent")).color("#ffffff"))
        .disabled(style().opacity(kDisabledOpacity));
    const NodeId rowNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        rowStyle,
        id);
    assignNodeInteraction(ctx->layout().node(rowNode), inter, enabled);
    ctx->pushContainerNode(rowNode, id);
    text(ctx->visibleLabel(label), style().fontSize(13).pointerEvents(false));
    icon(IconKind::ChevronRight, 13.0f, style().color(var("text-muted")).pointerEvents(false));
    ctx->popContainerNode();

    const Rect subBounds = ctx->previousBoundsFor(subId);
    const Vec2 mouse = ctx->input().mousePosition();
    const bool insideSubBounds = !subBounds.isEmpty() && subBounds.contains(mouse);
    if (!enabled) {
        subState.open = false;
        return false;
    }
    if (inter.hovered || (inter.focused && ctx->input().wasKeyPressed(Key::Right))) {
        subState.open = true;
    } else if (subState.open) {
        if (ctx->input().wasKeyPressed(Key::Escape) ||
            (inter.focused && ctx->input().wasKeyPressed(Key::Left))) {
            subState.open = false;
        } else if (!inter.hovered && !insideSubBounds &&
            ctx->input().wasMousePressed(MouseButton::Left) &&
            !isPointInAnyOpenMenu(*ctx, mouse)) {
            subState.open = false;
        } else if (!inter.hovered && !insideSubBounds) {
            subState.hoverSeconds += ctx->deltaTime();
            if (subState.hoverSeconds > 0.25f) {
                subState.open = false;
            }
        } else {
            subState.hoverSeconds = 0.0f;
        }
    }

    if (!subState.open) {
        return false;
    }

    gCurMenuPopups.push_back(subId);
    ctx->pushOverlay();
    ctx->pushId(subId);
    const Rect anchor = inter.hasBounds ? inter.previousBounds : Rect(100.0f, 100.0f, 180.0f, 28.0f);
    const Vec2 vp = ctx->viewportSize();
    const float w = 200.0f;
    float x = anchor.x + anchor.width - 2.0f;
    if (x + w + 8.0f > vp.x && anchor.x - w >= 4.0f) {
        x = anchor.x - w + 2.0f;
    }
    x = std::clamp(x, 4.0f, std::max(4.0f, vp.x - w - 4.0f));
    const float y = std::clamp(anchor.y - 4.0f, 4.0f, std::max(4.0f, vp.y - 80.0f));

    const Style panelStyle = style()
        .position(Absolute)
        .left(x)
        .top(y)
        .width(w)
        .padding(5)
        .radius(8)
        .background(var("surface-elevated"))
        .border(1, var("border"))
        .flex(Column)
        .gap(2)
        .shadow(0.0f, 12.0f, 26.0f, rgba(0, 0, 0, 0.45f));
    const NodeId panel = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        panelStyle,
        subId);
    ctx->pushContainerNode(panel, subId);
    gActiveMenuScopes.push_back(ActiveMenuScope{subId, 0, true});
    return true;
}

void endSubMenu() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    if (!gActiveMenuScopes.empty()) {
        gActiveMenuScopes.pop_back();
    }
    end();
    ctx->popId();
    ctx->popOverlay();
}

void menuSeparator() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    (void)ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Box,
        style().width(percent(100)).height(1.0f).margin(4, 2).background(var("border")));
}

bool menuItem(
    std::string_view label,
    std::string_view shortcutText,
    bool* checked,
    bool enabled) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t id = ctx->nextWidgetId(label);
    const WidgetInteraction inter = ctx->interactWidget(id, true, enabled);
    const Style itemStyle = style()
        .padding(7, 10)
        .radius(6)
        .flex(Row)
        .justify(SpaceBetween)
        .align(Center)
        .cursor(enabled ? Pointer : CursorKind::Default)
        .hover(style().background(var("accent")).color("#ffffff"))
        .disabled(style().opacity(kDisabledOpacity));
    const NodeId rowNode = ctx->layout().addNode(
        ctx->currentParentNode(),
        WidgetType::Button,
        itemStyle,
        id);
    LayoutNode& menuItemNode = ctx->layout().node(rowNode);
    assignNodeInteraction(menuItemNode, inter, enabled);
    menuItemNode.a11y.roleOverride = AccessibleRole::MenuItem;
    if (checked != nullptr) {
        menuItemNode.a11y.hasToggleState = true;
        menuItemNode.flags.checked = *checked;
    }
    ctx->pushContainerNode(rowNode, id);
    box(style().flex(Row).align(Center).gap(6).pointerEvents(false));
    if (checked != nullptr) {
        if (*checked) {
            icon(IconKind::Check, 13.0f, style().color(var("accent")).pointerEvents(false));
        } else {
            box(style().width(13.0f).height(13.0f).pointerEvents(false));
            end();
        }
    }
    text(ctx->visibleLabel(label), style().fontSize(13).pointerEvents(false));
    end();
    if (!shortcutText.empty()) {
        text(shortcutText, style().fontSize(12).color(var("text-muted")).pointerEvents(false));
    }
    ctx->popContainerNode();

    if (inter.clicked && inter.enabled) {
        if (checked != nullptr) {
            *checked = !*checked;
        }
        if (ctx->currentParentNode() != kInvalidNode) {
            const uint64_t menuKey = ctx->layout().node(ctx->currentParentNode()).stableKey;
            ctx->popupState(menuKey).open = false;
        }
        closeAllActiveMenus(*ctx);
    }
    return inter.clicked;
}

bool menuItem(std::string_view label, std::string_view shortcutText, bool enabled) {
    return menuItem(label, shortcutText, nullptr, enabled);
}

void endContextMenu() {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return;
    }
    if (!gActiveContextMenuIds.empty()) {
        gActiveContextMenuIds.pop_back();
    }
    end();
    ctx->popId();
    ctx->popOverlay();
}

void toast(
    std::string_view title,
    std::string_view message,
    ToastVariant variant,
    float durationSeconds) {
    Context* ctx = currentContext();
    if (ctx != nullptr) {
        ctx->pushToast(title, message, variant, durationSeconds);
    }
}

void toastInfo(std::string_view title, std::string_view message, float durationSeconds) {
    toast(title, message, ToastVariant::Info, durationSeconds);
}

void toastSuccess(std::string_view title, std::string_view message, float durationSeconds) {
    toast(title, message, ToastVariant::Success, durationSeconds);
}

void toastWarning(std::string_view title, std::string_view message, float durationSeconds) {
    toast(title, message, ToastVariant::Warning, durationSeconds);
}

void toastError(std::string_view title, std::string_view message, float durationSeconds) {
    toast(title, message, ToastVariant::Error, durationSeconds);
}

void setToastPosition(ToastPosition position) {
    Context* ctx = currentContext();
    if (ctx != nullptr) {
        ctx->setToastPosition(position);
    }
}

void pushDisabled(bool disabled) {
    if (Context* ctx = currentContext()) {
        ctx->pushDisabled(disabled);
    }
}

void popDisabled() {
    if (Context* ctx = currentContext()) {
        ctx->popDisabled();
    }
}

bool wasLastHovered() {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->wasLastWidgetHovered();
}

Rect lastWidgetBounds() {
    Context* ctx = currentContext();
    return ctx != nullptr ? ctx->lastWidgetBounds() : Rect();
}

void setCursor(CursorKind cursor) {
    if (Context* ctx = currentContext()) {
        ctx->setActiveCursor(cursor);
    }
}

void keyValueRow(std::string_view label, std::string_view value, const Style& customStyle) {
    box(style()
        .width(percent(100))
        .flex(Row)
        .justify(SpaceBetween)
        .align(Center)
        .gap(8)
        .padding(3, 0)
        .mergedWith(customStyle));
    text(label, style().fontSize(13).color(var("text-muted")));
    text(value, style().fontSize(13).fontWeight(500).color(var("text")).userSelect(true));
    end();
}

void beginSection(std::string_view title, const Style& customStyle) {
    box(style()
        .width(percent(100))
        .padding(12)
        .radius(var("radius"))
        .background(var("surface"))
        .border(1.0f, var("border"))
        .flex(Column)
        .gap(8)
        .mergedWith(customStyle));
    if (!title.empty()) {
        text(title, style().fontSize(13).fontWeight(600).color(var("text")));
    }
}

void endSection() {
    end();
}

bool confirmDialog(
    std::string_view id,
    bool& open,
    std::string_view title,
    std::string_view message,
    std::string_view confirmLabel,
    std::string_view cancelLabel) {
    if (!beginModal(id, open, style().width(clamp(300, percent(75), 440)).gap(12))) {
        return false;
    }
    if (!title.empty()) {
        text(title, style().fontSize(16).fontWeight(600).color(var("text")));
    }
    if (!message.empty()) {
        text(message, style().fontSize(14).color(var("text-muted")).wrap(true));
    }
    bool confirmed = false;
    box(style().width(percent(100)).flex(Row).justify(End).gap(8));
    if (button(cancelLabel, style().background(var("surface-elevated")))) {
        open = false;
    }
    if (button(confirmLabel, style().background(var("accent")).color("#ffffff"))) {
        confirmed = true;
        open = false;
    }
    end();
    endModal();
    return confirmed;
}

bool beginDragSource(
    std::string_view type,
    std::string_view data,
    std::string_view ghostLabel) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    const uint64_t srcId = ctx->lastWidgetId();
    if (srcId == 0) {
        return false;
    }

    DragDropState& drag = ctx->dragDropState();
    const Vec2 mouse = ctx->input().mousePosition();
    if (ctx->wasLastWidgetHovered() && ctx->input().wasMousePressed(MouseButton::Left)) {
        drag.pendingPress = true;
        drag.sourceId = srcId;
        drag.pressPos = mouse;
        drag.type = std::string(type);
        drag.data = std::string(data);
        drag.label = std::string(ghostLabel);
    }

    if (drag.pendingPress && drag.sourceId == srcId && ctx->input().isMouseDown(MouseButton::Left)) {
        const Vec2 delta = mouse - drag.pressPos;
        if (delta.x * delta.x + delta.y * delta.y >= 16.0f) {
            drag.active = true;
        }
    }
    return drag.active && drag.sourceId == srcId;
}

bool acceptDropTarget(std::string_view type, std::string& outData) {
    Context* ctx = currentContext();
    if (ctx == nullptr || !ctx->isInsideFrame()) {
        return false;
    }

    DragDropState& drag = ctx->dragDropState();
    if (!drag.active || drag.type != type) {
        return false;
    }
    const Rect bounds = ctx->lastWidgetBounds();
    if (bounds.contains(ctx->input().mousePosition()) &&
        ctx->input().wasMouseReleased(MouseButton::Left)) {
        outData = drag.data;
        drag.active = false;
        drag.pendingPress = false;
        return true;
    }
    return false;
}

bool loadFont(std::string_view familyName, std::string_view filePath, int weight, bool italic) {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->loadFontFromFile(familyName, filePath, weight, italic);
}

bool loadFontFromMemory(
    std::string_view familyName,
    std::span<const uint8_t> ttfBytes,
    int weight,
    bool italic) {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->loadFontFromMemory(familyName, ttfBytes, weight, italic);
}

bool setDefaultFont(std::string_view familyName) {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->setDefaultFont(familyName);
}

bool addFallbackFont(std::string_view familyName) {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->addFallbackFont(familyName);
}

bool loadSystemDefaultFont() {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->loadSystemDefaultFont();
}

void bindNativeWindow(void* nativeWindowHandle, bool attachPlatformHook) {
    if (Context* ctx = currentContext()) {
        ctx->bindNativeWindow(nativeWindowHandle, attachPlatformHook);
    }
}

void setTitleBarVisible(bool visible) {
    if (Context* ctx = currentContext()) {
        ctx->setTitleBarVisible(visible);
    }
}

bool isTitleBarVisible() {
    Context* ctx = currentContext();
    return ctx == nullptr || ctx->isTitleBarVisible();
}

void setWindowAppearance(
    WindowBackdrop backdrop,
    bool darkTitleBar,
    bool roundedCorners) {
    if (Context* ctx = currentContext()) {
        ctx->setWindowAppearance(backdrop, darkTitleBar, roundedCorners);
    }
}

void setWindowCallbacks(WindowCallbacks callbacks) {
    if (Context* ctx = currentContext()) {
        ctx->setWindowCallbacks(std::move(callbacks));
    }
}

void setPlatformCallbacks(PlatformCallbacks callbacks) {
    if (Context* ctx = currentContext()) {
        ctx->setPlatformCallbacks(std::move(callbacks));
    }
}

void setPopupWindowCallbacks(PopupWindowCallbacks callbacks) {
    if (Context* ctx = currentContext()) {
        ctx->setPopupWindowCallbacks(std::move(callbacks));
    }
}

void minimizeWindow() {
    if (Context* ctx = currentContext()) {
        ctx->minimizeWindow();
    }
}

void toggleMaximizeWindow() {
    if (Context* ctx = currentContext()) {
        ctx->toggleMaximizeWindow();
    }
}

void closeWindow() {
    if (Context* ctx = currentContext()) {
        ctx->closeWindow();
    }
}

void startWindowDrag() {
    if (Context* ctx = currentContext()) {
        ctx->startWindowDrag();
    }
}

std::string openFileDialog(
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
    Context* ctx = currentContext();
    return ctx != nullptr ? ctx->openFileDialog(title, filter, defaultPath) : std::string();
}

std::string saveFileDialog(
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
    Context* ctx = currentContext();
    return ctx != nullptr ? ctx->saveFileDialog(title, filter, defaultPath) : std::string();
}

std::string pickFolderDialog(
    std::string_view title,
    std::string_view defaultPath) {
    Context* ctx = currentContext();
    return ctx != nullptr ? ctx->pickFolderDialog(title, defaultPath) : std::string();
}

bool showMessageDialog(
    std::string_view title,
    std::string_view message,
    MessageDialogButtons buttons) {
    Context* ctx = currentContext();
    return ctx != nullptr && ctx->showMessageDialog(title, message, buttons);
}
}
