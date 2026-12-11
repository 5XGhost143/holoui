#include "Core/Holo.h"
#include "TestRegistry.h"

#include <array>
#include <cstdint>
#include <cstdlib>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <GL/glx.h>
#include <X11/Xlib.h>
#endif

#include <GL/gl.h>

namespace {
#if defined(_WIN32)

using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

constexpr int kWglContextMajorVersionArb = 0x2091;
constexpr int kWglContextMinorVersionArb = 0x2092;
constexpr int kWglContextProfileMaskArb = 0x9126;
constexpr int kWglContextCoreProfileBitArb = 0x00000001;

class ScopedTestGlContext {
public:
    ScopedTestGlContext(int width, int height) {
        _instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_OWNDC;
        windowClass.lpfnWndProc = DefWindowProcW;
        windowClass.hInstance = _instance;
        windowClass.lpszClassName = L"HoloUITestGlWindowClass";
        RegisterClassExW(&windowClass);

        RECT rect{0, 0, width, height};
        AdjustWindowRect(&rect, WS_POPUP, FALSE);

        _window = CreateWindowExW(
            0,
            windowClass.lpszClassName,
            L"HoloUITestGl",
            WS_POPUP,
            0,
            0,
            rect.right - rect.left,
            rect.bottom - rect.top,
            nullptr,
            nullptr,
            _instance,
            nullptr);
        if (_window == nullptr) {
            return;
        }

        _deviceContext = GetDC(_window);
        PIXELFORMATDESCRIPTOR descriptor{};
        descriptor.nSize = sizeof(descriptor);
        descriptor.nVersion = 1;
        descriptor.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL;
        descriptor.iPixelType = PFD_TYPE_RGBA;
        descriptor.cColorBits = 32;
        descriptor.cAlphaBits = 8;

        const int format = ChoosePixelFormat(_deviceContext, &descriptor);
        if (format == 0 || !SetPixelFormat(_deviceContext, format, &descriptor)) {
            return;
        }

        HGLRC legacy = wglCreateContext(_deviceContext);
        if (legacy == nullptr || !wglMakeCurrent(_deviceContext, legacy)) {
            return;
        }

        const auto createAttribs = reinterpret_cast<WglCreateContextAttribsArbFn>(
            wglGetProcAddress("wglCreateContextAttribsARB"));
        if (createAttribs != nullptr) {
            const int attribs[] = {
                kWglContextMajorVersionArb, 3,
                kWglContextMinorVersionArb, 3,
                kWglContextProfileMaskArb, kWglContextCoreProfileBitArb,
                0
            };
            HGLRC core = createAttribs(_deviceContext, nullptr, attribs);
            if (core != nullptr) {
                wglMakeCurrent(nullptr, nullptr);
                wglDeleteContext(legacy);
                wglMakeCurrent(_deviceContext, core);
                _glContext = core;
                return;
            }
        }

        _glContext = legacy;
    }

    ~ScopedTestGlContext() {
        wglMakeCurrent(nullptr, nullptr);
        if (_glContext != nullptr) {
            wglDeleteContext(_glContext);
        }
        if (_deviceContext != nullptr && _window != nullptr) {
            ReleaseDC(_window, _deviceContext);
        }
        if (_window != nullptr) {
            DestroyWindow(_window);
        }
        if (_instance != nullptr) {
            UnregisterClassW(L"HoloUITestGlWindowClass", _instance);
        }
    }

    bool isAvailable() const {
        return _glContext != nullptr;
    }

private:
    HINSTANCE _instance = nullptr;
    HWND _window = nullptr;
    HDC _deviceContext = nullptr;
    HGLRC _glContext = nullptr;
};

#elif defined(__linux__)

class ScopedTestGlContext {
public:
    ScopedTestGlContext(int width, int height) {
        _display = XOpenDisplay(nullptr);
        if (_display == nullptr) {
            return;
        }

        const int attribs[] = {
            GLX_RENDER_TYPE, GLX_RGBA_BIT,
            GLX_DRAWABLE_TYPE, GLX_PBUFFER_BIT,
            GLX_RED_SIZE, 8,
            GLX_GREEN_SIZE, 8,
            GLX_BLUE_SIZE, 8,
            GLX_ALPHA_SIZE, 8,
            None
        };

        int count = 0;
        GLXFBConfig* configs = glXChooseFBConfig(_display, DefaultScreen(_display), attribs, &count);
        if (configs == nullptr || count == 0) {
            return;
        }

        const int pbufferAttribs[] = {
            GLX_PBUFFER_WIDTH, width,
            GLX_PBUFFER_HEIGHT, height,
            None
        };
        _pbuffer = glXCreatePbuffer(_display, configs[0], pbufferAttribs);
        _context = glXCreateNewContext(_display, configs[0], GLX_RGBA_TYPE, nullptr, True);
        XFree(configs);

        if (_pbuffer != 0 && _context != nullptr) {
            glXMakeCurrent(_display, _pbuffer, _context);
        }
    }

