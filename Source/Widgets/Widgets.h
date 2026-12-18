#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"
#include "Drawing/ImageLoader.h"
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
    int focusedRow = -1;
    int selectionAnchorRow = -1;
    std::vector<size_t> selectedRows;

    bool isRowSelected(size_t row) const;
    void selectRow(size_t row, bool multiSelect = false, bool rangeSelect = false);
};

enum class DockDropZone : uint8_t {
    Center = 0,
    Left = 1,
    Right = 2,
    Top = 3,
    Bottom = 4
};

struct DockLeafNode {
    bool isSplit = false;
    bool splitVertical = false;
    float splitRatio = 0.5f;
    int firstChild = -1;
    int secondChild = -1;
    std::vector<std::string> tabIds;
    std::vector<std::string> tabTitles;
    int activeTab = 0;
};

struct DockspaceState {
    std::vector<DockLeafNode> nodes;
    int rootIndex = -1;
    std::string draggingTabId;
    int draggingFromNode = -1;

    void ensureRoot();
    int addPanelToRoot(std::string_view panelId, std::string_view title = std::string_view());
    bool splitNode(
        int nodeIndex,
        bool vertical,
        float ratio,
        std::string_view newPanelId,
        std::string_view newTitle = std::string_view(),
        bool newOnSecond = true);
    bool dockTabToNode(
        std::string_view panelId,
        int targetNode,
        DockDropZone zone);
    void closeTab(int nodeIndex, std::string_view panelId);
    std::string serializeLayout() const;
    bool deserializeLayout(std::string_view text);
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

struct TreeViewState {
    std::vector<uint64_t> selectedIds;
    std::vector<uint64_t> collapsedIds;
    uint64_t focusedId = 0;
    int depth = 0;

