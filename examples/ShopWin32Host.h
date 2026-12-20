#pragma once

#include "ShopUI.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>

namespace holo_shop {
inline holo::Key mapWin32Key(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') {
        return static_cast<holo::Key>(static_cast<int>(holo::Key::A) + static_cast<int>(vk - 'A'));
    }
    if (vk >= VK_F1 && vk <= VK_F12) {
        return static_cast<holo::Key>(static_cast<int>(holo::Key::F1) + static_cast<int>(vk - VK_F1));
    }
    switch (vk) {
    case VK_TAB:
        return holo::Key::Tab;
    case VK_RETURN:
        return holo::Key::Enter;
    case VK_ESCAPE:
        return holo::Key::Escape;
    case VK_SPACE:
        return holo::Key::Space;
    case VK_BACK:
        return holo::Key::Backspace;
    case VK_DELETE:
        return holo::Key::Delete;
    case VK_LEFT:
        return holo::Key::Left;
    case VK_RIGHT:
        return holo::Key::Right;
    case VK_UP:
        return holo::Key::Up;
    case VK_DOWN:
        return holo::Key::Down;
    case VK_HOME:
        return holo::Key::Home;
    case VK_END:
        return holo::Key::End;
    default:
        return holo::Key::None;
    }
}

inline void encodeUtf8(uint32_t cp, std::string& out) {
    if (cp < 0x80u) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

inline LRESULT CALLBACK shopWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<ShopState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (state != nullptr) {
        switch (msg) {
        case WM_SIZE:
            state->isMinimized = (wParam == SIZE_MINIMIZED || LOWORD(lParam) == 0 || HIWORD(lParam) == 0);
            if (!state->isMinimized) {
                state->width = LOWORD(lParam);
                state->height = HIWORD(lParam);
            }
            return 0;
        case WM_MOUSEMOVE:
            state->mouseX = static_cast<float>(GET_X_LPARAM(lParam));
            state->mouseY = static_cast<float>(GET_Y_LPARAM(lParam));
            return 0;
        case WM_LBUTTONDOWN:
            state->mouseDown = true;
            SetCapture(hwnd);
            return 0;
        case WM_LBUTTONUP:
            state->mouseDown = false;
            ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            state->mouseDown = false;
            return 0;
        case WM_MOUSEWHEEL:
            if (state->ui != nullptr) {
                state->ui->addScroll(
                    0.0f,
                    static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA));
            }
            return 0;
        case WM_KEYDOWN:
            if (state->ui != nullptr) {
                state->ui->setModifiers(
                    (GetKeyState(VK_SHIFT) & 0x8000) != 0,
                    (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                    (GetKeyState(VK_MENU) & 0x8000) != 0);
                const holo::Key key = mapWin32Key(wParam);
                if (key != holo::Key::None) {
                    state->ui->setKey(key, true);
                }
            }
            return 0;
        case WM_KEYUP:
            if (state->ui != nullptr) {
                state->ui->setModifiers(
                    (GetKeyState(VK_SHIFT) & 0x8000) != 0,
                    (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                    (GetKeyState(VK_MENU) & 0x8000) != 0);
                const holo::Key key = mapWin32Key(wParam);
                if (key != holo::Key::None) {
                    state->ui->setKey(key, false);
                }
            }
            return 0;
        case WM_CHAR:
            if (state->ui != nullptr) {
                const uint32_t ch = static_cast<uint32_t>(wParam);
                std::string utf8;
                if (ch >= 0xD800u && ch <= 0xDBFFu) {
                    state->pendingHighSurrogate = static_cast<uint16_t>(ch);
                } else if (ch >= 0xDC00u && ch <= 0xDFFFu) {
                    if (state->pendingHighSurrogate != 0) {
                        const uint32_t cp = 0x10000u +
                            ((static_cast<uint32_t>(state->pendingHighSurrogate) - 0xD800u) << 10u) +
                            (ch - 0xDC00u);
                        state->pendingHighSurrogate = 0;
                        encodeUtf8(cp, utf8);
                    }
                } else {
                    state->pendingHighSurrogate = 0;
                    if (ch >= 32u) {
                        encodeUtf8(ch, utf8);
                    }
                }
                if (!utf8.empty()) {
                    state->ui->addTextInput(utf8);
                }
            }
            return 0;
        case WM_CLOSE:
            state->running = false;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            state->running = false;
            PostQuitMessage(0);
            return 0;
        default:
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

struct Win32WindowHost {
    HINSTANCE instance = nullptr;
    WNDCLASSEXW windowClass{};
    HWND hwnd = nullptr;
    bool registered = false;

    ~Win32WindowHost() {
        if (hwnd != nullptr && IsWindow(hwnd)) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
        if (registered && windowClass.lpszClassName != nullptr) {
            UnregisterClassW(windowClass.lpszClassName, instance);
            registered = false;
        }
    }
};

inline bool createShopWin32Window(
    ShopState& state,
    const wchar_t* className,
    const wchar_t* title,
    bool smokeTest,
    Win32WindowHost& outHost) {
    if (!smokeTest) {
        holo::Win32Platform::enableDpiAwareness();
    }
    outHost.instance = GetModuleHandleW(nullptr);
    outHost.windowClass = {};
    outHost.windowClass.cbSize = sizeof(outHost.windowClass);
    outHost.windowClass.style = CS_HREDRAW | CS_VREDRAW;
    outHost.windowClass.lpfnWndProc = shopWndProc;
    outHost.windowClass.hInstance = outHost.instance;
    outHost.windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    outHost.windowClass.lpszClassName = className;
    if (RegisterClassExW(&outHost.windowClass) == 0) {
        return false;
    }
    outHost.registered = true;

    RECT wr{0, 0, state.width, state.height};
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    outHost.hwnd = CreateWindowExW(
        0,
        className,
        title,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        wr.right - wr.left,
        wr.bottom - wr.top,
        nullptr,
        nullptr,
        outHost.instance,
        &state);
    if (outHost.hwnd == nullptr) {
        return false;
    }
    if (!smokeTest) {
        const float dpi = std::max(1.0f, holo::Win32Platform::getDpiScale(outHost.hwnd));
        if (dpi > 1.01f) {
            const int scaledW = static_cast<int>(std::lround(static_cast<float>(state.width) * dpi));
            const int scaledH = static_cast<int>(std::lround(static_cast<float>(state.height) * dpi));
            SetWindowPos(
                outHost.hwnd,
                nullptr,
                0,
                0,
                scaledW,
                scaledH,
                SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            RECT clientRect{};
            if (GetClientRect(outHost.hwnd, &clientRect)) {
                state.width = std::max(1, static_cast<int>(clientRect.right - clientRect.left));
                state.height = std::max(1, static_cast<int>(clientRect.bottom - clientRect.top));
            }
        }
    }
    ShowWindow(outHost.hwnd, smokeTest ? SW_HIDE : SW_SHOW);
    return true;
}

inline bool pumpWin32Messages(ShopState& state, bool* outHadEvents = nullptr) {
    bool hadEvents = false;
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        hadEvents = true;
        if (msg.message == WM_QUIT) {
            state.running = false;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (state.ui != nullptr && state.hwndForHost != nullptr) {
        holo::DevToolsState& dbg = state.ui->devToolsState();
        if (dbg.simulatedWidth > 0 && dbg.simulatedHeight > 0) {
            HWND hwnd = static_cast<HWND>(state.hwndForHost);
            RECT workArea{0, 0, dbg.simulatedWidth, dbg.simulatedHeight};
            HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (mon != nullptr && GetMonitorInfoW(mon, &mi)) {
                workArea = mi.rcWork;
            }
            const int maxW = std::max(320, static_cast<int>(workArea.right - workArea.left));
            const int maxH = std::max(240, static_cast<int>(workArea.bottom - workArea.top));
            const int reqW = std::min(dbg.simulatedWidth, maxW);
            const int reqH = std::min(dbg.simulatedHeight, maxH);
            SetWindowPos(hwnd, nullptr, 0, 0, reqW, reqH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            dbg.simulatedWidth = 0;
            dbg.simulatedHeight = 0;
            hadEvents = true;
        }
    }
    if (outHadEvents != nullptr) {
        *outHadEvents = hadEvents;
    }
    return state.running;
}

inline bool waitForShopActivity(ShopState& state) {
    holo::LiveDebugBridge* bridge = state.ui != nullptr ? state.ui->liveDebugBridge() : nullptr;
    const DWORD waitMs = (bridge != nullptr && bridge->isHttpRunning()) ? 50u : INFINITE;
    const DWORD result = MsgWaitForMultipleObjects(0, nullptr, FALSE, waitMs, QS_ALLINPUT);
    if (result == WAIT_TIMEOUT && bridge != nullptr && state.ui != nullptr) {
        return bridge->tick(*state.ui, state.ui->devToolsState());
    }
    return result != WAIT_TIMEOUT;
}

inline void configureShopContext(
    holo::Context& ui,
    ShopState& state,
    HWND hwnd,
    bool smokeTest,
    uint16_t debugPort = 9229) {
    state.ui = &ui;
    state.hwndForHost = hwnd;
    ui.loadSystemDefaultFont();
    applyBlackOrangeTheme(ui);
    ui.setScaleMode(holo::ScaleMode::ReferenceFit);
    ui.setReferenceResolution(1280.0f, 720.0f);
    ui.setUiDevMode(true);
    if (!smokeTest) {
        ui.setTitleBarVisible(false);
        ui.bindNativeWindow(hwnd);
        ui.setWindowAppearance(holo::WindowBackdrop::None, true, true);
        RECT clientRect{};
        if (GetClientRect(hwnd, &clientRect)) {
            state.width = std::max(1, static_cast<int>(clientRect.right - clientRect.left));
            state.height = std::max(1, static_cast<int>(clientRect.bottom - clientRect.top));
        }
        ui.enableLiveDebugger(debugPort, ".holo_debug");
    }
}

inline float stepShopDeltaTime(
    bool smokeTest,
    int frames,
    std::chrono::steady_clock::time_point& prevTime) {
    const auto now = std::chrono::steady_clock::now();
    float dt = kDefaultDeltaTime;
    if (!smokeTest && frames > 0) {
        dt = std::clamp(
            std::chrono::duration<float>(now - prevTime).count(),
            kMinDeltaTime,
            kMaxDeltaTime);
    }
    prevTime = now;
    return dt;
}
}
#endif

namespace holo_shop {
inline bool hasSmokeTestFlag(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (std::string_view(argv[i]) == "--smoke-test") {
            return true;
        }
    }
    return false;
}

inline int runHeadlessCoreShop() {
    ShopState state;
    initCatalog(state);
    holo::Context ui;
    ui.loadSystemDefaultFont();
    applyBlackOrangeTheme(ui);
    for (int i = 0; i < 2; i++) {
        buildShopUI(ui, state, kDefaultDeltaTime);
    }
    return 0;
}
}
