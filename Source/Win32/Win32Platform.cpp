#include "Win32/Win32Platform.h"
#include "Win32/Win32Accessibility.h"
#include "Core/Context.h"

#include <algorithm>
#include <cmath>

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
constexpr wchar_t kPropContext[] = L"HoloUI_ContextPtr";
constexpr wchar_t kPropOldProc[] = L"HoloUI_OldWndProc";
constexpr wchar_t kPropStyleBackup[] = L"HoloUI_OrigStyle";
constexpr DWORD kHoloGcsCompStr = 0x0008;
constexpr DWORD kHoloGcsCursorPos = 0x0080;
constexpr DWORD kHoloCfsCandidatePos = 0x0040;
constexpr int kResizeBorderPx = 4;

struct HoloMargins {
    int cxLeftWidth = 0;
    int cxRightWidth = 0;
    int cyTopHeight = 0;
    int cyBottomHeight = 0;
};

struct HoloCandidateForm {
    DWORD dwIndex = 0;
    DWORD dwStyle = 0;
    POINT ptCurrentPos{};
    RECT rcArea{};
};

using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
using DwmExtendFrameIntoClientAreaFn = HRESULT(WINAPI*)(HWND, const HoloMargins*);
using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(HANDLE);
using SetProcessDpiAwareFn = BOOL(WINAPI*)();
using ImmGetContextFn = HANDLE(WINAPI*)(HWND);
using ImmReleaseContextFn = BOOL(WINAPI*)(HWND, HANDLE);
using ImmGetCompositionStringWFn = LONG(WINAPI*)(HANDLE, DWORD, LPVOID, DWORD);
using ImmSetCandidateWindowFn = BOOL(WINAPI*)(HANDLE, const HoloCandidateForm*);
using DragAcceptFilesFn = VOID(WINAPI*)(HWND, BOOL);
using DragQueryFileWFn = UINT(WINAPI*)(HANDLE, UINT, LPWSTR, UINT);
using DragFinishFn = VOID(WINAPI*)(HANDLE);

constexpr uint32_t kMsgDropFiles = 0x0233u;
constexpr uint32_t kMsgPointerUpdate = 0x0245u;
constexpr uint32_t kMsgPointerDown = 0x0246u;
constexpr uint32_t kMsgPointerUp = 0x0247u;

struct HoloPointerInfo {
    DWORD pointerType = 0;
    UINT32 pointerId = 0;
    UINT32 frameId = 0;
    UINT32 pointerFlags = 0;
    HANDLE sourceDevice = nullptr;
    HWND hwndTarget = nullptr;
    POINT ptPixelLocation{};
    POINT ptHimetricLocation{};
    POINT ptPixelLocationRaw{};
    POINT ptHimetricLocationRaw{};
    DWORD dwTime = 0;
    UINT32 historyCount = 0;
    INT32 inputData = 0;
    DWORD dwKeyStates = 0;
    UINT64 performanceCount = 0;
    INT32 buttonChangeType = 0;
};

using GetPointerInfoFn = BOOL(WINAPI*)(UINT32, HoloPointerInfo*);

int unpackX(int64_t lParam) {
    return static_cast<int>(static_cast<int16_t>(static_cast<uint64_t>(lParam) & 0xFFFFu));
}

int unpackY(int64_t lParam) {
    return static_cast<int>(static_cast<int16_t>((static_cast<uint64_t>(lParam) >> 16) & 0xFFFFu));
}

LRESULT CALLBACK holoWindowSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* oldProc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPropOldProc));
    auto* ctx = static_cast<Context*>(GetPropW(hwnd, kPropContext));
    if (msg == WM_NCDESTROY) {
        Win32Accessibility::detachWindow(hwnd);
        RemovePropW(hwnd, kPropContext);
        RemovePropW(hwnd, kPropOldProc);
        RemovePropW(hwnd, kPropStyleBackup);
        if (oldProc != nullptr) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oldProc));
            return CallWindowProcW(oldProc, hwnd, msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    if (ctx != nullptr) {
        int64_t handledResult = 0;
        if (Win32Platform::handleWindowMessage(
                hwnd,
                static_cast<uint32_t>(msg),
                static_cast<uint64_t>(wParam),
                static_cast<int64_t>(lParam),
                *ctx,
                handledResult)) {
            return static_cast<LRESULT>(handledResult);
        }
    }

    if (oldProc != nullptr) {
        return CallWindowProcW(oldProc, hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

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

bool Win32Platform::enableDpiAwareness() {
#if defined(_WIN32)
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr) {
        const auto setCtx = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
        if (setCtx != nullptr) {
            HANDLE perMonitorV2 = reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4));
            if (setCtx(perMonitorV2)) {
                return true;
            }
        }
        const auto setLegacy = reinterpret_cast<SetProcessDpiAwareFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDPIAware")));
        if (setLegacy != nullptr && setLegacy()) {
            return true;
        }
    }
#endif
    return false;
}