    bool isSelected(uint64_t id) const;
    bool isExpanded(uint64_t id) const;
    void setSelected(uint64_t id, bool selected, bool multiSelect = false);
    void setExpanded(uint64_t id, bool expanded);
};

struct TreeNodeResult {
    bool clicked = false;
    bool toggled = false;
    bool selected = false;
    bool expanded = true;
    bool droppedInside = false;
    uint64_t nodeId = 0;
    std::string droppedPayload;
};

void window(std::string_view title, const Style& customStyle = Style());
void box(const Style& customStyle = Style());
void scrollArea(const Style& customStyle = Style());
void end();

void text(std::string_view content, const Style& customStyle = Style());
void beginRichText(const Style& customStyle = Style());
void textSpan(std::string_view utf8Text, const Style& spanStyle = Style());
bool textLink(std::string_view label, const Style& customStyle = Style());
void endRichText();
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
void virtualTable(
    std::string_view id,
    std::span<const TableColumn> columns,
    TableState& state,
    size_t rowCount,
    float rowHeight,
    const std::function<void(size_t rowIndex, bool selected)>& renderRowCells,
    const Style& customStyle = Style());
void image(
    TextureId textureId,
    const Vec2& size,
    const Style& customStyle = Style());
void image(
    std::string_view filePath,
    const Vec2& size = Vec2(),
    const Style& customStyle = Style());
CachedImageTexture loadImage(std::string_view filePath);
CachedImageTexture loadImageFromMemory(
    std::string_view cacheKey,
    std::span<const uint8_t> encodedBytes);
void separator(const Style& customStyle = Style());
void skeleton(const Style& customStyle = Style());

void icon(IconKind kind, float size = 18.0f, const Style& customStyle = Style());
void svgIcon(
    std::string_view svgPathData,
    float size = 18.0f,
    bool filled = false,
    const Style& customStyle = Style(),
    float viewBoxSize = 24.0f);
void svgImage(
    std::string_view filePath,
    const Vec2& size = Vec2(24.0f, 24.0f),
    const Style& customStyle = Style());
void svgImageFromMemory(
    std::string_view svgXml,
    const Vec2& size = Vec2(24.0f, 24.0f),
    const Style& customStyle = Style());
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
bool beginMenuBar(const Style& customStyle = Style());
void endMenuBar();
bool beginMenu(std::string_view label, bool enabled = true);
void endMenu();
bool beginSubMenu(std::string_view label, bool enabled = true);
void endSubMenu();
bool menuItem(
    std::string_view label,
    std::string_view shortcutText = std::string_view(),
    bool enabled = true);
bool menuItem(
    std::string_view label,
    std::string_view shortcutText,
    bool* checked,
    bool enabled = true);
void menuSeparator();
void endContextMenu();
void toast(
    std::string_view title,
    std::string_view message = std::string_view(),
    ToastVariant variant = ToastVariant::Info,
    float durationSeconds = 4.0f);
void toastInfo(
    std::string_view title,
    std::string_view message = std::string_view(),
    float durationSeconds = 4.0f);
void toastSuccess(
    std::string_view title,
    std::string_view message = std::string_view(),
    float durationSeconds = 4.0f);
void toastWarning(
    std::string_view title,
    std::string_view message = std::string_view(),
    float durationSeconds = 4.0f);
void toastError(
    std::string_view title,
    std::string_view message = std::string_view(),
    float durationSeconds = 4.0f);
void setToastPosition(ToastPosition position);

void pushDisabled(bool disabled = true);
void popDisabled();
bool wasLastHovered();
Rect lastWidgetBounds();
void setCursor(CursorKind cursor);
void keyValueRow(
    std::string_view label,
    std::string_view value,
    const Style& customStyle = Style());
void beginSection(std::string_view title, const Style& customStyle = Style());
void endSection();
bool confirmDialog(
    std::string_view id,
    bool& open,
    std::string_view title,
    std::string_view message,
    std::string_view confirmLabel = "Confirm",
    std::string_view cancelLabel = "Cancel");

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
bool vec2Input(
    std::string_view label,
    Vec2& value,
    float step = 0.1f,
    const Style& customStyle = Style(),
    bool enabled = true);
bool vec3Input(
    std::string_view label,
    float& x,
    float& y,
    float& z,
    float step = 0.1f,
    const Style& customStyle = Style(),
    bool enabled = true);
bool vec4Input(
    std::string_view label,
    float& x,
    float& y,
    float& z,
    float& w,
    float step = 0.1f,
    const Style& customStyle = Style(),
    bool enabled = true);
bool breadcrumbs(
    std::span<const std::string_view> items,
    int& clickedIndexOut,
    const Style& customStyle = Style());
bool pagination(
    std::string_view id,
    int& currentPage,
    int totalPages,
    const Style& customStyle = Style());
int stepper(
    std::string_view id,
    std::span<const std::string_view> steps,
    int activeStep,
    const Style& customStyle = Style());
bool calendar(
    std::string_view id,
    int& year,
    int& month,
    int& day,
    const Style& customStyle = Style());
bool datePicker(
    std::string_view label,
    int& year,
    int& month,
    int& day,
    const Style& customStyle = Style());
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

void beginDockspace(
    std::string_view id,
    DockspaceState& state,
    const Style& customStyle = Style());
void endDockspace();
bool beginDockPanel(
    std::string_view id,
    std::string_view title,
    bool* open = nullptr);
void endDockPanel();

TreeNodeResult beginTreeNode(
    std::string_view label,
    TreeViewState& state,
    bool hasChildren = true,
    const Style& customStyle = Style());
void endTreeNode();

void showInspector();
void debugMetrics();
void devThemeEditor();
void devDebuggerOverlay();
std::string debugSnapshotJson(const UiDebugOptions& options = UiDebugOptions());
bool enableLiveDebugger(
    uint16_t port = 9229,
    std::string_view jsonOutputDir = ".holo_debug");
void disableLiveDebugger();

bool loadFont(
    std::string_view familyName,
    std::string_view filePath,
    int weight = 400,
    bool italic = false);
bool loadFontFromMemory(
    std::string_view familyName,
    std::span<const uint8_t> ttfBytes,
    int weight = 400,
    bool italic = false);
bool setDefaultFont(std::string_view familyName);
bool addFallbackFont(std::string_view familyName);
bool loadSystemDefaultFont();

void bindNativeWindow(void* nativeWindowHandle, bool attachPlatformHook = true);
void setTitleBarVisible(bool visible);
bool isTitleBarVisible();
void setWindowAppearance(
    WindowBackdrop backdrop = WindowBackdrop::Mica,
    bool darkTitleBar = true,
    bool roundedCorners = true);
void setWindowCallbacks(WindowCallbacks callbacks);
void setPlatformCallbacks(PlatformCallbacks callbacks);
void setPopupWindowCallbacks(PopupWindowCallbacks callbacks);
void minimizeWindow();
void toggleMaximizeWindow();
void closeWindow();
void startWindowDrag();
std::string openFileDialog(
    std::string_view title = "Open File",
    std::string_view filter = std::string_view(),
    std::string_view defaultPath = std::string_view());
std::string saveFileDialog(
    std::string_view title = "Save File",
    std::string_view filter = std::string_view(),
    std::string_view defaultPath = std::string_view());
std::string pickFolderDialog(
    std::string_view title = "Select Folder",
    std::string_view defaultPath = std::string_view());
bool showMessageDialog(
    std::string_view title,
    std::string_view message,
    MessageDialogButtons buttons = MessageDialogButtons::Ok);
}
