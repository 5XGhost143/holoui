#pragma once

#include "Drawing/Color.h"
#include "Drawing/DrawList.h"
#include "Geometry/Rect.h"

#include <cstdint>
#include <string_view>

namespace holo {
enum class IconKind : uint16_t {
    None = 0,
    Close,
    Minimize,
    Maximize,
    Restore,
    Check,
    ChevronDown,
    ChevronUp,
    ChevronLeft,
    ChevronRight,
    ArrowLeft,
    ArrowRight,
    ArrowUp,
    ArrowDown,
    Search,
    Settings,
    Eye,
    EyeOff,
    Plus,
    Minus,
    Trash,
    Copy,
    Edit,
    Info,
    Warning,
    Error,
    Success,
    Menu,
    Folder,
    File,
    Lock,
    Unlock,
    Sun,
    Moon,
    Refresh,
    Download,
    Upload,
    Filter,
    SortAsc,
    SortDesc,
    User,
    Bell,
    Home,
    Terminal,
    Sliders,
    GripVertical,
    Command
};

std::string_view svgPathForIcon(IconKind kind);
void drawIcon(
    DrawList& drawList,
    IconKind kind,
    const Rect& bounds,
    const Color& color,
    float strokeWidth = 2.0f);
}