float Win32Platform::getDpiScale(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr && hwnd != nullptr) {
        const auto getDpi = reinterpret_cast<GetDpiForWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForWindow")));
        if (getDpi != nullptr) {
            const UINT dpi = getDpi(hwnd);
            if (dpi > 0) {
                return static_cast<float>(dpi) / 96.0f;
            }
        }
    }
#else
    (void)nativeWindowHandle;
#endif
    return 1.0f;
}

bool Win32Platform::setTitleBarVisible(void* nativeWindowHandle, bool visible) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return false;
    }

    if (GetPropW(hwnd, kPropOldProc) == nullptr) {
        LONG_PTR origStyle = GetWindowLongPtrW(hwnd, GWL_STYLE);
        if (GetPropW(hwnd, kPropStyleBackup) == nullptr) {
            SetPropW(hwnd, kPropStyleBackup, reinterpret_cast<HANDLE>(origStyle));
        }
        const LONG_PTR backup = reinterpret_cast<LONG_PTR>(GetPropW(hwnd, kPropStyleBackup));
        if (visible) {
            SetWindowLongPtrW(hwnd, GWL_STYLE, backup | WS_CAPTION);
        } else {
            const LONG_PTR borderless = (origStyle & ~(WS_CAPTION)) | WS_THICKFRAME;
            SetWindowLongPtrW(hwnd, GWL_STYLE, borderless);
        }
    }

    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        const auto extendFrame = reinterpret_cast<DwmExtendFrameIntoClientAreaFn>(
            reinterpret_cast<void*>(GetProcAddress(dwm, "DwmExtendFrameIntoClientArea")));
        if (extendFrame != nullptr) {
            const HoloMargins margins = visible
                ? HoloMargins{0, 0, 0, 0}
                : HoloMargins{0, 0, 1, 0};
            extendFrame(hwnd, &margins);
        }
        FreeLibrary(dwm);
    }

    SetWindowPos(
        hwnd,
        nullptr,
        0,
        0,
        0,
        0,
        SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return true;
#else
    (void)nativeWindowHandle;
    (void)visible;
    return false;
#endif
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

bool Win32Platform::attachWindowHook(void* nativeWindowHandle, Context* context) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr || context == nullptr || !IsWindow(hwnd)) {
        return false;
    }
    SetPropW(hwnd, kPropContext, context);
    if (GetPropW(hwnd, kPropOldProc) == nullptr) {
        const LONG_PTR prev = SetWindowLongPtrW(
            hwnd,
            GWLP_WNDPROC,
            reinterpret_cast<LONG_PTR>(holoWindowSubclassProc));
        if (prev == 0) {
            RemovePropW(hwnd, kPropContext);
            return false;
        }
        SetPropW(hwnd, kPropOldProc, reinterpret_cast<HANDLE>(prev));
        SetWindowPos(
            hwnd,
            nullptr,
            0,
            0,
            0,
            0,
            SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (HMODULE shell32 = LoadLibraryW(L"shell32.dll")) {
        const auto acceptFiles = reinterpret_cast<DragAcceptFilesFn>(
            reinterpret_cast<void*>(GetProcAddress(shell32, "DragAcceptFiles")));
        if (acceptFiles != nullptr) {
            acceptFiles(hwnd, TRUE);
        }
        FreeLibrary(shell32);
    }
    Win32Accessibility::attachWindow(hwnd, *context);
    return true;
#else
    (void)nativeWindowHandle;
    (void)context;
    return false;
#endif
}

void Win32Platform::detachWindowHook(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return;
    }
    Win32Accessibility::detachWindow(hwnd);
    if (!IsWindow(hwnd)) {
        return;
    }
    auto* oldProc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPropOldProc));
    RemovePropW(hwnd, kPropContext);
    RemovePropW(hwnd, kPropOldProc);
    RemovePropW(hwnd, kPropStyleBackup);
    if (oldProc != nullptr) {
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oldProc));
        SetWindowPos(
            hwnd,
            nullptr,
            0,
            0,
            0,
            0,
            SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
#else
    (void)nativeWindowHandle;
#endif
}

