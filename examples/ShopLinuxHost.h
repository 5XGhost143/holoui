#pragma once

#include "ShopUI.h"

#if defined(__linux__)
#include "Linux/LinuxPlatform.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#undef None
#undef Always
#undef Status
#undef Bool

#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#if defined(HOLO_HAS_WAYLAND)
#include <linux/input-event-codes.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#endif

namespace holo_shop {
inline float stepLinuxDeltaTime(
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

inline holo::Key mapX11KeySym(KeySym sym) {
    if (sym >= XK_a && sym <= XK_z) {
        return static_cast<holo::Key>(static_cast<int>(holo::Key::A) + static_cast<int>(sym - XK_a));
    }
    if (sym >= XK_A && sym <= XK_Z) {
        return static_cast<holo::Key>(static_cast<int>(holo::Key::A) + static_cast<int>(sym - XK_A));
    }
    if (sym >= XK_F1 && sym <= XK_F12) {
        return static_cast<holo::Key>(static_cast<int>(holo::Key::F1) + static_cast<int>(sym - XK_F1));
    }
    switch (sym) {
    case XK_Tab:
        return holo::Key::Tab;
    case XK_Return:
    case XK_KP_Enter:
        return holo::Key::Enter;
    case XK_Escape:
        return holo::Key::Escape;
    case XK_space:
        return holo::Key::Space;
    case XK_BackSpace:
        return holo::Key::Backspace;
    case XK_Delete:
        return holo::Key::Delete;
    case XK_Left:
        return holo::Key::Left;
    case XK_Right:
        return holo::Key::Right;
    case XK_Up:
        return holo::Key::Up;
    case XK_Down:
        return holo::Key::Down;
    case XK_Home:
        return holo::Key::Home;
    case XK_End:
        return holo::Key::End;
    default:
        return holo::Key::None;
    }
}

inline void configureLinuxShopContext(
    holo::Context& ui,
    ShopState& state,
    void* nativeHandle,
    bool smokeTest,
    uint16_t debugPort = 9230) {
    state.ui = &ui;
    state.hwndForHost = nativeHandle;
    ui.loadSystemDefaultFont();
    applyBlackOrangeTheme(ui);
    ui.setScaleMode(holo::ScaleMode::ReferenceFit);
    ui.setReferenceResolution(1280.0f, 720.0f);
    ui.setUiDevMode(true);
    if (!smokeTest) {
        ui.enableLiveDebugger(debugPort, ".holo_debug");
    }
}

struct X11WindowHost {
    Display* display = nullptr;
    Window window = 0;
    Atom wmDeleteMessage = 0;
    bool isMapped = false;

    ~X11WindowHost() {
        destroy();
    }

    void destroy() {
        if (display != nullptr) {
            if (window != 0) {
                XDestroyWindow(display, window);
                window = 0;
            }
            XCloseDisplay(display);
            display = nullptr;
        }
        isMapped = false;
    }

    bool create(ShopState& state, const char* title, bool smokeTest) {
        if (!holo::LinuxPlatform::isX11Session()) {
            return false;
        }
        display = XOpenDisplay(nullptr);
        if (display == nullptr) {
            return false;
        }
        const int screen = DefaultScreen(display);
        const Window root = RootWindow(display, screen);
        XSetWindowAttributes attrs{};
        attrs.event_mask = ExposureMask |
            StructureNotifyMask |
            PointerMotionMask |
            ButtonPressMask |
            ButtonReleaseMask |
            KeyPressMask |
            KeyReleaseMask |
            FocusChangeMask;
        window = XCreateWindow(
            display,
            root,
            0,
            0,
            static_cast<unsigned int>(std::max(1, state.width)),
            static_cast<unsigned int>(std::max(1, state.height)),
            0,
            CopyFromParent,
            InputOutput,
            CopyFromParent,
            CWEventMask,
            &attrs);
        if (window == 0) {
            destroy();
            return false;
        }
        XStoreName(display, window, title);
        wmDeleteMessage = XInternAtom(display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(display, window, &wmDeleteMessage, 1);
        if (!smokeTest) {
            XMapWindow(display, window);
            isMapped = true;
        }
        XFlush(display);
        return true;
    }

    void* nativeHandle() const {
        return reinterpret_cast<void*>(static_cast<uintptr_t>(window));
    }

    void wireWindowCallbacks(holo::Context& ui, ShopState& state) {
        void* handle = nativeHandle();
        ui.bindNativeWindow(handle, false);
        ui.setWindowCallbacks({
            [handle]() { holo::LinuxPlatform::minimizeWindow(handle); },
            [handle]() { holo::LinuxPlatform::toggleMaximizeWindow(handle); },
            [&state]() { state.running = false; },
            [handle]() { holo::LinuxPlatform::startWindowDrag(handle); },
            [handle](bool visible) { holo::LinuxPlatform::setTitleBarVisible(handle, visible); },
            {}
        });
        ui.setTitleBarVisible(false);
    }

    bool pumpEvents(ShopState& state, bool& outHadEvents) {
        outHadEvents = false;
        while (XPending(display) > 0) {
            XEvent ev{};
            XNextEvent(display, &ev);
            outHadEvents = true;
            switch (ev.type) {
            case Expose:
                break;
            case ConfigureNotify:
                if (ev.xconfigure.width > 0 && ev.xconfigure.height > 0) {
                    state.width = ev.xconfigure.width;
                    state.height = ev.xconfigure.height;
                    state.isMinimized = false;
                }
                break;
            case MotionNotify:
                state.mouseX = static_cast<float>(ev.xmotion.x);
                state.mouseY = static_cast<float>(ev.xmotion.y);
                break;
            case ButtonPress:
            case ButtonRelease: {
                const bool isDown = ev.type == ButtonPress;
                state.mouseX = static_cast<float>(ev.xbutton.x);
                state.mouseY = static_cast<float>(ev.xbutton.y);
                if (ev.xbutton.button == Button1) {
                    state.mouseDown = isDown;
                    if (state.ui != nullptr) {
                        state.ui->setMouseButton(holo::MouseButton::Left, isDown);
                    }
                } else if (ev.xbutton.button == Button3) {
                    if (state.ui != nullptr) {
                        state.ui->setMouseButton(holo::MouseButton::Right, isDown);
                    }
                } else if (ev.xbutton.button == Button2) {
                    if (state.ui != nullptr) {
                        state.ui->setMouseButton(holo::MouseButton::Middle, isDown);
                    }
                } else if (isDown && state.ui != nullptr) {
                    if (ev.xbutton.button == Button4) {
                        state.ui->addScroll(0.0f, 1.0f);
                    } else if (ev.xbutton.button == Button5) {
                        state.ui->addScroll(0.0f, -1.0f);
                    } else if (ev.xbutton.button == 6) {
                        state.ui->addScroll(1.0f, 0.0f);
                    } else if (ev.xbutton.button == 7) {
                        state.ui->addScroll(-1.0f, 0.0f);
                    }
                }
                break;
            }
            case KeyPress:
            case KeyRelease: {
                const bool isDown = ev.type == KeyPress;
                if (state.ui != nullptr) {
                    const unsigned int mods = ev.xkey.state;
                    state.ui->setModifiers(
                        (mods & ShiftMask) != 0u,
                        (mods & ControlMask) != 0u,
                        (mods & Mod1Mask) != 0u);
                    char textBuf[32]{};
                    KeySym sym = NoSymbol;
                    const int len = XLookupString(&ev.xkey, textBuf, sizeof(textBuf) - 1, &sym, nullptr);
                    const holo::Key key = mapX11KeySym(sym);
                    if (key != holo::Key::None) {
                        state.ui->setKey(key, isDown);
                    }
                    if (isDown && len > 0 && (mods & (ControlMask | Mod1Mask)) == 0u) {
                        const unsigned char ch = static_cast<unsigned char>(textBuf[0]);
                        if (ch >= 32u && ch != 127u) {
                            state.ui->addTextInput(std::string_view(textBuf, static_cast<size_t>(len)));
                        }
                    }
                }
                break;
            }
            case ClientMessage:
                if (static_cast<Atom>(ev.xclient.data.l[0]) == wmDeleteMessage) {
                    state.running = false;
                }
                break;
            default:
                break;
            }
        }
        return state.running;
    }

    bool waitForActivity(ShopState& state) {
        holo::LiveDebugBridge* bridge = state.ui != nullptr ? state.ui->liveDebugBridge() : nullptr;
        const int timeoutMs = (bridge != nullptr && bridge->isHttpRunning()) ? 50 : -1;
        pollfd fd{};
        fd.fd = ConnectionNumber(display);
        fd.events = POLLIN;
        const int res = poll(&fd, 1, timeoutMs);
        if (res == 0 && bridge != nullptr && state.ui != nullptr) {
            return bridge->tick(*state.ui, state.ui->devToolsState());
        }
        return res > 0;
    }
};

#if defined(HOLO_HAS_WAYLAND)
inline holo::Key mapEvdevKeyCode(uint32_t code) {
    switch (code) {
    case KEY_A:
        return holo::Key::A;
    case KEY_B:
        return holo::Key::B;
    case KEY_C:
        return holo::Key::C;
    case KEY_D:
        return holo::Key::D;
    case KEY_E:
        return holo::Key::E;
    case KEY_F:
        return holo::Key::F;
    case KEY_G:
        return holo::Key::G;
    case KEY_H:
        return holo::Key::H;
    case KEY_I:
        return holo::Key::I;
    case KEY_J:
        return holo::Key::J;
    case KEY_K:
        return holo::Key::K;
    case KEY_L:
        return holo::Key::L;
    case KEY_M:
        return holo::Key::M;
    case KEY_N:
        return holo::Key::N;
    case KEY_O:
        return holo::Key::O;
    case KEY_P:
        return holo::Key::P;
    case KEY_Q:
        return holo::Key::Q;
    case KEY_R:
        return holo::Key::R;
    case KEY_S:
        return holo::Key::S;
    case KEY_T:
        return holo::Key::T;
    case KEY_U:
        return holo::Key::U;
    case KEY_V:
        return holo::Key::V;
    case KEY_W:
        return holo::Key::W;
    case KEY_X:
        return holo::Key::X;
    case KEY_Y:
        return holo::Key::Y;
    case KEY_Z:
        return holo::Key::Z;
    case KEY_TAB:
        return holo::Key::Tab;
    case KEY_ENTER:
    case KEY_KPENTER:
        return holo::Key::Enter;
    case KEY_ESC:
        return holo::Key::Escape;
    case KEY_SPACE:
        return holo::Key::Space;
    case KEY_BACKSPACE:
        return holo::Key::Backspace;
    case KEY_DELETE:
        return holo::Key::Delete;
    case KEY_LEFT:
        return holo::Key::Left;
    case KEY_RIGHT:
        return holo::Key::Right;
    case KEY_UP:
        return holo::Key::Up;
    case KEY_DOWN:
        return holo::Key::Down;
    case KEY_HOME:
        return holo::Key::Home;
    case KEY_END:
        return holo::Key::End;
    case KEY_F1:
        return holo::Key::F1;
    case KEY_F2:
        return holo::Key::F2;
    case KEY_F3:
        return holo::Key::F3;
    case KEY_F4:
        return holo::Key::F4;
    case KEY_F5:
        return holo::Key::F5;
    case KEY_F6:
        return holo::Key::F6;
    case KEY_F7:
        return holo::Key::F7;
    case KEY_F8:
        return holo::Key::F8;
    case KEY_F9:
        return holo::Key::F9;
    case KEY_F10:
        return holo::Key::F10;
    case KEY_F11:
        return holo::Key::F11;
    case KEY_F12:
        return holo::Key::F12;
    default:
        return holo::Key::None;
    }
}

inline char mapEvdevAscii(uint32_t code, bool shift) {
    static constexpr const char* kRow1 = "1234567890-=";
    static constexpr const char* kRow1Shift = "!@#$%^&*()_+";
    if (code >= KEY_1 && code <= KEY_EQUAL) {
        const size_t idx = static_cast<size_t>(code - KEY_1);
        return shift ? kRow1Shift[idx] : kRow1[idx];
    }
    if (code >= KEY_Q && code <= KEY_P) {
        static constexpr const char* kRow = "qwertyuiop";
        const char ch = kRow[code - KEY_Q];
        return shift ? static_cast<char>(ch - ('a' - 'A')) : ch;
    }
    if (code >= KEY_A && code <= KEY_L) {
        static constexpr const char* kRow = "asdfghjkl";
        const char ch = kRow[code - KEY_A];
        return shift ? static_cast<char>(ch - ('a' - 'A')) : ch;
    }
    if (code >= KEY_Z && code <= KEY_M) {
        static constexpr const char* kRow = "zxcvbnm";
        const char ch = kRow[code - KEY_Z];
        return shift ? static_cast<char>(ch - ('a' - 'A')) : ch;
    }
    if (code == KEY_SPACE) {
        return ' ';
    }
    if (code == KEY_COMMA) {
        return shift ? '<' : ',';
    }
    if (code == KEY_DOT) {
        return shift ? '>' : '.';
    }
    if (code == KEY_SLASH) {
        return shift ? '?' : '/';
    }
    return '\0';
}

struct WaylandWindowHost {
    wl_display* display = nullptr;
    wl_registry* registry = nullptr;
    wl_compositor* compositor = nullptr;
    xdg_wm_base* wmBase = nullptr;
    wl_seat* seat = nullptr;
    wl_pointer* pointer = nullptr;
    wl_keyboard* keyboard = nullptr;
    wl_surface* surface = nullptr;
    xdg_surface* xdgSurface = nullptr;
    xdg_toplevel* xdgToplevel = nullptr;
    ShopState* state = nullptr;
    uint32_t lastPointerSerial = 0;
    bool configured = false;
    bool maximized = false;
    bool shiftDown = false;
    bool ctrlDown = false;
    bool altDown = false;
    bool hadEvents = false;
    int pendingWidth = 0;
    int pendingHeight = 0;

    ~WaylandWindowHost() {
        destroy();
    }

    void destroy() {
        if (keyboard != nullptr) {
            wl_keyboard_destroy(keyboard);
            keyboard = nullptr;
        }
        if (pointer != nullptr) {
            wl_pointer_destroy(pointer);
            pointer = nullptr;
        }
        if (seat != nullptr) {
            wl_seat_destroy(seat);
            seat = nullptr;
        }
        if (xdgToplevel != nullptr) {
            xdg_toplevel_destroy(xdgToplevel);
            xdgToplevel = nullptr;
        }
        if (xdgSurface != nullptr) {
            xdg_surface_destroy(xdgSurface);
            xdgSurface = nullptr;
        }
        if (surface != nullptr) {
            wl_surface_destroy(surface);
            surface = nullptr;
        }
        if (wmBase != nullptr) {
            xdg_wm_base_destroy(wmBase);
            wmBase = nullptr;
        }
        if (compositor != nullptr) {
            wl_compositor_destroy(compositor);
            compositor = nullptr;
        }
        if (registry != nullptr) {
            wl_registry_destroy(registry);
            registry = nullptr;
        }
        if (display != nullptr) {
            wl_display_disconnect(display);
            display = nullptr;
        }
    }

    static void handlePointerEnter(
        void* data,
        wl_pointer*,
        uint32_t serial,
        wl_surface*,
        wl_fixed_t sx,
        wl_fixed_t sy) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        self->lastPointerSerial = serial;
        self->state->mouseX = static_cast<float>(wl_fixed_to_double(sx));
        self->state->mouseY = static_cast<float>(wl_fixed_to_double(sy));
        self->hadEvents = true;
    }

    static void handlePointerLeave(void* data, wl_pointer*, uint32_t, wl_surface*) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        self->hadEvents = true;
    }

    static void handlePointerMotion(void* data, wl_pointer*, uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        self->state->mouseX = static_cast<float>(wl_fixed_to_double(sx));
        self->state->mouseY = static_cast<float>(wl_fixed_to_double(sy));
        self->hadEvents = true;
    }

    static void handlePointerButton(
        void* data,
        wl_pointer*,
        uint32_t serial,
        uint32_t,
        uint32_t button,
        uint32_t btnState) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        const bool isDown = btnState == WL_POINTER_BUTTON_STATE_PRESSED;
        if (isDown) {
            self->lastPointerSerial = serial;
        }
        if (button == BTN_LEFT) {
            self->state->mouseDown = isDown;
            if (self->state->ui != nullptr) {
                self->state->ui->setMouseButton(holo::MouseButton::Left, isDown);
            }
        } else if (button == BTN_RIGHT && self->state->ui != nullptr) {
            self->state->ui->setMouseButton(holo::MouseButton::Right, isDown);
        } else if (button == BTN_MIDDLE && self->state->ui != nullptr) {
            self->state->ui->setMouseButton(holo::MouseButton::Middle, isDown);
        }
        self->hadEvents = true;
    }