    ~ScopedTestGlContext() {
        if (_display != nullptr) {
            glXMakeCurrent(_display, None, nullptr);
            if (_context != nullptr) {
                glXDestroyContext(_display, _context);
            }
            if (_pbuffer != 0) {
                glXDestroyPbuffer(_display, _pbuffer);
            }
            XCloseDisplay(_display);
        }
    }

    bool isAvailable() const {
        return _context != nullptr && _pbuffer != 0;
    }

private:
    Display* _display = nullptr;
    GLXPbuffer _pbuffer = 0;
    GLXContext _context = nullptr;
};

#endif

std::array<uint8_t, 4> readTopLeftPixel(int viewportHeight, int x, int y) {
    std::array<uint8_t, 4> pixel{};
    const int glY = viewportHeight - 1 - y;
    glReadPixels(x, glY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    return pixel;
}
}

HOLO_TEST(Render_WhenFilledRectAndClipDrawn_RendersExpectedPixelsAndRestoresState) {
    constexpr int kWidth = 128;
    constexpr int kHeight = 128;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    ui.drawList().pushClipRect(holo::Rect(20.0f, 20.0f, 40.0f, 40.0f));
    ui.drawList().addFilledRect(holo::Rect(10.0f, 10.0f, 80.0f, 80.0f), holo::rgb(255, 64, 32));
    ui.drawList().popClipRect();
    ui.endFrame();

    backend.render();
    glFinish();

    HOLO_EXPECT(glIsEnabled(GL_DEPTH_TEST) == GL_TRUE);
    HOLO_EXPECT(glIsEnabled(GL_SCISSOR_TEST) == GL_FALSE);

    const auto insideClip = readTopLeftPixel(kHeight, 30, 30);
    const auto outsideClip = readTopLeftPixel(kHeight, 15, 15);

    HOLO_EXPECT(insideClip[0] >= 250);
    HOLO_EXPECT(insideClip[1] >= 60 && insideClip[1] <= 68);
    HOLO_EXPECT(insideClip[2] >= 28 && insideClip[2] <= 36);

    HOLO_EXPECT(outsideClip[0] == 0);
    HOLO_EXPECT(outsideClip[1] == 0);
    HOLO_EXPECT(outsideClip[2] == 0);
}

HOLO_TEST(CreateTextureRgba8_WhenTexturedQuadRendered_SamplesCustomTexture) {
    constexpr int kWidth = 64;
    constexpr int kHeight = 64;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    const uint8_t greenTexel[4] = {16, 220, 80, 255};
    const holo::TextureId texture = backend.createTextureRgba8(1, 1, greenTexel);
    HOLO_EXPECT(texture != holo::kNoTexture);

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    ui.drawList().addTexturedRect(
        holo::Rect(8.0f, 8.0f, 32.0f, 32.0f),
        holo::Vec2(0.0f, 0.0f),
        holo::Vec2(1.0f, 1.0f),
        holo::rgb(255, 255, 255),
        texture);
    ui.endFrame();

    backend.render();
    glFinish();

    const auto sampled = readTopLeftPixel(kHeight, 16, 16);
    HOLO_EXPECT(sampled[0] >= 12 && sampled[0] <= 20);
    HOLO_EXPECT(sampled[1] >= 216 && sampled[1] <= 224);
    HOLO_EXPECT(sampled[2] >= 76 && sampled[2] <= 84);

    backend.destroyTexture(texture);
}

HOLO_TEST(Render_WhenRoundedBorderedGradientBoxDrawn_RoundsCornersRendersBorderAndInterpolatesGradient) {
    constexpr int kWidth = 160;
    constexpr int kHeight = 160;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    holo::ShapeStyle style;
    style.background = holo::linearGradient(90.0f, holo::rgb(255, 0, 0), holo::rgb(0, 0, 255));
    style.radii = holo::CornerRadii(28.0f);
    style.borderWidth = 6.0f;
    style.borderColor = holo::rgb(0, 255, 0);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    ui.drawList().addStyledBox(holo::Rect(20.0f, 20.0f, 120.0f, 120.0f), style);
    ui.endFrame();

    backend.render();
    glFinish();

    const auto clippedCorner = readTopLeftPixel(kHeight, 22, 22);
    HOLO_EXPECT(clippedCorner[0] == 0 && clippedCorner[1] == 0 && clippedCorner[2] == 0);

    const auto topBorder = readTopLeftPixel(kHeight, 80, 23);
    HOLO_EXPECT(topBorder[1] >= 245 && topBorder[0] <= 10 && topBorder[2] <= 10);

    const auto leftGradient = readTopLeftPixel(kHeight, 34, 80);
    const auto rightGradient = readTopLeftPixel(kHeight, 126, 80);
    HOLO_EXPECT(leftGradient[0] > leftGradient[2] + 120);
    HOLO_EXPECT(rightGradient[2] > rightGradient[0] + 120);
}

HOLO_TEST(Render_WhenOuterShadowDrawn_ProducesSoftFalloffOutsideBox) {
    constexpr int kWidth = 160;
    constexpr int kHeight = 160;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    ui.drawList().addShadow(
        holo::Rect(50.0f, 50.0f, 60.0f, 60.0f),
        holo::Shadow(0.0f, 0.0f, 20.0f, holo::rgba(255, 255, 255, 0.8f)),
        holo::CornerRadii(12.0f));
    ui.endFrame();

    backend.render();
    glFinish();

    const auto nearEdge = readTopLeftPixel(kHeight, 80, 46);
    const auto midBlur = readTopLeftPixel(kHeight, 80, 38);
    const auto farOutside = readTopLeftPixel(kHeight, 80, 5);

    HOLO_EXPECT(nearEdge[0] > midBlur[0]);
    HOLO_EXPECT(midBlur[0] > farOutside[0]);
    HOLO_EXPECT(farOutside[0] == 0);
}

HOLO_TEST(Render_WhenTextDrawn_UploadsFontAtlasAndRendersVisibleGlyphPixels) {
    constexpr int kWidth = 200;
    constexpr int kHeight = 80;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    holo::TextStyle style;
    style.fontSize = 28.0f;
    style.fontWeight = 700;
    style.color = holo::rgb(255, 220, 40);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    const holo::Vec2 measured = ui.drawText("HOLO", holo::Vec2(12.0f, 16.0f), style);
    ui.endFrame();

    HOLO_EXPECT(measured.x > 30.0f && measured.y > 20.0f);

    backend.render();
    glFinish();

    int litPixels = 0;
    for (int y = 16; y < 56; y++) {
        for (int x = 12; x < 160; x++) {
            const auto px = readTopLeftPixel(kHeight, x, y);
            if (px[0] > 100 && px[1] > 80) {
                litPixels += 1;
            }
        }
    }
    HOLO_EXPECT(litPixels > 40);
}

HOLO_TEST(Render_WhenBackdropBlurAppliedOverSharpSplitScene_BlursUnderlyingEdgeInsideGlassPanel) {
    constexpr int kWidth = 160;
    constexpr int kHeight = 120;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, kWidth / 2, kHeight);
    glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glScissor(kWidth / 2, 0, kWidth / 2, kHeight);
    glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(30)
            .top(30)
            .width(100)
            .height(60)
            .radius(12)
            .backdropBlur(12.0f));
    holo::end();
    ui.endFrame();

    backend.render();
    glFinish();

    const auto blurredSeamLeft = readTopLeftPixel(kHeight, 77, 60);
    const auto sharpSeamAboveGlass = readTopLeftPixel(kHeight, 77, 10);

    HOLO_EXPECT(sharpSeamAboveGlass[0] >= 250 && sharpSeamAboveGlass[2] <= 5);
    HOLO_EXPECT(blurredSeamLeft[0] > 40 && blurredSeamLeft[2] > 40);
}