bool Win32Platform::handleWindowMessage(
    void* nativeWindowHandle,
    uint32_t message,
    uint64_t wParam,
    int64_t lParam,
    Context& context,
    int64_t& outResult) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return false;
    }

    if (message == WM_GETOBJECT) {
        if (Win32Accessibility::handleGetObject(hwnd, wParam, lParam, context, outResult)) {
            return true;
        }
    }

    if (message == kMsgDropFiles) {
        HANDLE hDrop = reinterpret_cast<HANDLE>(static_cast<uintptr_t>(wParam));
        if (HMODULE shell32 = LoadLibraryW(L"shell32.dll")) {
            const auto queryFile = reinterpret_cast<DragQueryFileWFn>(
                reinterpret_cast<void*>(GetProcAddress(shell32, "DragQueryFileW")));
            const auto dragFinish = reinterpret_cast<DragFinishFn>(
                reinterpret_cast<void*>(GetProcAddress(shell32, "DragFinish")));
            if (queryFile != nullptr) {
                const UINT fileCount = queryFile(hDrop, 0xFFFFFFFFu, nullptr, 0);
                for (UINT i = 0; i < fileCount; i++) {
                    const UINT len = queryFile(hDrop, i, nullptr, 0);
                    if (len == 0) {
                        continue;
                    }
                    std::wstring widePath(static_cast<size_t>(len) + 1u, L'\0');
                    const UINT written = queryFile(hDrop, i, widePath.data(), len + 1u);
                    if (written > 0) {
                        widePath.resize(written);
                        context.addDroppedFile(utf16ToUtf8(widePath.c_str()));
                    }
                }
            }
            if (dragFinish != nullptr) {
                dragFinish(hDrop);
            }
            FreeLibrary(shell32);
        }
        outResult = 0;
        return true;
    }

    if (message == kMsgPointerDown || message == kMsgPointerUpdate || message == kMsgPointerUp) {
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
            const auto getPtrInfo = reinterpret_cast<GetPointerInfoFn>(
                reinterpret_cast<void*>(GetProcAddress(user32, "GetPointerInfo")));
            if (getPtrInfo != nullptr) {
                const UINT32 ptrId = static_cast<UINT32>(wParam & 0xFFFFu);
                HoloPointerInfo info{};
                if (getPtrInfo(ptrId, &info) && info.pointerType == 2u) {
                    POINT pt = info.ptPixelLocation;
                    ScreenToClient(hwnd, &pt);
                    const TouchPhase phase = message == kMsgPointerDown
                        ? TouchPhase::Began
                        : (message == kMsgPointerUp ? TouchPhase::Ended : TouchPhase::Moved);
                    context.setTouchPoint(
                        static_cast<uint64_t>(info.pointerId),
                        static_cast<float>(pt.x),
                        static_cast<float>(pt.y),
                        phase);
                }
            }
        }
    }

    if (message == WM_NCCALCSIZE && wParam != 0 && !context.isTitleBarVisible()) {
        auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(static_cast<intptr_t>(lParam));
        if (params != nullptr && IsZoomed(hwnd)) {
            const int frameX = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            const int frameY = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
            params->rgrc[0].left += frameX;
            params->rgrc[0].top += frameY;
            params->rgrc[0].right -= frameX;
            params->rgrc[0].bottom -= frameY;
        }
        outResult = 0;
        return true;
    }

    if (message == WM_GETMINMAXINFO && !context.isTitleBarVisible()) {
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (mon != nullptr && GetMonitorInfoW(mon, &mi)) {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(static_cast<intptr_t>(lParam));
            if (mmi != nullptr) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
                outResult = 0;
                return true;
            }
        }
    }

    constexpr uint32_t kMsgDpiChanged = 0x02E0u;
    if (message == kMsgDpiChanged && lParam != 0) {
        const RECT* suggested = reinterpret_cast<const RECT*>(static_cast<intptr_t>(lParam));
        SetWindowPos(
            hwnd,
            nullptr,
            suggested->left,
            suggested->top,
            suggested->right - suggested->left,
            suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        outResult = 0;
        return true;
    }

    if (message == WM_NCHITTEST && !context.isTitleBarVisible()) {
        POINT pt{unpackX(lParam), unpackY(lParam)};
        RECT winRect{};
        GetWindowRect(hwnd, &winRect);

        const float dpiScale = std::max(1.0f, getDpiScale(hwnd));
        const int resizeBorder = std::max(
            kResizeBorderPx,
            static_cast<int>(std::lround(static_cast<float>(kResizeBorderPx) * dpiScale)));
        const LONG_PTR styleFlags = GetWindowLongPtrW(hwnd, GWL_STYLE);
        if ((styleFlags & WS_THICKFRAME) != 0 && !IsZoomed(hwnd)) {
            const bool onLeft = pt.x >= winRect.left && pt.x < winRect.left + resizeBorder;
            const bool onRight = pt.x <= winRect.right && pt.x > winRect.right - resizeBorder;
            const bool onTop = pt.y >= winRect.top && pt.y < winRect.top + resizeBorder;
            const bool onBottom = pt.y <= winRect.bottom && pt.y > winRect.bottom - resizeBorder;
            if (onTop && onLeft) {
                outResult = HTTOPLEFT;
                return true;
            }
            if (onTop && onRight) {
                outResult = HTTOPRIGHT;
                return true;
            }
            if (onBottom && onLeft) {
                outResult = HTBOTTOMLEFT;
                return true;
            }
            if (onBottom && onRight) {
                outResult = HTBOTTOMRIGHT;
                return true;
            }
            if (onLeft) {
                outResult = HTLEFT;
                return true;
            }
            if (onRight) {
                outResult = HTRIGHT;
                return true;
            }
            if (onTop) {
                outResult = HTTOP;
                return true;
            }
            if (onBottom) {
                outResult = HTBOTTOM;
                return true;
            }
        }

        if (ScreenToClient(hwnd, &pt)) {
            const float uiScale = std::max(0.5f, context.effectiveScale());
            const float uiX = static_cast<float>(pt.x) / uiScale;
            const float uiY = static_cast<float>(pt.y) / uiScale;
            const WindowHitZone zone = context.hitTestWindowFrame(uiX, uiY);
            if (zone == WindowHitZone::TitleBarDrag) {
                outResult = HTCAPTION;
                return true;
            }
        }
    }

    if (message == WM_IME_STARTCOMPOSITION) {
        context.setCompositionText(std::string_view(), -1);
    } else if (message == WM_IME_ENDCOMPOSITION) {
        context.setCompositionText(std::string_view(), -1);
    } else if (message == WM_IME_COMPOSITION &&
        (static_cast<DWORD>(lParam) & kHoloGcsCompStr) != 0) {
        if (HMODULE imm = LoadLibraryW(L"imm32.dll")) {
            const auto immGetCtx = reinterpret_cast<ImmGetContextFn>(
                reinterpret_cast<void*>(GetProcAddress(imm, "ImmGetContext")));
            const auto immRelCtx = reinterpret_cast<ImmReleaseContextFn>(
                reinterpret_cast<void*>(GetProcAddress(imm, "ImmReleaseContext")));
            const auto immGetComp = reinterpret_cast<ImmGetCompositionStringWFn>(
                reinterpret_cast<void*>(GetProcAddress(imm, "ImmGetCompositionStringW")));
            if (immGetCtx != nullptr && immRelCtx != nullptr && immGetComp != nullptr) {
                if (HANDLE himc = immGetCtx(hwnd)) {
                    const LONG byteLen = immGetComp(himc, kHoloGcsCompStr, nullptr, 0);
                    if (byteLen > 0) {
                        std::wstring wide(static_cast<size_t>(byteLen) / sizeof(wchar_t), L'\0');
                        immGetComp(himc, kHoloGcsCompStr, wide.data(), static_cast<DWORD>(byteLen));
                        const int wideCur = static_cast<int>(immGetComp(himc, kHoloGcsCursorPos, nullptr, 0));
                        const std::string utf8 = utf16ToUtf8(wide.c_str());
                        int utf8Cursor = -1;
                        if (wideCur >= 0 && wideCur <= static_cast<int>(wide.size())) {
                            const std::wstring prefix = wide.substr(0, static_cast<size_t>(wideCur));
                            utf8Cursor = static_cast<int>(utf16ToUtf8(prefix.c_str()).size());
                        }
                        context.setCompositionText(utf8, utf8Cursor);
                    } else {
                        context.setCompositionText(std::string_view(), -1);
                    }
                    immRelCtx(hwnd, himc);
                }
            }
            FreeLibrary(imm);
        }
    }
#else
    (void)nativeWindowHandle;
    (void)message;
    (void)wParam;
    (void)lParam;
    (void)context;
    (void)outResult;
#endif
    return false;
}

