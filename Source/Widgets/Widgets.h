#pragma once

#include "Drawing/DrawCommand.h"
#include "Geometry/Vec2.h"
#include "Icons/Icon.h"
#include "Style/Style.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
struct TableColumn {
    std::string title;
    float width = 120.0f;
    bool sortable = false;
    bool resizable = true;
};

struct TableState {
    int sortColumn = -1;
    bool sortAscending = true;
    std::vector<float> columnWidths;
    int resizingColumn = -1;
    float resizeStartX = 0.0f;
    float resizeStartWidth = 0.0f;
};

struct TitleBarActions {
    bool minimizeClicked = false;
    bool maximizeClicked = false;
    bool closeClicked = false;
    bool dragging = false;
};

struct CommandItem {
    std::string label;
    std::string shortcut;
    std::string category;
    IconKind icon = IconKind::None;
};
void window(std::string_view title, const Style& customStyle = Style());
void box(const Style& customStyle = Style());
void scrollArea(const Style& customStyle = Style());
void end();

void text(std::string_view content, const Style& customStyle = Style());
bool button(
    std::string_view label,
    const Style& customStyle = Style(),
    bool enabled = true);
bool checkbox(
    std::string_view label,
    bool& checked,
    const Style& customStyle = Style(),
    bool enabled = true);
bool toggle(
    std::string_view label,
    bool& value,
    const Style& customStyle = Style(),
    bool enabled = true);
bool slider(
    std::string_view label,
    float& value,
    float minValue = 0.0f,
    float maxValue = 1.0f,
    const Style& customStyle = Style(),
    bool enabled = true);
bool textInput(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle = Style(),
    bool enabled = true);
bool passwordInput(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle = Style(),
    bool enabled = true);
bool textArea(
    std::string_view placeholder,
    std::string& value,
    const Style& customStyle = Style(),
    bool enabled = true);
void beginField(
    std::string_view label,
    const Style& customStyle = Style());
void endField(
    std::string_view errorText = std::string_view(),
    std::string_view helperText = std::string_view());
void virtualList(
    std::string_view id,
    size_t itemCount,
    float itemHeight,
    const std::function<void(size_t index)>& renderItem,
    const Style& customStyle = Style());
void beginTable(
    std::string_view id,
    std::span<const TableColumn> columns,
    TableState& state,
    const Style& customStyle = Style());
void beginTableRow(const Style& customStyle = Style());
void tableCell(std::string_view content, float width = 0.0f, const Style& customStyle = Style());
void beginTableCell(float width = 0.0f, const Style& customStyle = Style());
void endTableCell();
void endTableRow();
void endTable();
void image(
    TextureId textureId,
    const Vec2& size,
    const Style& customStyle = Style());
void separator(const Style& customStyle = Style());
void skeleton(const Style& customStyle = Style());

void icon(IconKind kind, float size = 18.0f, const Style& customStyle = Style());
void svgIcon(
    std::string_view svgPathData,
    float size = 18.0f,
    bool filled = false,
    const Style& customStyle = Style(),
    float viewBoxSize = 24.0f);
void iconGlyph(
    std::string_view fontFamily,
    uint32_t codepoint,
    float size = 18.0f,
    const Style& customStyle = Style());
bool iconButton(
    IconKind kind,
    const Style& customStyle = Style(),
    bool enabled = true);
bool button(
    IconKind iconKind,
    std::string_view label,
    const Style& customStyle = Style(),
    bool enabled = true);
void spinner(float size = 20.0f, const Style& customStyle = Style());

void pushOverlay();
void popOverlay();
void pushFocusScope(bool trapFocus = true);
void popFocusScope();
bool arrowNavigate(int& selectedIndex, int itemCount, bool horizontal = false);

void tooltip(std::string_view textValue, const Style& customStyle = Style());
bool beginModal(
    std::string_view id,
    bool& open,
    const Style& customStyle = Style());
void endModal();
bool beginDrawer(
    std::string_view id,
    bool& open,
    DrawerSide side = DrawerSide::Right,
    const Style& customStyle = Style());
void endDrawer();
bool beginContextMenu(std::string_view id, const Style& customStyle = Style());
bool menuItem(
    std::string_view label,
    std::string_view shortcutText = std::string_view(),
    bool enabled = true);
void endContextMenu();
void toast(
    std::string_view title,
    std::string_view message = std::string_view(),
    ToastVariant variant = ToastVariant::Info,
    float durationSeconds = 4.0f);
void setToastPosition(ToastPosition position);

bool beginDragSource(
    std::string_view type,
    std::string_view data,
    std::string_view ghostLabel = std::string_view());
bool acceptDropTarget(std::string_view type, std::string& outData);

void beginTitleBar(
    std::string_view title,
    TitleBarStylePreset preset = TitleBarStylePreset::Windows,
    void* nativeWindowHandle = nullptr,
    const Style& customStyle = Style());
TitleBarActions endTitleBar();
TitleBarActions titleBar(
    std::string_view title,
    void* nativeWindowHandle = nullptr,
    TitleBarStylePreset preset = TitleBarStylePreset::Windows,
    const Style& customStyle = Style());

bool select(
    std::string_view label,
    int& selectedIndex,
    std::span<const std::string_view> items,
    const Style& customStyle = Style(),
    bool enabled = true);
bool combobox(
    std::string_view label,
    int& selectedIndex,
    std::span<const std::string_view> items,
    std::string& filterQuery,
    const Style& customStyle = Style(),
    bool enabled = true);
bool tabs(
    std::string_view id,
    int& activeIndex,
    std::span<const std::string_view> labels,
    const Style& customStyle = Style());
bool segmentedControl(
    std::string_view id,
    int& activeIndex,
    std::span<const std::string_view> labels,
    const Style& customStyle = Style());
bool collapsingHeader(
    std::string_view title,
    bool& open,
    const Style& customStyle = Style());
void progressBar(float fraction, const Style& customStyle = Style());
void badge(
    std::string_view label,
    BadgeVariant variant = BadgeVariant::Neutral,
    const Style& customStyle = Style());
bool chip(
    std::string_view label,
    bool& removedOut,
    const Style& customStyle = Style());
void avatar(
    TextureId texture,
    std::string_view initials,
    float size = 36.0f,
    bool online = false,
    const Style& customStyle = Style());
bool radio(
    std::string_view label,
    int& selectedValue,
    int optionValue,
    const Style& customStyle = Style(),
    bool enabled = true);
bool numberInput(
    std::string_view label,
    float& value,
    float minValue = -1000000.0f,
    float maxValue = 1000000.0f,
    float step = 1.0f,
    const Style& customStyle = Style(),
    bool enabled = true);
bool colorPicker(
    std::string_view label,
    Color& color,
    const Style& customStyle = Style());
int commandPalette(
    std::string_view id,
    bool& open,
    std::string& query,
    std::span<const CommandItem> items,
    const Style& customStyle = Style());
void beginSplitPane(
    std::string_view id,
    float& splitRatio,
    bool vertical = false,
    const Style& customStyle = Style());
void splitPaneNext();
void endSplitPane();

void showInspector();
void debugMetrics();
void devThemeEditor();
}
