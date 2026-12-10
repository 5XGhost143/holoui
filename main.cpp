#include "Core/Holo.h"

#include <cstring>
#include <iostream>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#elif defined(__linux__)
#include <GL/glx.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#endif

#include <GL/gl.h>

namespace {

struct DemoState {
    int width = 980;
    int height = 680;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    holo::Context* ui = nullptr;

    std::string profileName = "HoloStudio";
    float volume = 0.72f;
    bool vsyncEnabled = true;
    bool darkMode = true;
    int saveCount = 0;
};

void encodeUtf8Codepoint(uint32_t cp, std::string& out) {
    if (cp < 0x80u) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

void recordDemoFrame(holo::Context& ui, DemoState& state) {
    holo::setTheme(state.darkMode ? holo::Dark : holo::Light);
    holo::setVar("accent", "#4a8cff");

    ui.beginFrame(
        static_cast<float>(state.width),
        static_cast<float>(state.height),
        state.mouseX,
        state.mouseY,
        state.mouseDown);

    holo::ShapeStyle bgOrbLeft;
    bgOrbLeft.background = holo::radialGradient("#3b82f6", "transparent");
    bgOrbLeft.radii = holo::CornerRadii(150.0f);
    ui.drawList().addStyledBox(holo::Rect(110.0f, 40.0f, 300.0f, 300.0f), bgOrbLeft);

    holo::ShapeStyle bgOrbRight;
    bgOrbRight.background = holo::radialGradient("#ec4899", "transparent");
    bgOrbRight.radii = holo::CornerRadii(160.0f);
    ui.drawList().addStyledBox(holo::Rect(470.0f, 240.0f, 320.0f, 320.0f), bgOrbRight);

    const auto panelStyle = holo::style()
        .width(holo::clamp(340, holo::percent(64), 560))
        .background(
            state.darkMode
                ? holo::rgba(30, 30, 46, 0.62f)
                : holo::rgba(255, 255, 255, 0.68f))
        .backdropBlur(18.0f)
        .child(holo::Button, holo::style().radius(10));

    const auto primaryStyle = holo::style()
        .background(holo::linearGradient(135.0f, "#4a8cff", "#7c3aed"))
        .color("#ffffff")
        .borderColor("transparent")
        .grow(1)
        .transition(0.22f, holo::spring(220.0f, 18.0f))
        .hover(
            holo::style()
                .background(holo::linearGradient(135.0f, "#60a5fa", "#9333ea"))
                .translate(0, -2)
                .scale(1.02f))
        .active(holo::style().background("#2563eb").scale(0.97f));

    const auto pulse = holo::keyframes()
        .at(0.0f, holo::style().opacity(1.0f).scale(1.0f))
        .at(0.5f, holo::style().opacity(0.45f).scale(0.92f))
        .at(1.0f, holo::style().opacity(1.0f).scale(1.0f));

    const auto formCardStyle = holo::style()
        .padding(14)
        .radius(12)
        .flex(holo::Column)
        .gap(8)
        .border(1.5f, holo::var("border"))
        .transition(0.2f, holo::EaseOut)
        .when(holo::hasFocusedChild, holo::style().borderColor(holo::var("accent")));

    holo::window("Einstellungen", panelStyle);

    holo::box(
        holo::style()
            .position(holo::Absolute)
            .top(22)
            .right(22)
            .padding(4, 10)
            .radius(999)
            .background("#22c55e")
            .color("#052e16")
            .fontSize(11)
            .fontWeight(700)
            .animation(pulse, 1.6f, holo::Infinite));
    holo::text("LIVE 60 FPS");
    holo::end();

    holo::text(
        "Alle Widgets mit Tastatur-Fokus (Tab), :has()-Containern und Live-Theme.",
        holo::style().fontSize(14).color(holo::var("text-muted")));

    holo::box(formCardStyle);
    holo::text("Profilname", holo::style().fontSize(13).fontWeight(600));
    holo::textInput("Name eingeben...", state.profileName);
    holo::end();

    holo::slider("Lautstärke", state.volume, 0.0f, 1.0f);
    holo::checkbox("VSync aktivieren", state.vsyncEnabled);
    holo::toggle("Dark Mode", state.darkMode);

    holo::separator();

    holo::scrollArea(
        holo::style()
            .height(92)
            .padding(10)
            .radius(10)
            .border(1, holo::var("border")));
    holo::text("1. OpenGL 3.3 Core Backend aktiv");
    holo::text("2. Analytische SDF-Formen & Verläufe");
    holo::text("3. UTF-8 TrueType Glyph-Atlas");
    holo::text("4. Flexbox, CSS Grid & Container-Queries");
    holo::text("5. Widgets, Pseudoklassen & Tab-Fokus");
    holo::end();

    holo::box(holo::style().flex(holo::Row).gap(12));
    if (holo::button("Zurücksetzen", holo::style().grow(1))) {
        state.volume = 0.72f;
        state.vsyncEnabled = true;
        state.profileName = "HoloStudio";
    }
    if (holo::button("Speichern", primaryStyle)) {
        state.saveCount += 1;
    }
    holo::end();

    if (state.saveCount > 0) {
        holo::text(
            "Gespeichert (" + std::to_string(state.saveCount) + "x) – Profil: " + state.profileName,
            holo::style().fontSize(13).color(holo::var("success")));
    }

    holo::end();

    ui.endFrame();
}

#if defined(_WIN32)

using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

constexpr int kWglContextMajorVersionArb = 0x2091;
constexpr int kWglContextMinorVersionArb = 0x2092;
constexpr int kWglContextProfileMaskArb = 0x9126;
constexpr int kWglContextCoreProfileBitArb = 0x00000001;

holo::Key translateWin32Key(WPARAM key) {
    switch (key) {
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
    case 'A':
        return holo::Key::A;
    default:
        return holo::Key::None;
    }
}

void syncWin32Modifiers(holo::Context& ui) {
    ui.setModifiers(
        (GetKeyState(VK_SHIFT) & 0x8000) != 0,
        (GetKeyState(VK_CONTROL) & 0x8000) != 0,
        (GetKeyState(VK_MENU) & 0x8000) != 0);
}

LRESULT CALLBACK demoWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<DemoState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    if (state != nullptr) {
        switch (message) {
        case WM_SIZE:
            state->width = LOWORD(lParam);
            state->height = HIWORD(lParam);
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
        case WM_MOUSEWHEEL:
            if (state->ui != nullptr) {
                const float steps = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) /
                    static_cast<float>(WHEEL_DELTA);
                state->ui->addScroll(0.0f, steps);
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                state->running = false;
                PostQuitMessage(0);
                return 0;
            }
            if (state->ui != nullptr) {
                syncWin32Modifiers(*state->ui);
                const holo::Key mapped = translateWin32Key(wParam);
                if (mapped != holo::Key::None) {
                    state->ui->setKey(mapped, true);
                }
            }
            return 0;
        case WM_KEYUP:
            if (state->ui != nullptr) {
                syncWin32Modifiers(*state->ui);
                const holo::Key mapped = translateWin32Key(wParam);
                if (mapped != holo::Key::None) {
                    state->ui->setKey(mapped, false);
                }
            }
            return 0;
        case WM_CHAR:
            if (state->ui != nullptr && wParam >= 32 && wParam != 127) {
                std::string utf8;
                encodeUtf8Codepoint(static_cast<uint32_t>(wParam), utf8);
                state->ui->addTextInput(utf8);
            }
            return 0;
        case WM_CLOSE:
        case WM_DESTROY:
            state->running = false;
            PostQuitMessage(0);
            return 0;
        default:
            break;
        }
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

HGLRC createWin32GlContext(HDC deviceContext) {
    PIXELFORMATDESCRIPTOR descriptor{};
    descriptor.nSize = sizeof(descriptor);
    descriptor.nVersion = 1;
    descriptor.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    descriptor.iPixelType = PFD_TYPE_RGBA;
    descriptor.cColorBits = 32;
    descriptor.cAlphaBits = 8;

    const int pixelFormat = ChoosePixelFormat(deviceContext, &descriptor);
    if (pixelFormat == 0 || !SetPixelFormat(deviceContext, pixelFormat, &descriptor)) {
        return nullptr;
    }

    HGLRC legacyContext = wglCreateContext(deviceContext);
    if (legacyContext == nullptr || !wglMakeCurrent(deviceContext, legacyContext)) {
        return nullptr;
    }

    const auto createAttribs = reinterpret_cast<WglCreateContextAttribsArbFn>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    if (createAttribs != nullptr) {
        const int attributes[] = {
            kWglContextMajorVersionArb, 3,
            kWglContextMinorVersionArb, 3,
            kWglContextProfileMaskArb, kWglContextCoreProfileBitArb,
            0
        };
        HGLRC coreContext = createAttribs(deviceContext, nullptr, attributes);
        if (coreContext != nullptr) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(legacyContext);
            wglMakeCurrent(deviceContext, coreContext);
            return coreContext;
        }
    }

    return legacyContext;
}

int runDemo(bool smokeTest) {
    DemoState state;
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    windowClass.lpfnWndProc = demoWindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"HoloUIDemoWindowClass";
    RegisterClassExW(&windowClass);

    RECT clientRect{0, 0, state.width, state.height};
    AdjustWindowRect(&clientRect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND window = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"HoloUI - Interactive Widgets",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        clientRect.right - clientRect.left,
        clientRect.bottom - clientRect.top,
        nullptr,
        nullptr,
        instance,
        &state);
    if (window == nullptr) {
        return 1;
    }

    HDC deviceContext = GetDC(window);
    HGLRC glContext = createWin32GlContext(deviceContext);
    if (glContext == nullptr) {
        ReleaseDC(window, deviceContext);
        DestroyWindow(window);
        return 1;
    }

    ShowWindow(window, smokeTest ? SW_HIDE : SW_SHOW);

    int exitCode = 0;
    {
        holo::Context ui;
        state.ui = &ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            exitCode = 1;
        } else {
            int renderedFrames = 0;
            while (state.running) {
                MSG msg{};
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    if (msg.message == WM_QUIT) {
                        state.running = false;
                    }
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }

                if (!state.running) {
                    break;
                }

                const holo::Color bg = ui.styleStore().resolveColorVar("bg");
                glViewport(0, 0, state.width, state.height);
                glClearColor(bg.r, bg.g, bg.b, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                recordDemoFrame(ui, state);
                backend.render();

                SwapBuffers(deviceContext);
                renderedFrames += 1;

                if (smokeTest && renderedFrames >= 2) {
                    break;
                }
            }
        }
        state.ui = nullptr;
    }

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(glContext);
    ReleaseDC(window, deviceContext);
    DestroyWindow(window);
    UnregisterClassW(windowClass.lpszClassName, instance);
    return exitCode;
}