void Win32Platform::setImeCursorRect(void* nativeWindowHandle, const Rect& caretRect) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return;
    }
    if (HMODULE imm = LoadLibraryW(L"imm32.dll")) {
        const auto immGetCtx = reinterpret_cast<ImmGetContextFn>(
            reinterpret_cast<void*>(GetProcAddress(imm, "ImmGetContext")));
        const auto immRelCtx = reinterpret_cast<ImmReleaseContextFn>(
            reinterpret_cast<void*>(GetProcAddress(imm, "ImmReleaseContext")));
        const auto immSetCand = reinterpret_cast<ImmSetCandidateWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(imm, "ImmSetCandidateWindow")));
        if (immGetCtx != nullptr && immRelCtx != nullptr && immSetCand != nullptr) {
            if (HANDLE himc = immGetCtx(hwnd)) {
                const float scale = std::max(1.0f, getDpiScale(hwnd));
                HoloCandidateForm form{};
                form.dwIndex = 0;
                form.dwStyle = kHoloCfsCandidatePos;
                form.ptCurrentPos.x = static_cast<LONG>(std::lround(caretRect.x * scale));
                form.ptCurrentPos.y = static_cast<LONG>(std::lround((caretRect.y + caretRect.height) * scale));
                immSetCand(himc, &form);
                immRelCtx(hwnd, himc);
            }
        }
        FreeLibrary(imm);
    }