    static void handlePointerAxis(void* data, wl_pointer*, uint32_t, uint32_t axis, wl_fixed_t value) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        if (self->state->ui == nullptr) {
            return;
        }
        const float delta = -static_cast<float>(wl_fixed_to_double(value)) / 15.0f;
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
            self->state->ui->addScroll(0.0f, delta);
        } else if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) {
            self->state->ui->addScroll(delta, 0.0f);
        }
        self->hadEvents = true;
    }

    static void handleKeyboardKeymap(void*, wl_keyboard*, uint32_t, int32_t fd, uint32_t) {
        if (fd >= 0) {
            ::close(fd);
        }
    }

    static void handleKeyboardEnter(void*, wl_keyboard*, uint32_t, wl_surface*, wl_array*) {
    }

    static void handleKeyboardLeave(void*, wl_keyboard*, uint32_t, wl_surface*) {
    }

    static void handleKeyboardKey(
        void* data,
        wl_keyboard*,
        uint32_t,
        uint32_t,
        uint32_t keyCode,
        uint32_t keyState) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        const bool isDown = keyState == WL_KEYBOARD_KEY_STATE_PRESSED;
        if (keyCode == KEY_LEFTSHIFT || keyCode == KEY_RIGHTSHIFT) {
            self->shiftDown = isDown;
        } else if (keyCode == KEY_LEFTCTRL || keyCode == KEY_RIGHTCTRL) {
            self->ctrlDown = isDown;
        } else if (keyCode == KEY_LEFTALT || keyCode == KEY_RIGHTALT) {
            self->altDown = isDown;
        }
        if (self->state->ui != nullptr) {
            self->state->ui->setModifiers(self->shiftDown, self->ctrlDown, self->altDown);
            const holo::Key key = mapEvdevKeyCode(keyCode);
            if (key != holo::Key::None) {
                self->state->ui->setKey(key, isDown);
            }
            if (isDown && !self->ctrlDown && !self->altDown) {
                const char ch = mapEvdevAscii(keyCode, self->shiftDown);
                if (ch != '\0') {
                    self->state->ui->addTextInput(std::string_view(&ch, 1));
                }
            }
        }
        self->hadEvents = true;
    }

    static void handleKeyboardModifiers(
        void* data,
        wl_keyboard*,
        uint32_t,
        uint32_t depressed,
        uint32_t,
        uint32_t,
        uint32_t) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        self->shiftDown = (depressed & 1u) != 0u;
        self->ctrlDown = (depressed & 4u) != 0u;
        self->altDown = (depressed & 8u) != 0u;
        if (self->state->ui != nullptr) {
            self->state->ui->setModifiers(self->shiftDown, self->ctrlDown, self->altDown);
        }
    }

    static void handlePointerFrame(void*, wl_pointer*) {
    }

    static void handlePointerAxisSource(void*, wl_pointer*, uint32_t) {
    }

    static void handlePointerAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {
    }

    static void handlePointerAxisDiscrete(void*, wl_pointer*, uint32_t, int32_t) {
    }

    static void handlePointerAxisValue120(void*, wl_pointer*, uint32_t, int32_t) {
    }

    static void handlePointerAxisRelativeDirection(void*, wl_pointer*, uint32_t, uint32_t) {
    }

    static void handleKeyboardRepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {
    }

    static void handleToplevelConfigureBounds(void*, xdg_toplevel*, int32_t, int32_t) {
    }

    static void handleToplevelWmCapabilities(void*, xdg_toplevel*, wl_array*) {
    }

    static void handleSeatCapabilities(void* data, wl_seat* wlSeat, uint32_t caps) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        static const wl_pointer_listener kPointerListener{
            .enter = handlePointerEnter,
            .leave = handlePointerLeave,
            .motion = handlePointerMotion,
            .button = handlePointerButton,
            .axis = handlePointerAxis,
            .frame = handlePointerFrame,
            .axis_source = handlePointerAxisSource,
            .axis_stop = handlePointerAxisStop,
            .axis_discrete = handlePointerAxisDiscrete
#if defined(WL_POINTER_AXIS_VALUE120_SINCE_VERSION)
            , .axis_value120 = handlePointerAxisValue120
#endif
#if defined(WL_POINTER_AXIS_RELATIVE_DIRECTION_SINCE_VERSION)
            , .axis_relative_direction = handlePointerAxisRelativeDirection
#endif
        };
        static const wl_keyboard_listener kKeyboardListener{
            .keymap = handleKeyboardKeymap,
            .enter = handleKeyboardEnter,
            .leave = handleKeyboardLeave,
            .key = handleKeyboardKey,
            .modifiers = handleKeyboardModifiers
#if defined(WL_KEYBOARD_REPEAT_INFO_SINCE_VERSION)
            , .repeat_info = handleKeyboardRepeatInfo
#endif
        };
        if ((caps & WL_SEAT_CAPABILITY_POINTER) != 0u && self->pointer == nullptr) {
            self->pointer = wl_seat_get_pointer(wlSeat);
            wl_pointer_add_listener(self->pointer, &kPointerListener, self);
        } else if ((caps & WL_SEAT_CAPABILITY_POINTER) == 0u && self->pointer != nullptr) {
            wl_pointer_destroy(self->pointer);
            self->pointer = nullptr;
        }
        if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) != 0u && self->keyboard == nullptr) {
            self->keyboard = wl_seat_get_keyboard(wlSeat);
            wl_keyboard_add_listener(self->keyboard, &kKeyboardListener, self);
        } else if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) == 0u && self->keyboard != nullptr) {
            wl_keyboard_destroy(self->keyboard);
            self->keyboard = nullptr;
        }
    }

    static void handleSeatName(void*, wl_seat*, const char*) {
    }

    static void handleWmBasePing(void*, xdg_wm_base* base, uint32_t serial) {
        xdg_wm_base_pong(base, serial);
    }

    static void handleXdgSurfaceConfigure(void* data, xdg_surface* xdgSurf, uint32_t serial) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        xdg_surface_ack_configure(xdgSurf, serial);
        if (self->pendingWidth > 0 && self->pendingHeight > 0) {
            self->state->width = self->pendingWidth;
            self->state->height = self->pendingHeight;
            self->pendingWidth = 0;
            self->pendingHeight = 0;
        }
        self->configured = true;
        self->hadEvents = true;
        wl_surface_commit(self->surface);
    }

    static void handleToplevelConfigure(
        void* data,
        xdg_toplevel*,
        int32_t width,
        int32_t height,
        wl_array* states) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        if (width > 0 && height > 0) {
            self->pendingWidth = width;
            self->pendingHeight = height;
        }
        bool isMax = false;
        if (states != nullptr && states->data != nullptr) {
            const uint32_t* values = static_cast<const uint32_t*>(states->data);
            const size_t count = states->size / sizeof(uint32_t);
            for (size_t i = 0; i < count; i++) {
                if (values[i] == XDG_TOPLEVEL_STATE_MAXIMIZED) {
                    isMax = true;
                }
            }
        }
        self->maximized = isMax;
        self->hadEvents = true;
    }

    static void handleToplevelClose(void* data, xdg_toplevel*) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        self->state->running = false;
        self->hadEvents = true;
    }

    static void handleRegistryGlobal(
        void* data,
        wl_registry* reg,
        uint32_t name,
        const char* interfaceName,
        uint32_t version) {
        auto* self = static_cast<WaylandWindowHost*>(data);
        if (std::strcmp(interfaceName, wl_compositor_interface.name) == 0) {
            self->compositor = static_cast<wl_compositor*>(
                wl_registry_bind(reg, name, &wl_compositor_interface, std::min(version, 4u)));
        } else if (std::strcmp(interfaceName, xdg_wm_base_interface.name) == 0) {
            self->wmBase = static_cast<xdg_wm_base*>(
                wl_registry_bind(reg, name, &xdg_wm_base_interface, std::min(version, 2u)));
        } else if (std::strcmp(interfaceName, wl_seat_interface.name) == 0 && self->seat == nullptr) {
            self->seat = static_cast<wl_seat*>(
                wl_registry_bind(reg, name, &wl_seat_interface, std::min(version, 5u)));
        }
    }

    static void handleRegistryRemove(void*, wl_registry*, uint32_t) {
    }

    bool create(ShopState& shopState, const char* title) {
        if (!holo::LinuxPlatform::isWaylandSession()) {
            return false;
        }
        state = &shopState;
        display = wl_display_connect(nullptr);
        if (display == nullptr) {
            return false;
        }
        static const wl_registry_listener kRegistryListener{
            handleRegistryGlobal,
            handleRegistryRemove
        };
        registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &kRegistryListener, this);
        wl_display_roundtrip(display);
        if (compositor == nullptr || wmBase == nullptr) {
            destroy();
            return false;
        }
        static const xdg_wm_base_listener kWmBaseListener{
            handleWmBasePing
        };
        xdg_wm_base_add_listener(wmBase, &kWmBaseListener, this);
        if (seat != nullptr) {
            static const wl_seat_listener kSeatListener{
                handleSeatCapabilities,
                handleSeatName
            };
            wl_seat_add_listener(seat, &kSeatListener, this);
        }
        surface = wl_compositor_create_surface(compositor);
        if (surface == nullptr) {
            destroy();
            return false;
        }
        xdgSurface = xdg_wm_base_get_xdg_surface(wmBase, surface);
        if (xdgSurface == nullptr) {
            destroy();
            return false;
        }
        static const xdg_surface_listener kXdgSurfaceListener{
            handleXdgSurfaceConfigure
        };
        xdg_surface_add_listener(xdgSurface, &kXdgSurfaceListener, this);
        xdgToplevel = xdg_surface_get_toplevel(xdgSurface);
        if (xdgToplevel == nullptr) {
            destroy();
            return false;
        }
        static const xdg_toplevel_listener kToplevelListener{
            .configure = handleToplevelConfigure,
            .close = handleToplevelClose
#if defined(XDG_TOPLEVEL_CONFIGURE_BOUNDS_SINCE_VERSION)
            , .configure_bounds = handleToplevelConfigureBounds
#endif
#if defined(XDG_TOPLEVEL_WM_CAPABILITIES_SINCE_VERSION)
            , .wm_capabilities = handleToplevelWmCapabilities
#endif
        };
        xdg_toplevel_add_listener(xdgToplevel, &kToplevelListener, this);
        xdg_toplevel_set_title(xdgToplevel, title);
        xdg_toplevel_set_app_id(xdgToplevel, "holo.ember-market");
        wl_surface_commit(surface);
        while (!configured && display != nullptr) {
            if (wl_display_dispatch(display) < 0) {
                destroy();
                return false;
            }
        }
        return true;
    }

    void wireWindowCallbacks(holo::Context& ui, ShopState& shopState) {
        ui.bindNativeWindow(surface, false);
        ui.setWindowCallbacks({
            [this]() {
                if (xdgToplevel != nullptr) {
                    xdg_toplevel_set_minimized(xdgToplevel);
                    wl_display_flush(display);
                }
            },
            [this]() {
                if (xdgToplevel != nullptr) {
                    if (maximized) {
                        xdg_toplevel_unset_maximized(xdgToplevel);
                    } else {
                        xdg_toplevel_set_maximized(xdgToplevel);
                    }
                    wl_display_flush(display);
                }
            },
            [&shopState]() { shopState.running = false; },
            [this]() {
                if (xdgToplevel != nullptr && seat != nullptr && lastPointerSerial != 0u) {
                    xdg_toplevel_move(xdgToplevel, seat, lastPointerSerial);
                    wl_display_flush(display);
                }
            },
            [](bool) {
            },
            {}
        });
        ui.setTitleBarVisible(false);
    }

    bool pumpEvents(ShopState& shopState, bool& outHadEvents) {
        hadEvents = false;
        wl_display_dispatch_pending(display);
        wl_display_flush(display);
        pollfd fd{};
        fd.fd = wl_display_get_fd(display);
        fd.events = POLLIN;
        if (poll(&fd, 1, 0) > 0) {
            if (wl_display_dispatch(display) < 0) {
                shopState.running = false;
            }
        }
        outHadEvents = hadEvents;
        return shopState.running;
    }

    bool waitForActivity(ShopState& shopState) {
        wl_display_flush(display);
        holo::LiveDebugBridge* bridge = shopState.ui != nullptr ? shopState.ui->liveDebugBridge() : nullptr;
        const int timeoutMs = (bridge != nullptr && bridge->isHttpRunning()) ? 50 : -1;
        pollfd fd{};
        fd.fd = wl_display_get_fd(display);
        fd.events = POLLIN;
        const int res = poll(&fd, 1, timeoutMs);
        if (res > 0) {
            if (wl_display_dispatch(display) < 0) {
                shopState.running = false;
            }
            return true;
        }
        if (res == 0 && bridge != nullptr && shopState.ui != nullptr) {
            return bridge->tick(*shopState.ui, shopState.ui->devToolsState());
        }
        return false;
    }
};
#endif
}
#endif
