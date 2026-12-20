#include "Linux/LinuxPlatform.h"

#if defined(__linux__)
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sys/wait.h>
#include <vector>
#endif

namespace holo {
#if defined(__linux__)
namespace {
using XDisplay = void;
using XWindow = unsigned long;
using XAtom = unsigned long;

template <typename Fn>
void loadDynamicSymbol(void* lib, const char* name, Fn& outFn) {
    void* sym = dlsym(lib, name);
    std::memcpy(&outFn, &sym, sizeof(outFn));
}

struct X11Api {
    void* lib = nullptr;
    XDisplay* (*openDisplay)(const char*) = nullptr;
    int (*closeDisplay)(XDisplay*) = nullptr;
    XAtom (*internAtom)(XDisplay*, const char*, int) = nullptr;
    int (*sendEvent)(XDisplay*, XWindow, int, long, void*) = nullptr;
    int (*changeProperty)(
        XDisplay*,
        XWindow,
        XAtom,
        XAtom,
        int,
        int,
        const unsigned char*,
        int) = nullptr;
    int (*queryPointer)(
        XDisplay*,
        XWindow,
        XWindow*,
        XWindow*,
        int*,
        int*,
        int*,
        int*,
        unsigned int*) = nullptr;
    int (*ungrabPointer)(XDisplay*, unsigned long) = nullptr;
    int (*flush)(XDisplay*) = nullptr;
    int (*defaultScreen)(XDisplay*) = nullptr;
    XWindow (*rootWindow)(XDisplay*, int) = nullptr;