#else
    (void)nativeWindowHandle;
    (void)caretRect;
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

std::string Win32Platform::openFileDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
#if defined(_WIN32)
    struct OpenFileNameW {
        DWORD lStructSize = 0;
        HWND hwndOwner = nullptr;
        HINSTANCE hInstance = nullptr;
        LPCWSTR lpstrFilter = nullptr;
        LPWSTR lpstrCustomFilter = nullptr;
        DWORD nMaxCustFilter = 0;
        DWORD nFilterIndex = 0;
        LPWSTR lpstrFile = nullptr;
        DWORD nMaxFile = 0;
        LPWSTR lpstrFileTitle = nullptr;
        DWORD nMaxFileTitle = 0;
        LPCWSTR lpstrInitialDir = nullptr;
        LPCWSTR lpstrTitle = nullptr;
        DWORD Flags = 0;
        WORD nFileOffset = 0;
        WORD nFileExtension = 0;
        LPCWSTR lpstrDefExt = nullptr;
        LPARAM lCustData = 0;
        void* lpfnHook = nullptr;
        LPCWSTR lpTemplateName = nullptr;
        void* pvReserved = nullptr;
        DWORD dwReserved = 0;
        DWORD FlagsEx = 0;
    };
    using GetOpenFileNameWFn = BOOL(WINAPI*)(OpenFileNameW*);
    HMODULE comdlg = LoadLibraryW(L"comdlg32.dll");
    if (comdlg == nullptr) {
        return std::string();
    }
    const auto fn = reinterpret_cast<GetOpenFileNameWFn>(
        reinterpret_cast<void*>(GetProcAddress(comdlg, "GetOpenFileNameW")));
    std::string out;
    if (fn != nullptr) {
        wchar_t fileBuf[1024]{};
        const std::wstring wideDefault = utf8ToUtf16(defaultPath);
        if (!wideDefault.empty() && wideDefault.size() < 1020u) {
            std::memcpy(fileBuf, wideDefault.c_str(), wideDefault.size() * sizeof(wchar_t));
        }
        const std::wstring wideTitle = utf8ToUtf16(title);
        std::wstring wideFilter;
        if (!filter.empty()) {
            wideFilter = utf8ToUtf16(filter);
            wideFilter.push_back(L'\0');
            for (wchar_t& c : wideFilter) {
                if (c == L'|') {
                    c = L'\0';
                }
            }
            wideFilter.push_back(L'\0');
        } else {
            wideFilter.assign(L"All Files\0*.*\0", 14);
        }
        OpenFileNameW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = static_cast<HWND>(nativeWindowHandle);
        ofn.lpstrFilter = wideFilter.c_str();
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = 1024;
        ofn.lpstrTitle = wideTitle.empty() ? nullptr : wideTitle.c_str();
        ofn.Flags = 0x00000800u | 0x00001000u | 0x00000008u;
        if (fn(&ofn)) {
            out = utf16ToUtf8(fileBuf);
        }
    }
    FreeLibrary(comdlg);
    return out;
