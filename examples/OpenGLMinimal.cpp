#include "Core/Holo.h"

#include <cstring>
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
#endif

#include <GL/gl.h>

namespace {

struct MinimalAppState {
    int width = 760;
    int height = 520;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float volume = 0.65f;
    int saveCount = 0;
};

void buildMinimalUI(holo::Context& ui, MinimalAppState& state) {
    ui.beginFrame(
        static_cast<float>(state.width),
        static_cast<float>(state.height),
        state.mouseX,
        state.mouseY,
        state.mouseDown);

    const auto panelStyle = holo::style()
        .width(340)
        .margin(60, holo::Auto)
        .padding(20)
        .radius(16);

    const auto primaryStyle = holo::style()
        .background(holo::linearGradient(135.0f, "#4a8cff", "#7c3aed"))
        .color("#ffffff")
        .borderColor("transparent")
        .hover(holo::style().scale(1.02f))
        .active(holo::style().scale(0.98f))
        .transition(0.18f, holo::EaseOut);

    holo::window("Einstellungen", panelStyle);
    holo::text("Hallo aus dem OpenGL-Minimalbeispiel!");
    holo::slider("Lautstärke", state.volume, 0.0f, 1.0f);
    if (holo::button("Speichern", primaryStyle)) {
        state.saveCount += 1;
    }
    if (state.saveCount > 0) {
        holo::text(
            "Gespeichert (" + std::to_string(state.saveCount) + "x)",
            holo::style().fontSize(13).color(holo::var("success")));
    }
    holo::end();

    ui.endFrame();
}

#if defined(_WIN32)

using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

constexpr int kWglMajorArb = 0x2091;
constexpr int kWglMinorArb = 0x2092;
constexpr int kWglProfileMaskArb = 0x9126;
constexpr int kWglCoreBitArb = 0x00000001;

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<MinimalAppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (state != nullptr) {
        switch (msg) {
        case WM_SIZE:
            if (LOWORD(lParam) > 0 && HIWORD(lParam) > 0) {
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
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                state->running = false;
                PostQuitMessage(0);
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
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int runMinimalOpenGL(bool smokeTest) {
    MinimalAppState state;
    HINSTANCE inst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"HoloOpenGLMinimalWin";
    RegisterClassExW(&wc);

    RECT r{0, 0, state.width, state.height};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"HoloUI - OpenGL Minimal",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        r.right - r.left,
        r.bottom - r.top,
        nullptr,
        nullptr,
        inst,
        &state);
    if (hwnd == nullptr) {
        return 1;
    }
    ShowWindow(hwnd, smokeTest ? SW_HIDE : SW_SHOW);

    HDC dc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    const int pf = ChoosePixelFormat(dc, &pfd);
    if (pf == 0 || !SetPixelFormat(dc, pf, &pfd)) {
        ReleaseDC(hwnd, dc);
        DestroyWindow(hwnd);
        return 1;
    }

    HGLRC glCtx = wglCreateContext(dc);
    wglMakeCurrent(dc, glCtx);
    const auto createArb = reinterpret_cast<WglCreateContextAttribsArbFn>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    if (createArb != nullptr) {
        const int attribs[] = {kWglMajorArb, 3, kWglMinorArb, 3, kWglProfileMaskArb, kWglCoreBitArb, 0};
        HGLRC core = createArb(dc, nullptr, attribs);
        if (core != nullptr) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(glCtx);
            wglMakeCurrent(dc, core);
            glCtx = core;
        }
    }

    int code = 0;
    {
        holo::Context ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            code = 1;
        } else {
            int frames = 0;
            while (state.running) {
                MSG m{};
                while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                    if (m.message == WM_QUIT) {
                        state.running = false;
                    }
                    TranslateMessage(&m);
                    DispatchMessageW(&m);
                }
                if (!state.running) {
                    break;
                }

                glViewport(0, 0, state.width, state.height);
                glClearColor(0.09f, 0.09f, 0.13f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                buildMinimalUI(ui, state);
                backend.render();
                SwapBuffers(dc);

                frames += 1;
                if (smokeTest && frames >= 2) {
                    break;
                }
            }
        }
    }

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(glCtx);
    ReleaseDC(hwnd, dc);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, inst);
    return code;
}

