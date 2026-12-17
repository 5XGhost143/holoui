#include "Win32/Win32Platform.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <cstring>
#include <vector>
#endif

namespace holo {
#if defined(_WIN32)
namespace {
constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr DWORD kDwmwaSystemBackdropType = 38;
constexpr DWORD kDwmsbtNone = 1;
constexpr DWORD kDwmsbtMainWindow = 2;
constexpr DWORD kDwmsbtTransientWindow = 3;
constexpr DWORD kDwmsbtTabbedWindow = 4;
constexpr DWORD kDwmwcpRound = 2;
constexpr DWORD kDwmwcpDefault = 0;

using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);

std::string utf16ToUtf8(const wchar_t* wide) {
    if (wide == nullptr || wide[0] == L'\0') {
        return std::string();
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) {
        return std::string();
    }
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring utf8ToUtf16(std::string_view utf8) {
    if (utf8.empty()) {
        return std::wstring();
    }
    const int needed = MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        nullptr,
        0);
    if (needed <= 0) {
        return std::wstring();
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}
}
#endif

std::string Win32Platform::readClipboardText() {
#if defined(_WIN32)
    if (!OpenClipboard(nullptr)) {
        return std::string();
    }
    std::string result;
    HANDLE dataHandle = GetClipboardData(CF_UNICODETEXT);
    if (dataHandle != nullptr) {
        const auto* widePtr = static_cast<const wchar_t*>(GlobalLock(dataHandle));
        if (widePtr != nullptr) {
            result = utf16ToUtf8(widePtr);
            GlobalUnlock(dataHandle);
        }
    }
    CloseClipboard();
    return result;
#else
    return std::string();
#endif
}

void Win32Platform::writeClipboardText(std::string_view utf8Text) {
#if defined(_WIN32)
    const std::wstring wide = utf8ToUtf16(utf8Text);
    if (!OpenClipboard(nullptr)) {
        return;
    }
    EmptyClipboard();
    const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem != nullptr) {
        void* dst = GlobalLock(mem);
        if (dst != nullptr) {
            std::memcpy(dst, wide.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
#else
    (void)utf8Text;
#endif
}

Theme Win32Platform::detectSystemTheme() {
#if defined(_WIN32)
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LONG status = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",
        RRF_RT_REG_DWORD,
        nullptr,
        &value,
        &size);
    if (status == ERROR_SUCCESS) {
        return value != 0 ? Theme::Light : Theme::Dark;
    }
#endif
    return Theme::Dark;
}

bool Win32Platform::detectReducedMotion() {
#if defined(_WIN32)
    BOOL animationsEnabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled, 0)) {
        return animationsEnabled == FALSE;
    }
#endif
    return false;
}

bool Win32Platform::applyWindowAppearance(
    void* nativeWindowHandle,
    WindowBackdrop backdrop,
    bool darkTitleBar,
    bool roundedCorners) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return false;
    }
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm == nullptr) {
        return false;
    }
    const auto setAttr = reinterpret_cast<DwmSetWindowAttributeFn>(
        reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
    if (setAttr == nullptr) {
        FreeLibrary(dwm);
        return false;
    }

    const BOOL darkValue = darkTitleBar ? TRUE : FALSE;
    setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &darkValue, sizeof(darkValue));

    const DWORD cornerPref = roundedCorners ? kDwmwcpRound : kDwmwcpDefault;
    setAttr(hwnd, kDwmwaWindowCornerPreference, &cornerPref, sizeof(cornerPref));

    DWORD backdropMode = kDwmsbtNone;
    if (backdrop == WindowBackdrop::Mica) {
        backdropMode = kDwmsbtMainWindow;
    } else if (backdrop == WindowBackdrop::Acrylic) {
        backdropMode = kDwmsbtTransientWindow;
    } else if (backdrop == WindowBackdrop::Tabbed) {
        backdropMode = kDwmsbtTabbedWindow;
    }
    setAttr(hwnd, kDwmwaSystemBackdropType, &backdropMode, sizeof(backdropMode));
    FreeLibrary(dwm);
    return true;
#else
    (void)nativeWindowHandle;
    (void)backdrop;
    (void)darkTitleBar;
    (void)roundedCorners;
    return false;
#endif
}

void Win32Platform::startWindowDrag(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd != nullptr) {
        ReleaseCapture();
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
#else
    (void)nativeWindowHandle;
#endif
}

void Win32Platform::minimizeWindow(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd != nullptr) {
        ShowWindow(hwnd, SW_MINIMIZE);
    }
#else
    (void)nativeWindowHandle;
#endif
}

void Win32Platform::toggleMaximizeWindow(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd != nullptr) {
        ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    }
#else
    (void)nativeWindowHandle;
#endif
}

void Win32Platform::closeWindow(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd != nullptr) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
#else
    (void)nativeWindowHandle;
#endif
}
}