#else
    (void)nativeWindowHandle;
    (void)title;
    (void)filter;
    (void)defaultPath;
    return std::string();
#endif
}

std::string Win32Platform::saveFileDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view filter,
    std::string_view defaultPath) {
#if defined(_WIN32)
    struct OpenFileNameW {
        DWORD lStructSize = 0;
        HWND hwndOwner = nullptr;
        HINSTANCE hInstance = nullptr;
        LPCWSTR lpstrFilter = nullptr;
        LPWSTR lpstrCustomFilter = nullptr;
        DWORD nMaxCustFilter = 0;
        DWORD nFilterIndex = 0;
        LPWSTR lpstrFile = nullptr;
        DWORD nMaxFile = 0;
        LPWSTR lpstrFileTitle = nullptr;
        DWORD nMaxFileTitle = 0;
        LPCWSTR lpstrInitialDir = nullptr;
        LPCWSTR lpstrTitle = nullptr;
        DWORD Flags = 0;
        WORD nFileOffset = 0;
        WORD nFileExtension = 0;
        LPCWSTR lpstrDefExt = nullptr;
        LPARAM lCustData = 0;
        void* lpfnHook = nullptr;
        LPCWSTR lpTemplateName = nullptr;
        void* pvReserved = nullptr;
        DWORD dwReserved = 0;
        DWORD FlagsEx = 0;
    };
    using GetSaveFileNameWFn = BOOL(WINAPI*)(OpenFileNameW*);
    HMODULE comdlg = LoadLibraryW(L"comdlg32.dll");
    if (comdlg == nullptr) {
        return std::string();
    }
    const auto fn = reinterpret_cast<GetSaveFileNameWFn>(
        reinterpret_cast<void*>(GetProcAddress(comdlg, "GetSaveFileNameW")));
    std::string out;
    if (fn != nullptr) {
        wchar_t fileBuf[1024]{};
        const std::wstring wideDefault = utf8ToUtf16(defaultPath);
        if (!wideDefault.empty() && wideDefault.size() < 1020u) {
            std::memcpy(fileBuf, wideDefault.c_str(), wideDefault.size() * sizeof(wchar_t));
        }
        const std::wstring wideTitle = utf8ToUtf16(title);
        std::wstring wideFilter;
        if (!filter.empty()) {
            wideFilter = utf8ToUtf16(filter);
            wideFilter.push_back(L'\0');
            for (wchar_t& c : wideFilter) {
                if (c == L'|') {
                    c = L'\0';
                }
            }
            wideFilter.push_back(L'\0');
        } else {
            wideFilter.assign(L"All Files\0*.*\0", 14);
        }
        OpenFileNameW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = static_cast<HWND>(nativeWindowHandle);
        ofn.lpstrFilter = wideFilter.c_str();
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = 1024;
        ofn.lpstrTitle = wideTitle.empty() ? nullptr : wideTitle.c_str();
        ofn.Flags = 0x00000002u | 0x00000800u | 0x00000008u;
        if (fn(&ofn)) {
            out = utf16ToUtf8(fileBuf);
        }
    }
    FreeLibrary(comdlg);
    return out;
#else
    (void)nativeWindowHandle;
    (void)title;
    (void)filter;
    (void)defaultPath;
    return std::string();
#endif
}

