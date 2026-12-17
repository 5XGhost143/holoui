#include "Icons/Icon.h"

#include "Icons/SvgPath.h"

namespace holo {
std::string_view svgPathForIcon(IconKind kind) {
    switch (kind) {
    case IconKind::Close:
        return "M18 6 L6 18 M6 6 L18 18";
    case IconKind::Minimize:
        return "M5 12 H19";
    case IconKind::Maximize:
        return "M5 5 H19 V19 H5 Z";
    case IconKind::Restore:
        return "M8 4 H20 V16 M4 8 H16 V20 H4 Z";
    case IconKind::Check:
        return "M20 6 L9 17 L4 12";
    case IconKind::ChevronDown:
        return "M6 9 L12 15 L18 9";
    case IconKind::ChevronUp:
        return "M18 15 L12 9 L6 15";
    case IconKind::ChevronLeft:
        return "M15 18 L9 12 L15 6";
    case IconKind::ChevronRight:
        return "M9 18 L15 12 L9 6";
    case IconKind::ArrowLeft:
        return "M19 12 H5 M12 19 L5 12 L12 5";
    case IconKind::ArrowRight:
        return "M5 12 H19 M12 5 L19 12 L12 19";
    case IconKind::ArrowUp:
        return "M12 19 V5 M5 12 L12 5 L19 12";
    case IconKind::ArrowDown:
        return "M12 5 V19 M19 12 L12 19 L5 12";
    case IconKind::Search:
        return "M11 3 A8 8 0 1 0 11 19 A8 8 0 1 0 11 3 M21 21 L16.65 16.65";
    case IconKind::Settings:
        return "M12 8 A4 4 0 1 0 12 16 A4 4 0 1 0 12 8 M12 2 V4 M12 20 V22 M4.93 4.93 L6.34 6.34 "
            "M17.66 17.66 L19.07 19.07 M2 12 H4 M20 12 H22 M4.93 19.07 L6.34 17.66 M17.66 6.34 L19.07 4.93";
    case IconKind::Eye:
        return "M2 12 C5 7 8.5 5 12 5 C15.5 5 19 7 22 12 C19 17 15.5 19 12 19 C8.5 19 5 17 2 12 Z "
            "M12 9 A3 3 0 1 0 12 15 A3 3 0 1 0 12 9";
    case IconKind::EyeOff:
        return "M3 3 L21 21 M10.6 5.2 C11.06 5.07 11.53 5 12 5 C15.5 5 19 7 22 12 "
            "C20.9 13.8 19.6 15.3 18.2 16.4 M6.5 6.5 C4.7 7.8 3.2 9.6 2 12 "
            "C5 17 8.5 19 12 19 C13.5 19 15 18.5 16.4 17.6";
    case IconKind::Plus:
        return "M12 5 V19 M5 12 H19";
    case IconKind::Minus:
        return "M5 12 H19";
    case IconKind::Trash:
        return "M3 6 H21 M8 6 V4 H16 V6 M19 6 L18 20 H6 L5 6 M10 11 V17 M14 11 V17";
    case IconKind::Copy:
        return "M9 9 H20 V20 H9 Z M5 15 H4 V4 H15 V5";
    case IconKind::Edit:
        return "M12 20 H21 M16.5 3.5 L20.5 7.5 L7 21 H3 V17 Z";
    case IconKind::Info:
        return "M12 2 A10 10 0 1 0 12 22 A10 10 0 1 0 12 2 M12 16 V12 M12 8 H12.01";
    case IconKind::Warning:
        return "M12 3 L22 20 H2 Z M12 9 V14 M12 17 H12.01";
    case IconKind::Error:
        return "M12 2 A10 10 0 1 0 12 22 A10 10 0 1 0 12 2 M15 9 L9 15 M9 9 L15 15";
    case IconKind::Success:
        return "M12 2 A10 10 0 1 0 12 22 A10 10 0 1 0 12 2 M9 12 L11 14 L15 10";
    case IconKind::Menu:
        return "M4 6 H20 M4 12 H20 M4 18 H20";
    case IconKind::Folder:
        return "M3 6 H9 L11 8 H21 V19 H3 Z";
    case IconKind::File:
        return "M6 2 H14 L19 7 V22 H6 Z M14 2 V7 H19";
    case IconKind::Lock:
        return "M5 11 H19 V21 H5 Z M7 11 V7 A5 5 0 0 1 17 7 V11";
    case IconKind::Unlock:
        return "M5 11 H19 V21 H5 Z M7 11 V7 A5 5 0 0 1 16.5 4.5";
    case IconKind::Sun:
        return "M12 8 A4 4 0 1 0 12 16 A4 4 0 1 0 12 8 M12 2 V4 M12 20 V22 M2 12 H4 M20 12 H22 "
            "M4.9 4.9 L6.3 6.3 M17.7 17.7 L19.1 19.1 M4.9 19.1 L6.3 17.7 M17.7 6.3 L19.1 4.9";
    case IconKind::Moon:
        return "M21 12.8 A9 9 0 1 1 11.2 3 A7 7 0 0 0 21 12.8 Z";
    case IconKind::Refresh:
        return "M21 4 V10 H15 M3 20 V14 H9 M20.5 9 A9 9 0 0 0 5.6 5.6 L3 8 M3.5 15 A9 9 0 0 0 18.4 18.4 L21 16";
    case IconKind::Download:
        return "M12 3 V15 M7 10 L12 15 L17 10 M4 20 H20";
    case IconKind::Upload:
        return "M12 15 V3 M7 8 L12 3 L17 8 M4 20 H20";
    case IconKind::Filter:
        return "M3 4 H21 L14 13 V20 L10 18 V13 Z";
    case IconKind::SortAsc:
        return "M7 4 V20 M3 8 L7 4 L11 8 M14 12 H21 M14 16 H19 M14 20 H17";
    case IconKind::SortDesc:
        return "M7 4 V20 M3 16 L7 20 L11 16 M14 4 H21 M14 8 H19 M14 12 H17";
    case IconKind::User:
        return "M12 4 A4 4 0 1 0 12 12 A4 4 0 1 0 12 4 M4 20 C4 16 8 14 12 14 C16 14 20 16 20 20";
    case IconKind::Bell:
        return "M18 8 A6 6 0 0 0 6 8 C6 15 3 17 3 17 H21 C21 17 18 15 18 8 M10 21 A2 2 0 0 0 14 21";
    case IconKind::Home:
        return "M3 10 L12 3 L21 10 V20 H14 V14 H10 V20 H3 Z";
    case IconKind::Terminal:
        return "M4 17 L10 11 L4 5 M12 19 H20";
    case IconKind::Sliders:
        return "M4 6 H20 M8 3 V9 M4 12 H20 M16 9 V15 M4 18 H20 M11 15 V21";
    case IconKind::GripVertical:
        return "M9 5 H9.1 M9 12 H9.1 M9 19 H9.1 M15 5 H15.1 M15 12 H15.1 M15 19 H15.1";
    case IconKind::Command:
        return "M15 6 V18 A3 3 0 1 0 18 15 H6 A3 3 0 1 0 9 18 V6 A3 3 0 1 0 6 9 H18 A3 3 0 1 0 15 6 Z";
    case IconKind::None:
    default:
        return std::string_view();
    }
}

void drawIcon(
    DrawList& drawList,
    IconKind kind,
    const Rect& bounds,
    const Color& color,
    float strokeWidth) {
    const std::string_view path = svgPathForIcon(kind);
    if (!path.empty()) {
        SvgPath::draw(drawList, path, bounds, color, strokeWidth, false, 24.0f);
    }
}
}