    bool load() {
        if (lib != nullptr) {
            return openDisplay != nullptr;
        }
        lib = dlopen("libX11.so.6", RTLD_LAZY);
        if (lib == nullptr) {
            return false;
        }
        loadDynamicSymbol(lib, "XOpenDisplay", openDisplay);
        loadDynamicSymbol(lib, "XCloseDisplay", closeDisplay);
        loadDynamicSymbol(lib, "XInternAtom", internAtom);
        loadDynamicSymbol(lib, "XSendEvent", sendEvent);
        loadDynamicSymbol(lib, "XChangeProperty", changeProperty);
        loadDynamicSymbol(lib, "XQueryPointer", queryPointer);
        loadDynamicSymbol(lib, "XUngrabPointer", ungrabPointer);
        loadDynamicSymbol(lib, "XFlush", flush);
        loadDynamicSymbol(lib, "XDefaultScreen", defaultScreen);
        loadDynamicSymbol(lib, "XRootWindow", rootWindow);
        return openDisplay != nullptr && closeDisplay != nullptr && internAtom != nullptr &&
            sendEvent != nullptr && flush != nullptr;
    }
};

std::string escapeShellSingleQuoted(std::string_view value) {
    std::string out;
    out.reserve(value.size() + 2u);
    out.push_back('\'');
    for (char ch : value) {
        if (ch == '\'') {
            out += "'\\''";
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('\'');
    return out;
}

std::string runCommandRead(const char* command) {
    FILE* pipe = popen(command, "r");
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

bool runCommandSucceeded(const char* command) {
    FILE* pipe = popen(command, "r");
    if (pipe == nullptr) {
        return false;
    }
    std::array<char, 64> buf{};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
    }
    const int status = pclose(pipe);
    return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void trimTrailingNewlines(std::string& value) {
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) {
        value.pop_back();
    }
}

bool containsLower(std::string_view hay, std::string_view needle) {
    if (needle.empty() || hay.size() < needle.size()) {
        return false;
    }
    for (size_t i = 0; i + needle.size() <= hay.size(); i++) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); j++) {
            const unsigned char a = static_cast<unsigned char>(hay[i + j]);
            const unsigned char b = static_cast<unsigned char>(needle[j]);
            if (std::tolower(a) != std::tolower(b)) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

void appendDialogFilterArg(std::string& cmd, std::string_view filter) {
    if (filter.empty()) {
        return;
    }
    cmd += " --file-filter=";
    cmd += escapeShellSingleQuoted(filter);
}

XDisplay* openX11Display(X11Api& x11) {
    if (std::getenv("DISPLAY") == nullptr) {
        return nullptr;
    }
    if (!x11.load()) {
        return nullptr;
    }
    return x11.openDisplay(nullptr);
}

void sendNetWmClientMessageOnDisplay(
    X11Api& x11,
    XDisplay* display,
    void* nativeWindowHandle,
    const char* atomName,
    long d0,
    long d1,
    long d2,
    long d3,
    long d4) {
    const XWindow win = static_cast<XWindow>(reinterpret_cast<uintptr_t>(nativeWindowHandle));
    const XWindow root = x11.rootWindow != nullptr && x11.defaultScreen != nullptr
        ? x11.rootWindow(display, x11.defaultScreen(display))
        : 0;
    const XAtom msgAtom = x11.internAtom(display, atomName, 0);
    if (root == 0 || msgAtom == 0) {
        return;
    }
    struct ClientMessagePayload {
        int type = 33;
        unsigned long serial = 0;
        int sendEventFlag = 1;
        XDisplay* display = nullptr;
        XWindow window = 0;
        XAtom messageType = 0;
        int format = 32;
        long data[5]{};
        long pad[16]{};
    };
    ClientMessagePayload ev{};
    ev.display = display;
    ev.window = win;
    ev.messageType = msgAtom;
    ev.data[0] = d0;
    ev.data[1] = d1;
    ev.data[2] = d2;
    ev.data[3] = d3;
    ev.data[4] = d4;
    x11.sendEvent(display, root, 0, (1L << 20) | (1L << 19), &ev);
    x11.flush(display);
}

void sendNetWmClientMessage(
    void* nativeWindowHandle,
    const char* atomName,
    long d0,
    long d1,
    long d2,
    long d3,
    long d4) {
    if (nativeWindowHandle == nullptr) {
        return;
    }
    static X11Api x11;
    XDisplay* display = openX11Display(x11);
    if (display == nullptr) {
        return;
    }
    sendNetWmClientMessageOnDisplay(x11, display, nativeWindowHandle, atomName, d0, d1, d2, d3, d4);
    x11.closeDisplay(display);
}
}
#endif

bool LinuxPlatform::isWaylandSession() {
#if defined(__linux__)
    const char* wlDisplay = std::getenv("WAYLAND_DISPLAY");
    if (wlDisplay != nullptr && wlDisplay[0] != '\0') {
        return true;
    }
    const char* sessionType = std::getenv("XDG_SESSION_TYPE");
    return sessionType != nullptr && containsLower(sessionType, "wayland");
#else
    return false;
#endif
}

bool LinuxPlatform::isX11Session() {
#if defined(__linux__)
    const char* display = std::getenv("DISPLAY");
    return display != nullptr && display[0] != '\0';
#else
    return false;
#endif
}

std::string LinuxPlatform::readClipboardText() {
#if defined(__linux__)
    if (isWaylandSession()) {
        std::string wl = runCommandRead("wl-paste --no-newline 2>/dev/null");
        if (!wl.empty()) {
            return wl;
        }
    }
    return runCommandRead("xclip -selection clipboard -o 2>/dev/null");
#else
    return std::string();
#endif
}

void LinuxPlatform::writeClipboardText(std::string_view utf8Text) {
#if defined(__linux__)
    const char* cmd = isWaylandSession()
        ? "wl-copy 2>/dev/null"
        : "xclip -selection clipboard -i 2>/dev/null";
    FILE* pipe = popen(cmd, "w");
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

Theme LinuxPlatform::detectSystemTheme() {
#if defined(__linux__)
    const char* gtkTheme = std::getenv("GTK_THEME");
    if (gtkTheme != nullptr) {
        if (containsLower(gtkTheme, "dark")) {
            return Theme::Dark;
        }
        if (containsLower(gtkTheme, "light")) {
            return Theme::Light;
        }
    }
    const std::string gsetting = runCommandRead(
        "gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null");
    if (containsLower(gsetting, "prefer-light") || containsLower(gsetting, "default")) {
        return Theme::Light;
    }
#endif
    return Theme::Dark;
}

bool LinuxPlatform::detectReducedMotion() {
#if defined(__linux__)
    const std::string gsetting = runCommandRead(
        "gsettings get org.gnome.desktop.interface enable-animations 2>/dev/null");
    if (containsLower(gsetting, "false")) {
        return true;
    }
#endif
    return false;
}

float LinuxPlatform::getDpiScale(void* nativeWindowHandle) {
#if defined(__linux__)
    (void)nativeWindowHandle;
    if (const char* gdk = std::getenv("GDK_SCALE")) {
        const float parsed = std::strtof(gdk, nullptr);
        if (parsed >= 0.5f && parsed <= 4.0f) {
            return parsed;
        }
    }
    if (const char* qt = std::getenv("QT_SCALE_FACTOR")) {
        const float parsed = std::strtof(qt, nullptr);
        if (parsed >= 0.5f && parsed <= 4.0f) {
            return parsed;
        }
    }
#else
    (void)nativeWindowHandle;
#endif
    return 1.0f;
}

bool LinuxPlatform::setTitleBarVisible(void* nativeWindowHandle, bool visible) {
#if defined(__linux__)
    if (nativeWindowHandle == nullptr) {
        return false;
    }
    static X11Api x11;
    if (!x11.load() || x11.changeProperty == nullptr) {
        return false;
    }
    XDisplay* display = openX11Display(x11);
    if (display == nullptr) {
        return false;
    }
    const XWindow win = static_cast<XWindow>(reinterpret_cast<uintptr_t>(nativeWindowHandle));
    const XAtom motifHints = x11.internAtom(display, "_MOTIF_WM_HINTS", 0);
    if (motifHints != 0) {
        struct MotifHints {
            unsigned long flags = 2;
            unsigned long functions = 0;
            unsigned long decorations = 0;
            long inputMode = 0;
            unsigned long status = 0;
        };
        MotifHints hints{};
        hints.decorations = visible ? 1UL : 0UL;
        x11.changeProperty(
            display,
            win,
            motifHints,
            motifHints,
            32,
            0,
            reinterpret_cast<const unsigned char*>(&hints),
            5);
        x11.flush(display);
        x11.closeDisplay(display);
        return true;
    }
    x11.closeDisplay(display);
#else
    (void)nativeWindowHandle;
    (void)visible;
#endif
    return false;
}

void LinuxPlatform::startWindowDrag(void* nativeWindowHandle) {
#if defined(__linux__)
    if (nativeWindowHandle == nullptr) {
        return;
    }
    static X11Api x11;
    XDisplay* display = openX11Display(x11);
    if (display == nullptr) {
        return;
    }
    int rootX = 0;
    int rootY = 0;
    if (x11.queryPointer != nullptr && x11.rootWindow != nullptr && x11.defaultScreen != nullptr) {
        const XWindow root = x11.rootWindow(display, x11.defaultScreen(display));
        XWindow rootRet = 0;
        XWindow childRet = 0;
        int winX = 0;
        int winY = 0;
        unsigned int mask = 0;
        x11.queryPointer(display, root, &rootRet, &childRet, &rootX, &rootY, &winX, &winY, &mask);
    }
    if (x11.ungrabPointer != nullptr) {
        x11.ungrabPointer(display, 0UL);
    }
    sendNetWmClientMessageOnDisplay(
        x11,
        display,
        nativeWindowHandle,
        "_NET_WM_MOVERESIZE",
        static_cast<long>(rootX),
        static_cast<long>(rootY),
        8,
        1,
        1);
    x11.closeDisplay(display);
#else
    (void)nativeWindowHandle;
#endif
}

void LinuxPlatform::minimizeWindow(void* nativeWindowHandle) {
#if defined(__linux__)
    if (nativeWindowHandle == nullptr) {
        return;
    }
    static X11Api x11;
    XDisplay* display = openX11Display(x11);
    if (display == nullptr) {
        return;
    }
    using XIconifyFn = int (*)(XDisplay*, XWindow, int);
    XIconifyFn iconify = nullptr;
    loadDynamicSymbol(x11.lib, "XIconifyWindow", iconify);
    if (iconify != nullptr && x11.defaultScreen != nullptr) {
        const XWindow win = static_cast<XWindow>(reinterpret_cast<uintptr_t>(nativeWindowHandle));
        iconify(display, win, x11.defaultScreen(display));
        x11.flush(display);
    }
    x11.closeDisplay(display);
#else
    (void)nativeWindowHandle;
#endif
}

void LinuxPlatform::toggleMaximizeWindow(void* nativeWindowHandle) {
#if defined(__linux__)
    if (nativeWindowHandle == nullptr) {
        return;
    }
    static X11Api x11;
    XDisplay* display = openX11Display(x11);
    if (display == nullptr) {
        return;
    }
    const long maxH = static_cast<long>(x11.internAtom(display, "_NET_WM_STATE_MAXIMIZED_HORZ", 0));
    const long maxV = static_cast<long>(x11.internAtom(display, "_NET_WM_STATE_MAXIMIZED_VERT", 0));
    sendNetWmClientMessageOnDisplay(x11, display, nativeWindowHandle, "_NET_WM_STATE", 2, maxH, maxV, 1, 0);
    x11.closeDisplay(display);
#else
    (void)nativeWindowHandle;
#endif
}

void LinuxPlatform::closeWindow(void* nativeWindowHandle) {
#if defined(__linux__)
    sendNetWmClientMessage(nativeWindowHandle, "_NET_CLOSE_WINDOW", 0, 1, 0, 0, 0);
#else
    (void)nativeWindowHandle;
#endif
}

std::string LinuxPlatform::openFileDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
    (void)nativeWindowHandle;
#if defined(__linux__)
    std::string cmd = "zenity --file-selection";
    if (!title.empty()) {
        cmd += " --title=";
        cmd += escapeShellSingleQuoted(title);
    }
    if (!defaultPath.empty()) {
        cmd += " --filename=";
        cmd += escapeShellSingleQuoted(defaultPath);
    }
    appendDialogFilterArg(cmd, filter);
    cmd += " 2>/dev/null";
    std::string out = runCommandRead(cmd.c_str());
    trimTrailingNewlines(out);
    return out;
#else
    (void)title;
    (void)filter;
    (void)defaultPath;
    return std::string();
#endif
}

std::string LinuxPlatform::saveFileDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
    (void)nativeWindowHandle;
#if defined(__linux__)
    std::string cmd = "zenity --file-selection --save --confirm-overwrite";
    if (!title.empty()) {
        cmd += " --title=";
        cmd += escapeShellSingleQuoted(title);
    }
    if (!defaultPath.empty()) {
        cmd += " --filename=";
        cmd += escapeShellSingleQuoted(defaultPath);
    }
    appendDialogFilterArg(cmd, filter);
    cmd += " 2>/dev/null";
    std::string out = runCommandRead(cmd.c_str());
    trimTrailingNewlines(out);
    return out;
#else
    (void)title;
    (void)filter;
    (void)defaultPath;
    return std::string();
#endif
}

std::string LinuxPlatform::pickFolderDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view defaultPath) {
    (void)nativeWindowHandle;
#if defined(__linux__)
    std::string cmd = "zenity --file-selection --directory";
    if (!title.empty()) {
        cmd += " --title=";
        cmd += escapeShellSingleQuoted(title);
    }
    if (!defaultPath.empty()) {
        cmd += " --filename=";
        cmd += escapeShellSingleQuoted(defaultPath);
    }
    cmd += " 2>/dev/null";
    std::string out = runCommandRead(cmd.c_str());
    trimTrailingNewlines(out);
    return out;
#else
    (void)title;
    (void)defaultPath;
    return std::string();
#endif
}

bool LinuxPlatform::showMessageDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view message,
    int buttonsMode) {
    (void)nativeWindowHandle;
#if defined(__linux__)
    std::string cmd = "zenity";
    if (buttonsMode == 0) {
        cmd += " --info";
    } else if (buttonsMode == 1) {
        cmd += " --question --ok-label=OK --cancel-label=Cancel";
    } else {
        cmd += " --question";
    }
    if (!title.empty()) {
        cmd += " --title=";
        cmd += escapeShellSingleQuoted(title);
    }
    if (!message.empty()) {
        cmd += " --text=";
        cmd += escapeShellSingleQuoted(message);
    }
    cmd += " 2>/dev/null";
    return runCommandSucceeded(cmd.c_str());
#else
    (void)title;
    (void)message;
    (void)buttonsMode;
    return false;
#endif
}

void LinuxPlatform::syncAccessibility(
    void* nativeWindowHandle,
    std::span<const AccessibleNode> nodes,
    float effectiveScale) {
    (void)nativeWindowHandle;
    (void)effectiveScale;
#if defined(__linux__)
    static void* dbusLib = dlopen("libdbus-1.so.3", RTLD_LAZY);
    if (dbusLib == nullptr || nodes.empty()) {
        return;
    }
    using DbusBusGetFn = void* (*)(int, void*);
    static DbusBusGetFn busGet = nullptr;
    static bool busLoaded = false;
    if (!busLoaded) {
        busLoaded = true;
        loadDynamicSymbol(dbusLib, "dbus_bus_get", busGet);
    }
    if (busGet != nullptr) {
        (void)busGet(0, nullptr);
    }
#else
    (void)nodes;
#endif
}
}