std::string Win32Platform::pickFolderDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view defaultPath) {
#if defined(_WIN32)
    (void)defaultPath;
    struct BrowseInfoW {
        HWND hwndOwner = nullptr;
        const void* pidlRoot = nullptr;
        LPWSTR pszDisplayName = nullptr;
        LPCWSTR lpszTitle = nullptr;
        UINT ulFlags = 0;
        void* lpfn = nullptr;
        LPARAM lParam = 0;
        int iImage = 0;
    };
    using SHBrowseForFolderWFn = void*(WINAPI*)(BrowseInfoW*);
    using SHGetPathFromIDListWFn = BOOL(WINAPI*)(const void*, LPWSTR);
    using CoTaskMemFreeFn = void(WINAPI*)(LPVOID);
    HMODULE shell32 = LoadLibraryW(L"shell32.dll");
    HMODULE ole32 = LoadLibraryW(L"ole32.dll");
    if (shell32 == nullptr) {
        if (ole32 != nullptr) {
            FreeLibrary(ole32);
        }
        return std::string();
    }
    const auto browseFn = reinterpret_cast<SHBrowseForFolderWFn>(
        reinterpret_cast<void*>(GetProcAddress(shell32, "SHBrowseForFolderW")));
    const auto getPathFn = reinterpret_cast<SHGetPathFromIDListWFn>(
        reinterpret_cast<void*>(GetProcAddress(shell32, "SHGetPathFromIDListW")));
    const auto freeMemFn = ole32 != nullptr
        ? reinterpret_cast<CoTaskMemFreeFn>(reinterpret_cast<void*>(GetProcAddress(ole32, "CoTaskMemFree")))
        : nullptr;
    std::string out;
    if (browseFn != nullptr && getPathFn != nullptr) {
        wchar_t dispBuf[MAX_PATH]{};
        const std::wstring wideTitle = utf8ToUtf16(title);
        BrowseInfoW bi{};
        bi.hwndOwner = static_cast<HWND>(nativeWindowHandle);
        bi.pszDisplayName = dispBuf;
        bi.lpszTitle = wideTitle.empty() ? L"Select Folder" : wideTitle.c_str();
        bi.ulFlags = 0x00000001u | 0x00000040u;
        if (void* pidl = browseFn(&bi)) {
            wchar_t pathBuf[MAX_PATH]{};
            if (getPathFn(pidl, pathBuf)) {
                out = utf16ToUtf8(pathBuf);
            }
            if (freeMemFn != nullptr) {
                freeMemFn(pidl);
            }
        }
    }
    FreeLibrary(shell32);
    if (ole32 != nullptr) {
        FreeLibrary(ole32);
    }
    return out;
#else
    (void)nativeWindowHandle;
    (void)title;
    (void)defaultPath;
    return std::string();
#endif
}

bool Win32Platform::showMessageDialog(
    void* nativeWindowHandle,
    std::string_view title,
    std::string_view message,
    int buttonsMode) {
#if defined(_WIN32)
    UINT flags = MB_OK | MB_ICONINFORMATION;
    if (buttonsMode == 1) {
        flags = MB_OKCANCEL | MB_ICONQUESTION;
    } else if (buttonsMode == 2) {
        flags = MB_YESNO | MB_ICONQUESTION;
    }
    const std::wstring wideTitle = utf8ToUtf16(title);
    const std::wstring wideMsg = utf8ToUtf16(message);
    const int res = MessageBoxW(
        static_cast<HWND>(nativeWindowHandle),
        wideMsg.c_str(),
        wideTitle.c_str(),
        flags);
    return res == IDOK || res == IDYES;
#else
    (void)nativeWindowHandle;
    (void)title;
    (void)message;
    (void)buttonsMode;
    return false;
#endif
}
}