#elif defined(__linux__)

using GlxCreateContextAttribsArbFn = GLXContext (*)(
    Display*,
    GLXFBConfig,
    GLXContext,
    Bool,
    const int*);

constexpr int kGlxContextMajorVersionArb = 0x2091;
constexpr int kGlxContextMinorVersionArb = 0x2092;
constexpr int kGlxContextProfileMaskArb = 0x9126;
constexpr int kGlxContextCoreProfileBitArb = 0x00000001;

holo::Key translateX11Key(KeySym sym) {
    switch (sym) {
    case XK_Tab:
    case XK_ISO_Left_Tab:
        return holo::Key::Tab;
    case XK_Return:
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
    case XK_a:
    case XK_A:
        return holo::Key::A;
    default:
        return holo::Key::None;
    }
}

int runDemo(bool smokeTest) {
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) {
        std::cerr << "Unable to open X11 display\n";
        return 1;
    }

    const int visualAttribs[] = {
        GLX_X_RENDERABLE, True,
        GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
        GLX_RED_SIZE, 8,
        GLX_GREEN_SIZE, 8,
        GLX_BLUE_SIZE, 8,
        GLX_ALPHA_SIZE, 8,
        GLX_DOUBLEBUFFER, True,
        None
    };

    int fbCount = 0;
    GLXFBConfig* fbConfigs = glXChooseFBConfig(
        display,
        DefaultScreen(display),
        visualAttribs,
        &fbCount);
    if (fbConfigs == nullptr || fbCount == 0) {
        XCloseDisplay(display);
        return 1;
    }

    GLXFBConfig chosenConfig = fbConfigs[0];
    XFree(fbConfigs);

    XVisualInfo* visualInfo = glXGetVisualFromFBConfig(display, chosenConfig);
    if (visualInfo == nullptr) {
        XCloseDisplay(display);
        return 1;
    }

    DemoState state;
    Window root = RootWindow(display, visualInfo->screen);
    Colormap colormap = XCreateColormap(display, root, visualInfo->visual, AllocNone);

    XSetWindowAttributes windowAttribs{};
    windowAttribs.colormap = colormap;
    windowAttribs.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask |
        ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask;

    Window window = XCreateWindow(
        display,
        root,
        0,
        0,
        static_cast<unsigned int>(state.width),
        static_cast<unsigned int>(state.height),
        0,
        visualInfo->depth,
        InputOutput,
        visualInfo->visual,
        CWColormap | CWEventMask,
        &windowAttribs);

    Atom wmDelete = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, window, &wmDelete, 1);
    XStoreName(display, window, "HoloUI - Interactive Widgets");
    if (!smokeTest) {
        XMapWindow(display, window);
    }

    const auto createAttribs = reinterpret_cast<GlxCreateContextAttribsArbFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));

    GLXContext glContext = nullptr;
    if (createAttribs != nullptr) {
        const int contextAttribs[] = {
            kGlxContextMajorVersionArb, 3,
            kGlxContextMinorVersionArb, 3,
            kGlxContextProfileMaskArb, kGlxContextCoreProfileBitArb,
            None
        };
        glContext = createAttribs(display, chosenConfig, nullptr, True, contextAttribs);
    }
    if (glContext == nullptr) {
        glContext = glXCreateNewContext(display, chosenConfig, GLX_RGBA_TYPE, nullptr, True);
    }

    XFree(visualInfo);
    if (glContext == nullptr || !glXMakeCurrent(display, window, glContext)) {
        XDestroyWindow(display, window);
        XFreeColormap(display, colormap);
        XCloseDisplay(display);
        return 1;
    }

    int exitCode = 0;
    {
        holo::Context ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            exitCode = 1;
        } else {
            int renderedFrames = 0;
            while (state.running) {
                while (XPending(display) > 0) {
                    XEvent event{};
                    XNextEvent(display, &event);
                    if (event.type == ConfigureNotify) {
                        state.width = event.xconfigure.width;
                        state.height = event.xconfigure.height;
                    } else if (event.type == MotionNotify) {
                        state.mouseX = static_cast<float>(event.xmotion.x);
                        state.mouseY = static_cast<float>(event.xmotion.y);
                    } else if (event.type == ButtonPress) {
                        if (event.xbutton.button == Button1) {
                            state.mouseDown = true;
                        } else if (event.xbutton.button == Button4) {
                            ui.addScroll(0.0f, 1.0f);
                        } else if (event.xbutton.button == Button5) {
                            ui.addScroll(0.0f, -1.0f);
                        }
                    } else if (event.type == ButtonRelease && event.xbutton.button == Button1) {
                        state.mouseDown = false;
                    } else if (event.type == KeyPress) {
                        char textBuf[16]{};
                        KeySym sym = NoSymbol;
                        const int len = XLookupString(&event.xkey, textBuf, sizeof(textBuf) - 1, &sym, nullptr);
                        if (sym == XK_Escape) {
                            state.running = false;
                        }
                        ui.setModifiers(
                            (event.xkey.state & ShiftMask) != 0,
                            (event.xkey.state & ControlMask) != 0,
                            (event.xkey.state & Mod1Mask) != 0);
                        const holo::Key mapped = translateX11Key(sym);
                        if (mapped != holo::Key::None) {
                            ui.setKey(mapped, true);
                        }
                        if (len > 0 && static_cast<unsigned char>(textBuf[0]) >= 32) {
                            ui.addTextInput(std::string_view(textBuf, static_cast<size_t>(len)));
                        }
                    } else if (event.type == KeyRelease) {
                        const KeySym sym = XLookupKeysym(&event.xkey, 0);
                        const holo::Key mapped = translateX11Key(sym);
                        if (mapped != holo::Key::None) {
                            ui.setKey(mapped, false);
                        }
                    } else if (event.type == ClientMessage) {
                        if (static_cast<Atom>(event.xclient.data.l[0]) == wmDelete) {
                            state.running = false;
                        }
                    }
                }

                if (!state.running) {
                    break;
                }

                const holo::Color bg = ui.styleStore().resolveColorVar("bg");
                glViewport(0, 0, state.width, state.height);
                glClearColor(bg.r, bg.g, bg.b, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                recordDemoFrame(ui, state);
                backend.render();

                glXSwapBuffers(display, window);
                renderedFrames += 1;

                if (smokeTest && renderedFrames >= 2) {
                    break;
                }
            }
        }
    }

    glXMakeCurrent(display, None, nullptr);
    glXDestroyContext(display, glContext);
    XDestroyWindow(display, window);
    XFreeColormap(display, colormap);
    XCloseDisplay(display);
    return exitCode;
}

#endif

}

int main(int argc, char** argv) {
    bool smokeTest = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            smokeTest = true;
        }
    }
    return runDemo(smokeTest);
}
