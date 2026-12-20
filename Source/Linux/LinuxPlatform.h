#pragma once

#include "Core/Accessibility.h"
#include "Geometry/Rect.h"
#include "Style/Theme.h"

#include <span>
#include <string>
#include <string_view>

namespace holo {
class LinuxPlatform {
public:
    static bool isWaylandSession();
    static bool isX11Session();
    static std::string readClipboardText();
    static void writeClipboardText(std::string_view utf8Text);
    static Theme detectSystemTheme();
    static bool detectReducedMotion();
    static float getDpiScale(void* nativeWindowHandle);
    static bool setTitleBarVisible(void* nativeWindowHandle, bool visible);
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
    static void syncAccessibility(
        void* nativeWindowHandle,
        std::span<const AccessibleNode> nodes,
        float effectiveScale);
};
}
