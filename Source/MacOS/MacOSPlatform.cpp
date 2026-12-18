#include "MacOS/MacOSPlatform.h"

#if defined(__APPLE__)
#include <array>
#include <cstdio>
#include <objc/message.h>
#include <objc/runtime.h>
#endif

namespace holo {
#if defined(__APPLE__)
namespace {
std::string runMacCommand(const char* cmd) {
    FILE* pipe = popen(cmd, "r");
    if (pipe == nullptr) {
        return std::string();
    }
    std::string out;
    std::array<char, 256> buf{};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
        out.append(buf.data());
    }
    pclose(pipe);
    return out;
}

id resolveNsWindow(void* handle) {
    if (handle == nullptr) {
        return nullptr;
    }
    return static_cast<id>(handle);
}

void sendVoidSelector(id obj, const char* selName) {
    if (obj == nullptr) {
        return;
    }
    const auto fn = reinterpret_cast<void (*)(id, SEL)>(objc_msgSend);
    fn(obj, sel_registerName(selName));
}
}
#endif

std::string MacOSPlatform::readClipboardText() {
#if defined(__APPLE__)
    return runMacCommand("pbpaste 2>/dev/null");
#else
    return std::string();
#endif
}

void MacOSPlatform::writeClipboardText(std::string_view utf8Text) {
#if defined(__APPLE__)
    FILE* pipe = popen("pbcopy 2>/dev/null", "w");
    if (pipe != nullptr) {
        if (!utf8Text.empty()) {
            std::fwrite(utf8Text.data(), 1, utf8Text.size(), pipe);
        }
        pclose(pipe);
    }
#else
    (void)utf8Text;
#endif
}

Theme MacOSPlatform::detectSystemTheme() {
#if defined(__APPLE__)
    const std::string style = runMacCommand("defaults read -g AppleInterfaceStyle 2>/dev/null");
    return style.find("Dark") != std::string::npos ? Theme::Dark : Theme::Light;
#else
    return Theme::Dark;
#endif
}

bool MacOSPlatform::detectReducedMotion() {
#if defined(__APPLE__)
    const std::string val = runMacCommand(
        "defaults read com.apple.universalaccess reduceMotion 2>/dev/null");
    return val.find('1') != std::string::npos;
#else
    return false;
#endif
}

float MacOSPlatform::getDpiScale(void* nativeWindowHandle) {
#if defined(__APPLE__)
    id win = resolveNsWindow(nativeWindowHandle);
    if (win != nullptr) {
        const auto getScale = reinterpret_cast<double (*)(id, SEL)>(objc_msgSend);
        const double scale = getScale(win, sel_registerName("backingScaleFactor"));
        if (scale >= 1.0 && scale <= 4.0) {
            return static_cast<float>(scale);
        }
    }
#else
    (void)nativeWindowHandle;
#endif
    return 1.0f;
}

bool MacOSPlatform::setTitleBarVisible(void* nativeWindowHandle, bool visible) {
#if defined(__APPLE__)
    id win = resolveNsWindow(nativeWindowHandle);
    if (win == nullptr) {
        return false;
    }
    const auto setBool = reinterpret_cast<void (*)(id, SEL, BOOL)>(objc_msgSend);
    const auto setInt = reinterpret_cast<void (*)(id, SEL, long)>(objc_msgSend);
    const auto getMask = reinterpret_cast<unsigned long (*)(id, SEL)>(objc_msgSend);
    const auto setMask = reinterpret_cast<void (*)(id, SEL, unsigned long)>(objc_msgSend);
    setBool(win, sel_registerName("setTitlebarAppearsTransparent:"), visible ? NO : YES);
    setInt(win, sel_registerName("setTitleVisibility:"), visible ? 0L : 1L);
    unsigned long mask = getMask(win, sel_registerName("styleMask"));
    constexpr unsigned long kFullSizeContentView = 1UL << 15;
    if (visible) {
        mask &= ~kFullSizeContentView;
    } else {
        mask |= kFullSizeContentView;
    }
    setMask(win, sel_registerName("setStyleMask:"), mask);
    return true;
#else
    (void)nativeWindowHandle;
    (void)visible;
    return false;
#endif
}

