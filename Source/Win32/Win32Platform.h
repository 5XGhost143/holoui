#pragma once

#include "Style/Theme.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace holo {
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
    static bool applyWindowAppearance(
        void* nativeWindowHandle,
        WindowBackdrop backdrop = WindowBackdrop::Mica,
        bool darkTitleBar = true,
        bool roundedCorners = true);
    static void startWindowDrag(void* nativeWindowHandle);
    static void minimizeWindow(void* nativeWindowHandle);
    static void toggleMaximizeWindow(void* nativeWindowHandle);
    static void closeWindow(void* nativeWindowHandle);
};
}
