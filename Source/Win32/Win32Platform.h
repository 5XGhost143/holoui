#pragma once

#include "Geometry/Rect.h"
#include "Style/Theme.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace holo {
class Context;

enum class WindowBackdrop : uint8_t {
    None = 0,
    Mica = 1,
    Acrylic = 2,
    Tabbed = 3
};

class Win32Platform {
public:
    static std::string readClipboardText();
    static void writeClipboardText(std::string_view utf8Text);
    static Theme detectSystemTheme();
    static bool detectReducedMotion();
    static bool enableDpiAwareness();
    static float getDpiScale(void* nativeWindowHandle);
    static bool setTitleBarVisible(void* nativeWindowHandle, bool visible);
    static bool applyWindowAppearance(
        void* nativeWindowHandle,
        WindowBackdrop backdrop = WindowBackdrop::Mica,
        bool darkTitleBar = true,
        bool roundedCorners = true);
    static bool attachWindowHook(void* nativeWindowHandle, Context* context);
    static void detachWindowHook(void* nativeWindowHandle);
    static bool handleWindowMessage(
        void* nativeWindowHandle,
        uint32_t message,
        uint64_t wParam,
        int64_t lParam,
        Context& context,
        int64_t& outResult);
    static void setImeCursorRect(void* nativeWindowHandle, const Rect& caretRect);
    static void startWindowDrag(void* nativeWindowHandle);
    static void minimizeWindow(void* nativeWindowHandle);
    static void toggleMaximizeWindow(void* nativeWindowHandle);
    static void closeWindow(void* nativeWindowHandle);
    static std::string openFileDialog(
        void* nativeWindowHandle,
        std::string_view title,
        std::string_view filter,
        std::string_view defaultPath);
    static std::string saveFileDialog(
        void* nativeWindowHandle,
        std::string_view title,
        std::string_view filter,
        std::string_view defaultPath);
    static std::string pickFolderDialog(
        void* nativeWindowHandle,
        std::string_view title,
        std::string_view defaultPath);
    static bool showMessageDialog(
        void* nativeWindowHandle,
        std::string_view title,
        std::string_view message,
        int buttonsMode);
};
}