void MacOSPlatform::startWindowDrag(void* nativeWindowHandle) {
#if defined(__APPLE__)
    id win = resolveNsWindow(nativeWindowHandle);
    if (win == nullptr) {
        return;
    }
    const Class nsAppCls = objc_getClass("NSApplication");
    if (nsAppCls == nullptr) {
        return;
    }
    const auto sharedFn = reinterpret_cast<id (*)(Class, SEL)>(objc_msgSend);
    id app = sharedFn(nsAppCls, sel_registerName("sharedApplication"));
    if (app != nullptr) {
        const auto curEvFn = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend);
        id ev = curEvFn(app, sel_registerName("currentEvent"));
        if (ev != nullptr) {
            const auto dragFn = reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend);
            dragFn(win, sel_registerName("performWindowDragWithEvent:"), ev);
        }
    }
#else
    (void)nativeWindowHandle;
#endif
}

void MacOSPlatform::minimizeWindow(void* nativeWindowHandle) {
#if defined(__APPLE__)
    if (id win = resolveNsWindow(nativeWindowHandle)) {
        const auto fn = reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend);
        fn(win, sel_registerName("miniaturize:"), nullptr);
    }
#else
    (void)nativeWindowHandle;
#endif
}

void MacOSPlatform::toggleMaximizeWindow(void* nativeWindowHandle) {
#if defined(__APPLE__)
    if (id win = resolveNsWindow(nativeWindowHandle)) {
        const auto fn = reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend);
        fn(win, sel_registerName("zoom:"), nullptr);
    }
#else
    (void)nativeWindowHandle;
#endif
}

void MacOSPlatform::closeWindow(void* nativeWindowHandle) {
#if defined(__APPLE__)
    if (id win = resolveNsWindow(nativeWindowHandle)) {
        sendVoidSelector(win, "performClose:");
    }
#else
    (void)nativeWindowHandle;
#endif
}

std::string MacOSPlatform::openFileDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
    (void)nativeWindowHandle;
    (void)filter;
    (void)defaultPath;
#if defined(__APPLE__)
    std::string cmd = "osascript -e 'POSIX path of (choose file";
    if (!title.empty()) {
        cmd += " with prompt \"";
        cmd += title;
        cmd += "\"";
    }
    cmd += ")' 2>/dev/null";
    std::string out = runMacCommand(cmd.c_str());
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    return out;
#else
    (void)title;
    return std::string();
#endif
}

std::string MacOSPlatform::saveFileDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
    (void)nativeWindowHandle;
    (void)filter;
    (void)defaultPath;
#if defined(__APPLE__)
    std::string cmd = "osascript -e 'POSIX path of (choose file name";
    if (!title.empty()) {
        cmd += " with prompt \"";
        cmd += title;
        cmd += "\"";
    }
    cmd += ")' 2>/dev/null";
    std::string out = runMacCommand(cmd.c_str());
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    return out;
#else
    (void)title;
    return std::string();
#endif
}

std::string MacOSPlatform::pickFolderDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view defaultPath) {
    (void)nativeWindowHandle;
    (void)defaultPath;
#if defined(__APPLE__)
    std::string cmd = "osascript -e 'POSIX path of (choose folder";
    if (!title.empty()) {
        cmd += " with prompt \"";
        cmd += title;
        cmd += "\"";
    }
    cmd += ")' 2>/dev/null";
    std::string out = runMacCommand(cmd.c_str());
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) {
        out.pop_back();
    }
    return out;
#else
    (void)title;
    return std::string();
#endif
}

bool MacOSPlatform::showMessageDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view message,
    int buttonsMode) {
    (void)nativeWindowHandle;
    (void)title;
    (void)message;
    (void)buttonsMode;
    return false;
}

void MacOSPlatform::syncAccessibility(
    void* nativeWindowHandle,
    std::span<const AccessibleNode> nodes,
    float effectiveScale) {
    (void)effectiveScale;
#if defined(__APPLE__)
    id nsWin = resolveNsWindow(nativeWindowHandle);
    if (nsWin == nullptr || nodes.empty()) {
        return;
    }
    const auto setBoolSel = reinterpret_cast<void (*)(id, SEL, bool)>(objc_msgSend);
    setBoolSel(nsWin, sel_registerName("setAccessibilityElement:"), true);
#else
    (void)nativeWindowHandle;
    (void)nodes;
#endif
}
}