HOLO_TEST(Render_WhenGrayscaleAndOpacityGroupApplied_DesaturatesAndCompositesChildrenWithoutDoubleAlpha) {
    constexpr int kWidth = 160;
    constexpr int kHeight = 120;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);

    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(10)
            .top(10)
            .width(50)
            .height(50)
            .background("#ff2040")
            .grayscale(1.0f));
    holo::end();

    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(80)
            .top(10)
            .width(70)
            .height(70)
            .opacity(0.5f));
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(0)
            .top(0)
            .width(50)
            .height(50)
            .background("#ffffff"));
    holo::end();
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(15)
            .top(15)
            .width(50)
            .height(50)
            .background("#ffffff"));
    holo::end();
    holo::end();

    ui.endFrame();

    backend.render();
    glFinish();

    const auto grayPx = readTopLeftPixel(kHeight, 30, 30);
    HOLO_EXPECT(grayPx[0] > 40);
    HOLO_EXPECT(std::abs(static_cast<int>(grayPx[0]) - static_cast<int>(grayPx[1])) <= 3);
    HOLO_EXPECT(std::abs(static_cast<int>(grayPx[1]) - static_cast<int>(grayPx[2])) <= 3);

    const auto overlapPx = readTopLeftPixel(kHeight, 110, 40);
    HOLO_EXPECT(overlapPx[0] >= 120 && overlapPx[0] <= 136);
}

HOLO_TEST(Render_WhenLayerBlurApplied_PreservesBackgroundOutsideBlurredElementBounds) {
    constexpr int kWidth = 160;
    constexpr int kHeight = 120;
    ScopedTestGlContext glContext(kWidth, kHeight);
    if (!glContext.isAvailable()) {
        return;
    }

    holo::Context ui;
    holo::OpenGLBackend backend(ui);
    HOLO_EXPECT(backend.isValid());

    glViewport(0, 0, kWidth, kHeight);
    glClearColor(0.0f, 0.8f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(90)
            .top(30)
            .width(40)
            .height(40)
            .background("#ff0000")
            .blur(6.0f));
    holo::end();
    ui.endFrame();

    backend.render();
    glFinish();

    const auto untouchedLeft = readTopLeftPixel(kHeight, 20, 50);
    const auto blurredCenter = readTopLeftPixel(kHeight, 110, 50);
    HOLO_EXPECT(untouchedLeft[0] <= 5 && untouchedLeft[1] >= 195);
    HOLO_EXPECT(blurredCenter[0] >= 150);
}
