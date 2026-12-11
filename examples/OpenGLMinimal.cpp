#include "Core/Holo.h"

#include <algorithm>
#include <chrono>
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
#include <X11/keysym.h>
#endif

#include <GL/gl.h>

namespace {
constexpr float kDefaultDeltaTime = 1.0f / 60.0f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxDeltaTime = 0.1f;
constexpr int kSmokeTestFrameCount = 2;

struct MinimalAppState {
    int width = 760;
    int height = 520;
    bool isMinimized = false;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float volume = 0.65f;
    int saveCount = 0;
};

void buildMinimalUI(holo::Context& ui, MinimalAppState& state, float deltaTime) {
    ui.beginFrame(
        static_cast<float>(state.width),
        static_cast<float>(state.height),
        state.mouseX,
        state.mouseY,
        state.mouseDown,
        deltaTime);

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
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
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
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                state->running = false;
                DestroyWindow(hwnd);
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

int runMinimalOpenGL(bool smokeTest) {
    MinimalAppState state;
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    windowClass.lpfnWndProc = wndProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"HoloOpenGLMinimalWin";
    RegisterClassExW(&windowClass);

    RECT windowRect{0, 0, state.width, state.height};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"HoloUI - OpenGL Minimal",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        windowRect.right - windowRect.left,
        windowRect.bottom - windowRect.top,
        nullptr,
        nullptr,
        instance,
        &state);
    if (hwnd == nullptr) {
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }
    ShowWindow(hwnd, smokeTest ? SW_HIDE : SW_SHOW);

    HDC deviceContext = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pixelFormatDesc{};
    pixelFormatDesc.nSize = sizeof(pixelFormatDesc);
    pixelFormatDesc.nVersion = 1;
    pixelFormatDesc.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pixelFormatDesc.iPixelType = PFD_TYPE_RGBA;
    pixelFormatDesc.cColorBits = 32;
    pixelFormatDesc.cAlphaBits = 8;
    const int pixelFormat = ChoosePixelFormat(deviceContext, &pixelFormatDesc);
    if (pixelFormat == 0 || !SetPixelFormat(deviceContext, pixelFormat, &pixelFormatDesc)) {
        ReleaseDC(hwnd, deviceContext);
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    HGLRC glContext = wglCreateContext(deviceContext);
    if (glContext == nullptr || !wglMakeCurrent(deviceContext, glContext)) {
        if (glContext != nullptr) {
            wglDeleteContext(glContext);
        }
        ReleaseDC(hwnd, deviceContext);
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    const auto createArb = reinterpret_cast<WglCreateContextAttribsArbFn>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    if (createArb != nullptr) {
        const int attribs[] = {kWglMajorArb, 3, kWglMinorArb, 3, kWglProfileMaskArb, kWglCoreBitArb, 0};
        HGLRC coreContext = createArb(deviceContext, nullptr, attribs);
        if (coreContext != nullptr) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(glContext);
            wglMakeCurrent(deviceContext, coreContext);
            glContext = coreContext;
        }
    }

    int exitCode = 0;
    {
        holo::Context ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            exitCode = 1;
        } else {
            int renderedFrames = 0;
            auto previousTime = std::chrono::steady_clock::now();
            while (state.running) {
                MSG message{};
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                    if (message.message == WM_QUIT) {
                        state.running = false;
                    }
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
                if (!state.running) {
                    break;
                }
                if (state.isMinimized) {
                    Sleep(10);
                    continue;
                }

                const auto currentTime = std::chrono::steady_clock::now();
                float deltaTime = kDefaultDeltaTime;
                if (!smokeTest && renderedFrames > 0) {
                    const float rawSeconds = std::chrono::duration<float>(currentTime - previousTime).count();
                    deltaTime = std::clamp(rawSeconds, kMinDeltaTime, kMaxDeltaTime);
                }
                previousTime = currentTime;

                glViewport(0, 0, state.width, state.height);
                glClearColor(0.09f, 0.09f, 0.13f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                buildMinimalUI(ui, state, deltaTime);
                backend.render();
                SwapBuffers(deviceContext);

                renderedFrames += 1;
                if (smokeTest && renderedFrames >= kSmokeTestFrameCount) {
                    break;
                }
            }
        }
    }

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(glContext);
    ReleaseDC(hwnd, deviceContext);
    if (IsWindow(hwnd)) {
        DestroyWindow(hwnd);
    }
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

int runMinimalOpenGL(bool smokeTest) {
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) {
        return 1;
    }

    const int fbAttribs[] = {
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
    int configCount = 0;
    GLXFBConfig* configs = glXChooseFBConfig(display, DefaultScreen(display), fbAttribs, &configCount);
    if (configs == nullptr || configCount == 0) {
        XCloseDisplay(display);
        return 1;
    }
    GLXFBConfig fbConfig = configs[0];
    XFree(configs);

    MinimalAppState state;
    XVisualInfo* visualInfo = glXGetVisualFromFBConfig(display, fbConfig);
    if (visualInfo == nullptr) {
        XCloseDisplay(display);
        return 1;
    }
    Colormap colormap = XCreateColormap(
        display,
        RootWindow(display, visualInfo->screen),
        visualInfo->visual,
        AllocNone);
    XSetWindowAttributes windowAttribs{};
    windowAttribs.colormap = colormap;
    windowAttribs.event_mask = ExposureMask | KeyPressMask | ButtonPressMask |
        ButtonReleaseMask | PointerMotionMask | StructureNotifyMask;

    Window window = XCreateWindow(
        display,
        RootWindow(display, visualInfo->screen),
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
    if (!smokeTest) {
        XMapWindow(display, window);
    }

    const auto createArb = reinterpret_cast<GlxCreateContextAttribsArbFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
    GLXContext glContext = nullptr;
    if (createArb != nullptr) {
        const int contextAttribs[] = {
            kGlxContextMajorVersionArb, 3,
            kGlxContextMinorVersionArb, 3,
            kGlxContextProfileMaskArb, kGlxContextCoreProfileBitArb,
            None
        };
        glContext = createArb(display, fbConfig, nullptr, True, contextAttribs);
    }
    if (glContext == nullptr) {
        glContext = glXCreateNewContext(display, fbConfig, GLX_RGBA_TYPE, nullptr, True);
    }
    XFree(visualInfo);
    if (glContext == nullptr || !glXMakeCurrent(display, window, glContext)) {
        if (glContext != nullptr) {
            glXDestroyContext(display, glContext);
        }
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
            auto previousTime = std::chrono::steady_clock::now();
            while (state.running) {
                while (XPending(display) > 0) {
                    XEvent event{};
                    XNextEvent(display, &event);
                    if (event.type == ConfigureNotify) {
                        if (event.xconfigure.width > 0 && event.xconfigure.height > 0) {
                            state.width = event.xconfigure.width;
                            state.height = event.xconfigure.height;
                        }
                    } else if (event.type == MotionNotify) {
                        state.mouseX = static_cast<float>(event.xmotion.x);
                        state.mouseY = static_cast<float>(event.xmotion.y);
                    } else if (event.type == ButtonPress && event.xbutton.button == Button1) {
                        state.mouseDown = true;
                    } else if (event.type == ButtonRelease && event.xbutton.button == Button1) {
                        state.mouseDown = false;
                    } else if (event.type == KeyPress && XLookupKeysym(&event.xkey, 0) == XK_Escape) {
                        state.running = false;
                    } else if (event.type == ClientMessage &&
                        static_cast<Atom>(event.xclient.data.l[0]) == wmDelete) {
                        state.running = false;
                    }
                }
                if (!state.running) {
                    break;
                }

                const auto currentTime = std::chrono::steady_clock::now();
                float deltaTime = kDefaultDeltaTime;
                if (!smokeTest && renderedFrames > 0) {
                    const float rawSeconds = std::chrono::duration<float>(currentTime - previousTime).count();
                    deltaTime = std::clamp(rawSeconds, kMinDeltaTime, kMaxDeltaTime);
                }
                previousTime = currentTime;

                glViewport(0, 0, state.width, state.height);
                glClearColor(0.09f, 0.09f, 0.13f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                buildMinimalUI(ui, state, deltaTime);
                backend.render();
                glXSwapBuffers(display, window);

                renderedFrames += 1;
                if (smokeTest && renderedFrames >= kSmokeTestFrameCount) {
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
    return runMinimalOpenGL(smokeTest);
}