#elif defined(__linux__)

using GlxCreateContextAttribsArbFn = GLXContext (*)(
    Display*,
    GLXFBConfig,
    GLXContext,
    Bool,
    const int*);

int runMinimalOpenGL(bool smokeTest) {
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) {
        return 1;
    }

    const int attribs[] = {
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
    int count = 0;
    GLXFBConfig* cfgs = glXChooseFBConfig(dpy, DefaultScreen(dpy), attribs, &count);
    if (cfgs == nullptr || count == 0) {
        XCloseDisplay(dpy);
        return 1;
    }
    GLXFBConfig cfg = cfgs[0];
    XFree(cfgs);

    MinimalAppState state;
    XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, cfg);
    Colormap cmap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual, AllocNone);
    XSetWindowAttributes swa{};
    swa.colormap = cmap;
    swa.event_mask = ExposureMask | KeyPressMask | ButtonPressMask |
        ButtonReleaseMask | PointerMotionMask | StructureNotifyMask;

    Window win = XCreateWindow(
        dpy,
        RootWindow(dpy, vi->screen),
        0,
        0,
        static_cast<unsigned int>(state.width),
        static_cast<unsigned int>(state.height),
        0,
        vi->depth,
        InputOutput,
        vi->visual,
        CWColormap | CWEventMask,
        &swa);
    Atom wmDel = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &wmDel, 1);
    if (!smokeTest) {
        XMapWindow(dpy, win);
    }

    const auto createArb = reinterpret_cast<GlxCreateContextAttribsArbFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
    GLXContext glCtx = nullptr;
    if (createArb != nullptr) {
        const int ca[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, None};
        glCtx = createArb(dpy, cfg, nullptr, True, ca);
    }
    if (glCtx == nullptr) {
        glCtx = glXCreateNewContext(dpy, cfg, GLX_RGBA_TYPE, nullptr, True);
    }
    XFree(vi);
    glXMakeCurrent(dpy, win, glCtx);

    int code = 0;
    {
        holo::Context ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            code = 1;
        } else {
            int frames = 0;
            while (state.running) {
                while (XPending(dpy) > 0) {
                    XEvent ev{};
                    XNextEvent(dpy, &ev);
                    if (ev.type == ConfigureNotify) {
                        state.width = ev.xconfigure.width;
                        state.height = ev.xconfigure.height;
                    } else if (ev.type == MotionNotify) {
                        state.mouseX = static_cast<float>(ev.xmotion.x);
                        state.mouseY = static_cast<float>(ev.xmotion.y);
                    } else if (ev.type == ButtonPress && ev.xbutton.button == Button1) {
                        state.mouseDown = true;
                    } else if (ev.type == ButtonRelease && ev.xbutton.button == Button1) {
                        state.mouseDown = false;
                    } else if (ev.type == ClientMessage && static_cast<Atom>(ev.xclient.data.l[0]) == wmDel) {
                        state.running = false;
                    }
                }
                if (!state.running) {
                    break;
                }

                glViewport(0, 0, state.width, state.height);
                glClearColor(0.09f, 0.09f, 0.13f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                buildMinimalUI(ui, state);
                backend.render();
                glXSwapBuffers(dpy, win);

                frames += 1;
                if (smokeTest && frames >= 2) {
                    break;
                }
            }
        }
    }

    glXMakeCurrent(dpy, None, nullptr);
    glXDestroyContext(dpy, glCtx);
    XDestroyWindow(dpy, win);
    XFreeColormap(dpy, cmap);
    XCloseDisplay(dpy);
    return code;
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
    return runMinimalOpenGL(smokeTest);
}
