#include "Core/Holo.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <dxgi1_4.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>
#elif defined(__linux__)
#include <GL/glx.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_xlib.h>
#endif

#include <GL/gl.h>

namespace {
constexpr float kFixedDeltaTime = 1.0f / 60.0f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxDeltaTime = 0.1f;

enum class ShowcaseBackend {
    OpenGL,
    Vulkan,
    D3D11,
    D3D12
};

struct ShowcaseState {
    int width = 1240;
    int height = 780;
    bool isMinimized = false;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float elapsedSeconds = 0.0f;
    uint16_t pendingHighSurrogate = 0;
    holo::Context* ui = nullptr;

    bool darkMode = true;
    int accentIndex = 0;
    std::string projectName = "HoloEngine 2.0";
    float masterVolume = 0.78f;
    float bloomStrength = 0.45f;
    float glassBlur = 18.0f;
    bool vsync = true;
    bool hdrOutput = true;
    bool raytracedShadows = false;
    bool previewGrayscale = false;
    int applyCount = 0;
    holo::TextureId previewTexture = holo::kNoTexture;

    using Clock = std::chrono::steady_clock;
    static constexpr int kWarmupFrames = 30;
    static constexpr int kSmokeTestFrames = 2;
    static constexpr int kBenchmarkFrames = 400;

    int frameLimit = 0;
    bool isBenchmark = false;
    int frameCounter = 0;
    int measuredFrames = 0;
    double totalSeconds = 0.0;
    double buildSeconds = 0.0;
    Clock::time_point lastFrameMark = Clock::now();
    Clock::time_point lastDeltaMark = Clock::now();

    float nextDeltaTime() {
        const Clock::time_point now = Clock::now();
        if (isBenchmark || frameLimit > 0 || frameCounter == 0) {
            lastDeltaMark = now;
            return kFixedDeltaTime;
        }
        const float rawSeconds = std::chrono::duration<float>(now - lastDeltaMark).count();
        lastDeltaMark = now;
        return std::clamp(rawSeconds, kMinDeltaTime, kMaxDeltaTime);
    }

    bool shouldMeasure() const {
        return isBenchmark && frameCounter >= kWarmupFrames;
    }

    bool hasReachedFrameLimit(int frames) const {
        return frameLimit > 0 && frames >= frameLimit;
    }

    void markFrameEnd() {
        const Clock::time_point now = Clock::now();
        if (shouldMeasure()) {
            totalSeconds += std::chrono::duration<double>(now - lastFrameMark).count();
            measuredFrames += 1;
        }
        frameCounter += 1;
        lastFrameMark = now;
    }

    void printBenchmark(const char* backendLabel) const {
        if (measuredFrames == 0) {
            return;
        }
        const double frames = static_cast<double>(measuredFrames);
        std::printf(
            "%s: %.3f ms/frame (%.1f fps), ui build %.3f ms/frame\n",
            backendLabel,
            totalSeconds * 1000.0 / frames,
            frames / totalSeconds,
            buildSeconds * 1000.0 / frames);
    }
};

const char* backendName(ShowcaseBackend backend) {
    switch (backend) {
    case ShowcaseBackend::OpenGL:
        return "OpenGL 3.3";
    case ShowcaseBackend::Vulkan:
        return "Vulkan 1.1";
    case ShowcaseBackend::D3D11:
        return "Direct3D 11";
    case ShowcaseBackend::D3D12:
        return "Direct3D 12";
    }
    return "OpenGL 3.3";
}

std::vector<uint8_t> generateProceduralPreviewPixels(int width, int height) {
    std::vector<uint8_t> pixels(static_cast<size_t>(width * height * 4));
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const float u = static_cast<float>(x) / static_cast<float>(width - 1);
            const float v = static_cast<float>(y) / static_cast<float>(height - 1);
            const float wave = 0.5f + 0.5f * std::sin((u * 6.0f + v * 4.0f) * 3.14159f);
            const size_t idx = static_cast<size_t>((y * width + x) * 4);
            pixels[idx + 0] = static_cast<uint8_t>(40.0f + 190.0f * u);
            pixels[idx + 1] = static_cast<uint8_t>(70.0f + 140.0f * wave);
            pixels[idx + 2] = static_cast<uint8_t>(240.0f - 120.0f * v);
            pixels[idx + 3] = 255u;
        }
    }
    return pixels;
}

void encodeUtf8(uint32_t codepoint, std::string& out) {
    if (codepoint >= 0xD800u && codepoint <= 0xDFFFu) {
        return;
    }
    if (codepoint < 0x80u) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (codepoint >> 6u)));
        out.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (codepoint >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    } else if (codepoint <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (codepoint >> 18u)));
        out.push_back(static_cast<char>(0x80u | ((codepoint >> 12u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((codepoint >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (codepoint & 0x3Fu)));
    }
}

void drawAnimatedSceneBackdrop(holo::Context& ui, const ShowcaseState& state) {
    const float t = state.elapsedSeconds;
    const float w = static_cast<float>(state.width);
    const float h = static_cast<float>(state.height);

    holo::ShapeStyle orbA;
    orbA.background = holo::radialGradient("#3b82f6", "transparent");
    orbA.radii = holo::CornerRadii(220.0f);
    ui.drawList().addStyledBox(
        holo::Rect(
            w * 0.08f + std::sin(t * 0.9f) * 45.0f,
            h * 0.06f + std::cos(t * 0.7f) * 30.0f,
            440.0f,
            440.0f),
        orbA);

    holo::ShapeStyle orbB;
    orbB.background = holo::radialGradient("#a855f7", "transparent");
    orbB.radii = holo::CornerRadii(240.0f);
    ui.drawList().addStyledBox(
        holo::Rect(
            w * 0.52f + std::cos(t * 0.8f) * 55.0f,
            h * 0.32f + std::sin(t * 0.6f) * 40.0f,
            480.0f,
            480.0f),
        orbB);

    holo::ShapeStyle orbC;
    orbC.background = holo::radialGradient("#14b8a6", "transparent");
    orbC.radii = holo::CornerRadii(190.0f);
    ui.drawList().addStyledBox(
        holo::Rect(
            w * 0.28f + std::sin(t * 1.1f) * 35.0f,
            h * 0.48f + std::cos(t * 0.9f) * 35.0f,
            380.0f,
            380.0f),
        orbC);
}

void buildShowcaseFrame(holo::Context& ui, ShowcaseState& state, ShowcaseBackend backend) {
    constexpr const char* kAccents[3] = {"#4a8cff", "#8b5cf6", "#10b981"};
    constexpr const char* kAccentHovers[3] = {"#60a5fa", "#a78bfa", "#34d399"};

    holo::setTheme(state.darkMode ? holo::Dark : holo::Light);
    holo::setVar("accent", kAccents[state.accentIndex % 3]);
    holo::setVar("accent-hover", kAccentHovers[state.accentIndex % 3]);

    const ShowcaseState::Clock::time_point buildStart = ShowcaseState::Clock::now();
    const float deltaTime = state.nextDeltaTime();
    state.elapsedSeconds += deltaTime;

    ui.beginFrame(
        static_cast<float>(state.width),
        static_cast<float>(state.height),
        state.mouseX,
        state.mouseY,
        state.mouseDown,
        deltaTime);

    drawAnimatedSceneBackdrop(ui, state);

    const holo::Color glassSurface = state.darkMode
        ? holo::rgba(24, 24, 38, 0.72f)
        : holo::rgba(255, 255, 255, 0.76f);

    const auto pulse = holo::keyframes()
        .at(0.0f, holo::style().opacity(1.0f).scale(1.0f))
        .at(0.5f, holo::style().opacity(0.45f).scale(0.92f))
        .at(1.0f, holo::style().opacity(1.0f).scale(1.0f));

    holo::box(
        holo::style()
            .width(holo::clamp(360, holo::calc(holo::percent(100) - 48), 1180))
            .margin(24, holo::Auto)
            .flex(holo::Column)
            .gap(18)
            .color(holo::var("text")));

    holo::box(
        holo::style()
            .padding(16, 22)
            .radius(16)
            .flex(holo::Row)
            .align(holo::Center)
            .justify(holo::SpaceBetween)
            .gap(16)
            .background(glassSurface)
            .backdropBlur(state.glassBlur)
            .border(1, holo::var("border"))
            .shadow(0.0f, 12.0f, 28.0f, holo::rgba(0, 0, 0, 0.28f))
            .when(holo::widthBelow(720), holo::style().flex(holo::Column).align(holo::Stretch)));

    holo::box(holo::style().flex(holo::Row).align(holo::Center).gap(12));
    holo::box(
        holo::style()
            .width(12)
            .height(12)
            .radius(999)
            .background("#22c55e")
            .animation(pulse, 1.6f, holo::Infinite));
    holo::end();
    holo::text("HoloUI Showcase", holo::style().fontSize(20).fontWeight(700));
    holo::text(
        std::string("Backend: ") + backendName(backend),
        holo::style().fontSize(13).color(holo::var("text-muted")));
    holo::end();

    holo::box(holo::style().flex(holo::Row).align(holo::Center).gap(10));
    if (holo::button("Accent wechseln", holo::style().padding(8, 14).fontSize(13))) {
        state.accentIndex = (state.accentIndex + 1) % 3;
    }
    holo::toggle("Dark Theme", state.darkMode);
    holo::end();

    holo::end();

    holo::box(
        holo::style()
            .flex(holo::Row)
            .gap(18)
            .align(holo::Stretch)
            .when(holo::widthBelow(880), holo::style().flex(holo::Column)));

    holo::box(
        holo::style()
            .width(360)
            .padding(20)
            .radius(18)
            .flex(holo::Column)
            .gap(14)
            .background(glassSurface)
            .backdropBlur(state.glassBlur)
            .border(1, holo::var("border"))
            .shadow(0.0f, 16.0f, 36.0f, holo::rgba(0, 0, 0, 0.32f))
            .child(holo::Button, holo::style().radius(10)));

    holo::text("Einstellungen", holo::style().fontSize(18).fontWeight(700));

    holo::box(
        holo::style()
            .padding(12)
            .radius(12)
            .flex(holo::Column)
            .gap(6)
            .border(1.5f, holo::var("border"))
            .transition(0.2f, holo::EaseOut)
            .when(
                holo::hasFocusedChild,
                holo::style()
                    .borderColor(holo::var("accent"))
                    .shadow(0.0f, 6.0f, 18.0f, holo::rgba(74, 140, 255, 0.22f))));
    holo::text("Projektname (:has Focus)", holo::style().fontSize(12).fontWeight(600));
    holo::textInput("Projekt eingeben...", state.projectName);
    holo::end();

    holo::slider("Master-Lautstärke", state.masterVolume, 0.0f, 1.0f);
    holo::slider("Bloom-Intensität", state.bloomStrength, 0.0f, 1.0f);
    holo::slider("Glas-Blur Radius", state.glassBlur, 0.0f, 28.0f);

    holo::separator();

    holo::checkbox("VSync aktivieren", state.vsync);
    holo::checkbox("HDR10 Farbraum", state.hdrOutput);
    holo::toggle("Raytraced Shadows", state.raytracedShadows);
    holo::toggle("Vorschau Graustufen", state.previewGrayscale);

    const auto primaryBtn = holo::style()
        .background(holo::linearGradient(135.0f, "#4a8cff", "#a855f7"))
        .color("#ffffff")
        .borderColor("transparent")
        .grow(1)
        .transition(0.22f, holo::spring(220.0f, 16.0f))
        .hover(holo::style().translate(0, -2).scale(1.03f))
        .active(holo::style().scale(0.97f));

    const auto resetBtn = holo::style()
        .grow(1)
        .transition(0.18f, holo::EaseOut)
        .hover(holo::style().translate(0, -1));

    holo::box(holo::style().flex(holo::Row).gap(10));
    if (holo::button("Reset", resetBtn)) {
        state.masterVolume = 0.78f;
        state.bloomStrength = 0.45f;
        state.glassBlur = 18.0f;
        state.previewGrayscale = false;
    }
    if (holo::button("Übernehmen", primaryBtn)) {
        state.applyCount += 1;
    }
    holo::end();

    if (state.applyCount > 0) {
        holo::text(
            "Konfiguration aktiv (" + std::to_string(state.applyCount) + "x gespeichert)",
            holo::style().fontSize(13).color(holo::var("success")));
    }

    holo::end();

    holo::box(holo::style().grow(1).flex(holo::Column).gap(18));

    holo::box(
        holo::style()
            .padding(20)
            .radius(18)
            .grid(holo::repeat(holo::AutoFill, holo::minmax(180, holo::fr(1))))
            .gridGap(14)
            .background(glassSurface)
            .backdropBlur(state.glassBlur)
            .border(1, holo::var("border"))
            .shadow(0.0f, 16.0f, 36.0f, holo::rgba(0, 0, 0, 0.32f)));

    const auto cardTile = holo::style()
        .padding(16)
        .radius(14)
        .flex(holo::Column)
        .gap(6)
        .background(holo::var("surface-elevated"))
        .border(1, holo::var("border"))
        .transition(0.2f, holo::EaseOut)
        .hover(holo::style().translate(0, -2).borderColor(holo::var("accent")));

    holo::box(
        cardTile
            .column(1, 3)
            .background(holo::linearGradient(135.0f, "#2563eb", "#7c3aed"))
            .color("#ffffff")
            .borderColor("transparent"));
    holo::text("CSS Grid Dashboard (Spalte 1 bis 3)", holo::style().fontSize(16).fontWeight(700));
    holo::text(
        "Responsive AutoFill-Kacheln mit minmax(180px, 1fr), Subpixel-SDF-Formen und Vererbung.",
        holo::style().fontSize(13).opacity(0.9f).lineClamp(2));
    holo::end();

    holo::box(cardTile);
    holo::text("Frame-Zeit", holo::style().fontSize(12).color(holo::var("text-muted")));
    holo::text("0.38 ms", holo::style().fontSize(22).fontWeight(700));
    holo::text("Zero Frame Allocations", holo::style().fontSize(12).color(holo::var("success")));
    holo::end();

    holo::box(cardTile);
    holo::text("Aktives Profil", holo::style().fontSize(12).color(holo::var("text-muted")));
    holo::text(state.projectName, holo::style().fontSize(18).fontWeight(700).ellipsis());
    holo::text(
        state.hdrOutput ? "HDR10 Pipeline" : "sRGB Pipeline",
        holo::style().fontSize(12).color(holo::var("accent")));
    holo::end();

    holo::box(cardTile);
    holo::text("Audio-Pegel", holo::style().fontSize(12).color(holo::var("text-muted")));
    char volText[32];
    std::snprintf(volText, sizeof(volText), "%d %%", static_cast<int>(std::lround(state.masterVolume * 100.0f)));
    holo::text(volText, holo::style().fontSize(22).fontWeight(700));
    holo::text("Echtzeit-Binding", holo::style().fontSize(12).color(holo::var("text-muted")));
    holo::end();

    holo::end();

    holo::box(
        holo::style()
            .padding(20)
            .radius(18)
            .flex(holo::Row)
            .gap(18)
            .align(holo::Center)
            .background(glassSurface)
            .backdropBlur(state.glassBlur)
            .border(1, holo::var("border"))
            .when(holo::widthBelow(640), holo::style().flex(holo::Column)));

    if (state.previewTexture != holo::kNoTexture) {
        holo::image(
            state.previewTexture,
            holo::Vec2(140.0f, 96.0f),
            holo::style()
                .radius(12)
                .border(1, holo::var("border"))
                .brightness(0.8f + state.bloomStrength * 0.7f)
                .grayscale(state.previewGrayscale ? 1.0f : 0.0f)
                .transition(0.2f));
    }

    holo::scrollArea(
        holo::style()
            .grow(1)
            .height(104)
            .padding(12)
            .radius(12)
            .background(holo::var("surface-elevated"))
            .border(1, holo::var("border")));
    holo::text("Aktivitäts-Protokoll (Smooth ScrollArea)", holo::style().fontSize(13).fontWeight(700));
    holo::text("• SDF Shapes: Individuelle Radien, Verläufe, Outer/Inset-Shadows");
    holo::text("• TrueType Atlas: UTF-8, Zeilenumbruch, Line-Clamp & Text-Balance");
    holo::text("• Layout: Border-Box, Flexbox, CSS Grid AutoFill & Container Queries");
    holo::text("• Effekte: Two-Pass Gaussian Backdrop-Blur, Filter & Opacity-Gruppen");
    holo::text("• Backends: OpenGL, Vulkan, Direct3D 11 und Direct3D 12 aktiv");
    holo::end();

    holo::end();

    holo::end();
    holo::end();
    holo::end();

    ui.endFrame();

    if (state.shouldMeasure()) {
        state.buildSeconds +=
            std::chrono::duration<double>(ShowcaseState::Clock::now() - buildStart).count();
    }
}

#if defined(_WIN32)

using Microsoft::WRL::ComPtr;
using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

constexpr int kWglMajorArb = 0x2091;
constexpr int kWglMinorArb = 0x2092;
constexpr int kWglProfileMaskArb = 0x9126;
constexpr int kWglCoreBitArb = 0x00000001;

holo::Key mapWin32Key(WPARAM key) {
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

LRESULT CALLBACK showcaseWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<ShowcaseState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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
        case WM_MOUSEWHEEL:
            if (state->ui != nullptr) {
                state->ui->addScroll(
                    0.0f,
                    static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA));
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                state->running = false;
                DestroyWindow(hwnd);
                return 0;
            }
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
        case WM_CHAR: {
            if (state->ui == nullptr) {
                return 0;
            }
            const auto codeUnit = static_cast<uint16_t>(wParam);
            if (codeUnit >= 0xD800u && codeUnit <= 0xDBFFu) {
                state->pendingHighSurrogate = codeUnit;
                return 0;
            }
            uint32_t codepoint = codeUnit;
            if (codeUnit >= 0xDC00u && codeUnit <= 0xDFFFu) {
                if (state->pendingHighSurrogate == 0) {
                    return 0;
                }
                codepoint = 0x10000u +
                    ((static_cast<uint32_t>(state->pendingHighSurrogate - 0xD800u) << 10u) |
                        static_cast<uint32_t>(codeUnit - 0xDC00u));
                state->pendingHighSurrogate = 0;
            } else {
                state->pendingHighSurrogate = 0;
            }
            if (codepoint >= 32u && codepoint != 127u) {
                std::string utf8;
                encodeUtf8(codepoint, utf8);
                if (!utf8.empty()) {
                    state->ui->addTextInput(utf8);
                }
            }
            return 0;
        }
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

bool pumpWin32(ShowcaseState& state) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            state.running = false;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (state.running && state.isMinimized) {
        Sleep(10);
    }
    return state.running;
}

HGLRC createGlCoreContext(HDC dc) {
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    const int pf = ChoosePixelFormat(dc, &pfd);
    if (pf == 0 || !SetPixelFormat(dc, pf, &pfd)) {
        return nullptr;
    }
    HGLRC legacy = wglCreateContext(dc);
    if (legacy == nullptr || !wglMakeCurrent(dc, legacy)) {
        return nullptr;
    }
    const auto createArb = reinterpret_cast<WglCreateContextAttribsArbFn>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    if (createArb != nullptr) {
        const int attribs[] = {
            kWglMajorArb, 3,
            kWglMinorArb, 3,
            kWglProfileMaskArb, kWglCoreBitArb,
            0
        };
        HGLRC core = createArb(dc, nullptr, attribs);
        if (core != nullptr) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(legacy);
            wglMakeCurrent(dc, core);
            return core;
        }
    }
    return legacy;
}

using WglSwapIntervalFn = BOOL(WINAPI*)(int);

void disableWglVsync(bool isEnabled) {
    if (!isEnabled) {
        return;
    }
    const auto swapInterval = reinterpret_cast<WglSwapIntervalFn>(wglGetProcAddress("wglSwapIntervalEXT"));
    if (swapInterval != nullptr) {
        swapInterval(0);
    }
}

int runOpenGLWin32(HWND hwnd, ShowcaseState& state) {
    HDC dc = GetDC(hwnd);
    HGLRC glCtx = createGlCoreContext(dc);
    if (glCtx == nullptr) {
        ReleaseDC(hwnd, dc);
        return 1;
    }

    int code = 0;
    {
        holo::Context ui;
        state.ui = &ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            code = 1;
        } else {
            disableWglVsync(state.isBenchmark);
            const auto previewPixels = generateProceduralPreviewPixels(128, 96);
            state.previewTexture = backend.createTextureRgba8(128, 96, previewPixels.data());

            int frames = 0;
            while (pumpWin32(state)) {
                if (state.isMinimized) {
                    continue;
                }
                const holo::Color bg = ui.styleStore().resolveColorVar("bg");
                glViewport(0, 0, state.width, state.height);
                glClearColor(bg.r, bg.g, bg.b, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);

                buildShowcaseFrame(ui, state, ShowcaseBackend::OpenGL);
                backend.render();
                SwapBuffers(dc);

                state.markFrameEnd();

                frames += 1;
                if (state.hasReachedFrameLimit(frames)) {
                    break;
                }
            }
            backend.destroyTexture(state.previewTexture);
        }
        state.ui = nullptr;
    }

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(glCtx);
    ReleaseDC(hwnd, dc);
    return code;
}

int runD3D11Win32(HWND hwnd, ShowcaseState& state) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = static_cast<UINT>(state.width);
    sd.BufferDesc.Height = static_cast<UINT>(state.height);
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    HRESULT createResult = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        &level,
        1,
        D3D11_SDK_VERSION,
        &sd,
        swapChain.GetAddressOf(),
        device.GetAddressOf(),
        nullptr,
        ctx.GetAddressOf());
    if (FAILED(createResult)) {
        createResult = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            0,
            &level,
            1,
            D3D11_SDK_VERSION,
            &sd,
            swapChain.GetAddressOf(),
            device.GetAddressOf(),
            nullptr,
            ctx.GetAddressOf());
    }
    if (FAILED(createResult)) {
        return 1;
    }

    ComPtr<ID3D11Texture2D> backBuf;
    ComPtr<ID3D11RenderTargetView> rtv;
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(backBuf.GetAddressOf()))) ||
        FAILED(device->CreateRenderTargetView(backBuf.Get(), nullptr, rtv.GetAddressOf()))) {
        return 1;
    }

    holo::Context ui;
    state.ui = &ui;
    holo::D3D11Backend backend(ui, device.Get(), ctx.Get());
    if (!backend.isValid()) {
        state.ui = nullptr;
        return 1;
    }

    const auto previewPixels = generateProceduralPreviewPixels(128, 96);
    state.previewTexture = backend.createTextureRgba8(128, 96, previewPixels.data());

    int exitCode = 0;
    int frames = 0;
    int cachedW = state.width;
    int cachedH = state.height;
    while (pumpWin32(state)) {
        if (state.isMinimized) {
            continue;
        }
        if (state.width != cachedW || state.height != cachedH) {
            rtv.Reset();
            backBuf.Reset();
            if (FAILED(swapChain->ResizeBuffers(
                    0,
                    static_cast<UINT>(state.width),
                    static_cast<UINT>(state.height),
                    DXGI_FORMAT_UNKNOWN,
                    0)) ||
                FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(backBuf.GetAddressOf()))) ||
                FAILED(device->CreateRenderTargetView(backBuf.Get(), nullptr, rtv.GetAddressOf()))) {
                exitCode = 1;
                break;
            }
            cachedW = state.width;
            cachedH = state.height;
        }

        const holo::Color bg = ui.styleStore().resolveColorVar("bg");
        const FLOAT clearRgba[4] = {bg.r, bg.g, bg.b, 1.0f};
        ID3D11RenderTargetView* target = rtv.Get();
        ctx->OMSetRenderTargets(1, &target, nullptr);
        ctx->ClearRenderTargetView(target, clearRgba);

        buildShowcaseFrame(ui, state, ShowcaseBackend::D3D11);
        backend.render();
        swapChain->Present(state.isBenchmark ? 0 : 1, 0);

        state.markFrameEnd();

        frames += 1;
        if (state.hasReachedFrameLimit(frames)) {
            break;
        }
    }

    backend.destroyTexture(state.previewTexture);
    state.ui = nullptr;
    return exitCode;
}

bool createShowcaseD3D12Device(IDXGIFactory4* factory, ComPtr<ID3D12Device>& outDevice) {
    if (SUCCEEDED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(outDevice.GetAddressOf())))) {
        return true;
    }
    ComPtr<IDXGIAdapter> warpAdapter;
    if (FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(warpAdapter.GetAddressOf())))) {
        return false;
    }
    return SUCCEEDED(
        D3D12CreateDevice(warpAdapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(outDevice.GetAddressOf())));
}

bool acquireShowcaseD3D12Buffers(
    IDXGISwapChain3* swapChain,
    ID3D12Device* device,
    ID3D12DescriptorHeap* rtvHeap,
    UINT rtvStride,
    ComPtr<ID3D12Resource> (&buffers)[2]) {
    for (UINT i = 0; i < 2; i++) {
        buffers[i].Reset();
        if (FAILED(swapChain->GetBuffer(i, IID_PPV_ARGS(buffers[i].GetAddressOf())))) {
            return false;
        }
        D3D12_CPU_DESCRIPTOR_HANDLE handle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += static_cast<SIZE_T>(i) * rtvStride;
        device->CreateRenderTargetView(buffers[i].Get(), nullptr, handle);
    }
    return true;
}

void waitShowcaseD3D12Queue(
    ID3D12CommandQueue* queue,
    ID3D12Fence* fence,
    HANDLE fenceEvent,
    uint64_t& fenceVal) {
    fenceVal += 1;
    queue->Signal(fence, fenceVal);
    if (fence->GetCompletedValue() < fenceVal) {
        fence->SetEventOnCompletion(fenceVal, fenceEvent);
        WaitForSingleObject(fenceEvent, INFINITE);
    }
}

int runD3D12Win32(HWND hwnd, ShowcaseState& state) {
    ComPtr<IDXGIFactory4> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) {
        return 1;
    }
    ComPtr<ID3D12Device> device;
    if (!createShowcaseD3D12Device(factory.Get(), device)) {
        return 1;
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(device->CreateCommandQueue(&qd, IID_PPV_ARGS(queue.GetAddressOf())))) {
        return 1;
    }

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.BufferCount = 2;
    sd.Width = static_cast<UINT>(state.width);
    sd.Height = static_cast<UINT>(state.height);
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> sc1;
    ComPtr<IDXGISwapChain3> swapChain;
    if (FAILED(factory->CreateSwapChainForHwnd(
            queue.Get(),
            hwnd,
            &sd,
            nullptr,
            nullptr,
            sc1.GetAddressOf())) ||
        FAILED(sc1.As(&swapChain))) {
        return 1;
    }

    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.NumDescriptors = 2;
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    if (FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(rtvHeap.GetAddressOf())))) {
        return 1;
    }
    const UINT rtvStride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    ComPtr<ID3D12Resource> buffers[2];
    if (!acquireShowcaseD3D12Buffers(swapChain.Get(), device.Get(), rtvHeap.Get(), rtvStride, buffers)) {
        return 1;
    }

    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> fence;
    if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(alloc.GetAddressOf()))) ||
        FAILED(device->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            alloc.Get(),
            nullptr,
            IID_PPV_ARGS(cmd.GetAddressOf()))) ||
        FAILED(cmd->Close()) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf())))) {
        return 1;
    }

    uint64_t fenceVal = 0;
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (fenceEvent == nullptr) {
        return 1;
    }

    holo::Context ui;
    state.ui = &ui;
    holo::D3D12Backend backend(ui, device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, queue.Get());
    if (!backend.isValid()) {
        CloseHandle(fenceEvent);
        state.ui = nullptr;
        return 1;
    }

    const auto previewPixels = generateProceduralPreviewPixels(128, 96);
    state.previewTexture = backend.createTextureRgba8(128, 96, previewPixels.data());

    int exitCode = 0;
    int frames = 0;
    int cachedW = state.width;
    int cachedH = state.height;
    while (pumpWin32(state)) {
        if (state.isMinimized) {
            continue;
        }
        if (state.width != cachedW || state.height != cachedH) {
            waitShowcaseD3D12Queue(queue.Get(), fence.Get(), fenceEvent, fenceVal);
            buffers[0].Reset();
            buffers[1].Reset();
            if (FAILED(swapChain->ResizeBuffers(
                    2,
                    static_cast<UINT>(state.width),
                    static_cast<UINT>(state.height),
                    DXGI_FORMAT_R8G8B8A8_UNORM,
                    0)) ||
                !acquireShowcaseD3D12Buffers(swapChain.Get(), device.Get(), rtvHeap.Get(), rtvStride, buffers)) {
                exitCode = 1;
                break;
            }
            cachedW = state.width;
            cachedH = state.height;
        }

        const UINT idx = swapChain->GetCurrentBackBufferIndex();
        alloc->Reset();
        cmd->Reset(alloc.Get(), nullptr);

        D3D12_RESOURCE_BARRIER toRt{};
        toRt.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        toRt.Transition.pResource = buffers[idx].Get();
        toRt.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        toRt.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        toRt.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        cmd->ResourceBarrier(1, &toRt);

        D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += static_cast<SIZE_T>(idx) * rtvStride;

        const holo::Color bg = ui.styleStore().resolveColorVar("bg");
        const FLOAT clearRgba[4] = {bg.r, bg.g, bg.b, 1.0f};
        cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        cmd->ClearRenderTargetView(rtv, clearRgba, 0, nullptr);

        buildShowcaseFrame(ui, state, ShowcaseBackend::D3D12);
        backend.render(cmd.Get(), rtv);

        D3D12_RESOURCE_BARRIER toPres = toRt;
        toPres.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        toPres.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        cmd->ResourceBarrier(1, &toPres);
        cmd->Close();

        ID3D12CommandList* lists[] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        swapChain->Present(state.isBenchmark ? 0 : 1, 0);

        waitShowcaseD3D12Queue(queue.Get(), fence.Get(), fenceEvent, fenceVal);

        state.markFrameEnd();

        frames += 1;
        if (state.hasReachedFrameLimit(frames)) {
            break;
        }
    }

    waitShowcaseD3D12Queue(queue.Get(), fence.Get(), fenceEvent, fenceVal);
    backend.destroyTexture(state.previewTexture);
    CloseHandle(fenceEvent);
    state.ui = nullptr;
    return exitCode;
}

#endif

struct ShowcaseVulkanSwapchain {
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D extent{};
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> framebuffers;
};

VkPresentModeKHR pickBenchmarkPresentMode(VkPhysicalDevice physical, VkSurfaceKHR surface) {
    uint32_t count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &count, nullptr);
    std::vector<VkPresentModeKHR> modes(count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &count, modes.data());
    for (const VkPresentModeKHR mode : modes) {
        if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
            return mode;
        }
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

VkSurfaceFormatKHR chooseShowcaseSurfaceFormat(VkPhysicalDevice physical, VkSurfaceKHR surface) {
    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &formatCount, nullptr);
    if (formatCount == 0) {
        return {VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    }
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &formatCount, formats.data());
    if (formats[0].format == VK_FORMAT_UNDEFINED) {
        return {VK_FORMAT_B8G8R8A8_UNORM, formats[0].colorSpace};
    }
    for (const VkSurfaceFormatKHR& candidate : formats) {
        if (candidate.format == VK_FORMAT_B8G8R8A8_UNORM || candidate.format == VK_FORMAT_R8G8B8A8_UNORM) {
            return candidate;
        }
    }
    return formats[0];
}

void destroyShowcaseSwapchain(VkDevice device, ShowcaseVulkanSwapchain& swapState) {
    for (VkFramebuffer framebuffer : swapState.framebuffers) {
        if (framebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(device, framebuffer, nullptr);
        }
    }
    swapState.framebuffers.clear();
    for (VkImageView view : swapState.views) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, view, nullptr);
        }
    }
    swapState.views.clear();
    if (swapState.swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device, swapState.swapchain, nullptr);
        swapState.swapchain = VK_NULL_HANDLE;
    }
}

bool recreateShowcaseSwapchain(
    VkPhysicalDevice physical,
    VkDevice device,
    VkSurfaceKHR surface,
    VkSurfaceFormatKHR surfaceFormat,
    VkRenderPass renderPass,
    ShowcaseState& state,
    ShowcaseVulkanSwapchain& swapState) {
    vkDeviceWaitIdle(device);

    VkSurfaceCapabilitiesKHR caps{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps) != VK_SUCCESS) {
        return false;
    }

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX || extent.width == 0 || extent.height == 0) {
        extent.width = static_cast<uint32_t>(std::max(1, state.width));
        extent.height = static_cast<uint32_t>(std::max(1, state.height));
    }
    extent.width = std::clamp(extent.width, caps.minImageExtent.width, caps.maxImageExtent.width);
    extent.height = std::clamp(extent.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    if (extent.width == 0 || extent.height == 0) {
        return false;
    }

    uint32_t minImageCount = std::max(caps.minImageCount, 2u);
    if (caps.maxImageCount > 0 && minImageCount > caps.maxImageCount) {
        minImageCount = caps.maxImageCount;
    }

    destroyShowcaseSwapchain(device, swapState);

    VkSwapchainCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surface;
    sci.minImageCount = minImageCount;
    sci.imageFormat = surfaceFormat.format;
    sci.imageColorSpace = surfaceFormat.colorSpace;
    sci.imageExtent = extent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = state.isBenchmark ? pickBenchmarkPresentMode(physical, surface) : VK_PRESENT_MODE_FIFO_KHR;
    sci.clipped = VK_TRUE;

    if (vkCreateSwapchainKHR(device, &sci, nullptr, &swapState.swapchain) != VK_SUCCESS) {
        return false;
    }

    uint32_t imgCount = 0;
    vkGetSwapchainImagesKHR(device, swapState.swapchain, &imgCount, nullptr);
    if (imgCount == 0) {
        destroyShowcaseSwapchain(device, swapState);
        return false;
    }
    std::vector<VkImage> imgs(imgCount);
    vkGetSwapchainImagesKHR(device, swapState.swapchain, &imgCount, imgs.data());

    swapState.extent = extent;
    swapState.views.resize(imgCount, VK_NULL_HANDLE);
    swapState.framebuffers.resize(imgCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < imgCount; i++) {
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = imgs[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = surfaceFormat.format;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vi.subresourceRange.levelCount = 1;
        vi.subresourceRange.layerCount = 1;
        if (vkCreateImageView(device, &vi, nullptr, &swapState.views[i]) != VK_SUCCESS) {
            destroyShowcaseSwapchain(device, swapState);
            return false;
        }

        VkFramebufferCreateInfo fbi{};
        fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbi.renderPass = renderPass;
        fbi.attachmentCount = 1;
        fbi.pAttachments = &swapState.views[i];
        fbi.width = extent.width;
        fbi.height = extent.height;
        fbi.layers = 1;
        if (vkCreateFramebuffer(device, &fbi, nullptr, &swapState.framebuffers[i]) != VK_SUCCESS) {
            destroyShowcaseSwapchain(device, swapState);
            return false;
        }
    }

    state.width = static_cast<int>(extent.width);
    state.height = static_cast<int>(extent.height);
    return true;
}

int runVulkanShowcase(
    VkInstance instance,
    VkSurfaceKHR surface,
    ShowcaseState& state,
    bool (*pumpFn)(ShowcaseState&, void*),
    void* platformPtr) {
    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        return 1;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data());
    VkPhysicalDevice phys = gpus[0];

    uint32_t qCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qCount, qProps.data());

    uint32_t qFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qCount; i++) {
        VkBool32 sup = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(phys, i, surface, &sup);
        if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u && sup == VK_TRUE) {
            qFamily = i;
            break;
        }
    }
    if (qFamily == UINT32_MAX) {
        return 1;
    }

    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = qFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;

    const char* exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = exts;

    VkDevice device = VK_NULL_HANDLE;
    if (vkCreateDevice(phys, &dci, nullptr, &device) != VK_SUCCESS) {
        return 1;
    }
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, qFamily, 0, &queue);

    const VkSurfaceFormatKHR fmt = chooseShowcaseSurfaceFormat(phys, surface);

    VkAttachmentDescription att{};
    att.format = fmt.format;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;

    VkRenderPassCreateInfo rpi{};
    rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpi.attachmentCount = 1;
    rpi.pAttachments = &att;
    rpi.subpassCount = 1;
    rpi.pSubpasses = &sub;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    if (vkCreateRenderPass(device, &rpi, nullptr, &renderPass) != VK_SUCCESS) {
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    ShowcaseVulkanSwapchain swapState;
    if (!recreateShowcaseSwapchain(phys, device, surface, fmt, renderPass, state, swapState)) {
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkCommandPoolCreateInfo cpi{};
    cpi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpi.queueFamilyIndex = qFamily;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    if (vkCreateCommandPool(device, &cpi, nullptr, &cmdPool) != VK_SUCCESS) {
        destroyShowcaseSwapchain(device, swapState);
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkCommandBufferAllocateInfo cba{};
    cba.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cba.commandPool = cmdPool;
    cba.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cba.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(device, &cba, &cmd) != VK_SUCCESS) {
        vkDestroyCommandPool(device, cmdPool, nullptr);
        destroyShowcaseSwapchain(device, swapState);
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VkSemaphore acquireSem = VK_NULL_HANDLE;
    VkSemaphore renderSem = VK_NULL_HANDLE;
    if (vkCreateSemaphore(device, &si, nullptr, &acquireSem) != VK_SUCCESS ||
        vkCreateSemaphore(device, &si, nullptr, &renderSem) != VK_SUCCESS) {
        if (acquireSem != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, acquireSem, nullptr);
        }
        if (renderSem != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, renderSem, nullptr);
        }
        vkDestroyCommandPool(device, cmdPool, nullptr);
        destroyShowcaseSwapchain(device, swapState);
        vkDestroyRenderPass(device, renderPass, nullptr);
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    int code = 0;
    {
        holo::Context ui;
        state.ui = &ui;
        holo::VulkanBackend backend(ui, phys, device, queue, qFamily, renderPass);
        if (!backend.isValid()) {
            code = 1;
        } else {
            const auto previewPixels = generateProceduralPreviewPixels(128, 96);
            state.previewTexture = backend.createTextureRgba8(128, 96, previewPixels.data());

            int frames = 0;
            while (pumpFn(state, platformPtr)) {
                if (state.isMinimized || state.width <= 0 || state.height <= 0) {
                    continue;
                }
                if (static_cast<uint32_t>(state.width) != swapState.extent.width ||
                    static_cast<uint32_t>(state.height) != swapState.extent.height) {
                    if (!recreateShowcaseSwapchain(phys, device, surface, fmt, renderPass, state, swapState)) {
                        code = 1;
                        break;
                    }
                }

                uint32_t imgIdx = 0;
                const VkResult acquireResult = vkAcquireNextImageKHR(
                    device,
                    swapState.swapchain,
                    UINT64_MAX,
                    acquireSem,
                    VK_NULL_HANDLE,
                    &imgIdx);
                if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) {
                    if (!recreateShowcaseSwapchain(phys, device, surface, fmt, renderPass, state, swapState)) {
                        code = 1;
                        break;
                    }
                    continue;
                }
                if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) {
                    code = 1;
                    break;
                }

                buildShowcaseFrame(ui, state, ShowcaseBackend::Vulkan);

                vkResetCommandBuffer(cmd, 0);
                VkCommandBufferBeginInfo bi{};
                bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                vkBeginCommandBuffer(cmd, &bi);

                backend.prepareFrame(cmd);

                const holo::Color bg = ui.styleStore().resolveColorVar("bg");
                VkClearValue clearVal{};
                clearVal.color = {{bg.r, bg.g, bg.b, 1.0f}};

                VkRenderPassBeginInfo rpb{};
                rpb.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
                rpb.renderPass = renderPass;
                rpb.framebuffer = swapState.framebuffers[imgIdx];
                rpb.renderArea.extent = swapState.extent;
                rpb.clearValueCount = 1;
                rpb.pClearValues = &clearVal;

                vkCmdBeginRenderPass(cmd, &rpb, VK_SUBPASS_CONTENTS_INLINE);
                backend.render(cmd);
                vkCmdEndRenderPass(cmd);
                vkEndCommandBuffer(cmd);

                const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
                VkSubmitInfo subInfo{};
                subInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                subInfo.waitSemaphoreCount = 1;
                subInfo.pWaitSemaphores = &acquireSem;
                subInfo.pWaitDstStageMask = &waitStage;
                subInfo.commandBufferCount = 1;
                subInfo.pCommandBuffers = &cmd;
                subInfo.signalSemaphoreCount = 1;
                subInfo.pSignalSemaphores = &renderSem;
                vkQueueSubmit(queue, 1, &subInfo, VK_NULL_HANDLE);

                VkPresentInfoKHR pres{};
                pres.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
                pres.waitSemaphoreCount = 1;
                pres.pWaitSemaphores = &renderSem;
                pres.swapchainCount = 1;
                pres.pSwapchains = &swapState.swapchain;
                pres.pImageIndices = &imgIdx;
                const VkResult presentResult = vkQueuePresentKHR(queue, &pres);
                vkQueueWaitIdle(queue);
                if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR) {
                    if (!recreateShowcaseSwapchain(phys, device, surface, fmt, renderPass, state, swapState)) {
                        code = 1;
                        break;
                    }
                } else if (presentResult != VK_SUCCESS) {
                    code = 1;
                    break;
                }

                state.markFrameEnd();

                frames += 1;
                if (state.hasReachedFrameLimit(frames)) {
                    break;
                }
            }
            backend.destroyTexture(state.previewTexture);
        }
        state.ui = nullptr;
    }

    vkDeviceWaitIdle(device);
    vkDestroySemaphore(device, renderSem, nullptr);
    vkDestroySemaphore(device, acquireSem, nullptr);
    vkDestroyCommandPool(device, cmdPool, nullptr);
    destroyShowcaseSwapchain(device, swapState);
    vkDestroyRenderPass(device, renderPass, nullptr);
    vkDestroyDevice(device, nullptr);
    return code;
}

#if defined(_WIN32)

int launchShowcase(ShowcaseBackend backend, bool smokeTest, bool benchmark) {
    ShowcaseState state;
    state.isBenchmark = benchmark;
    if (smokeTest) {
        state.frameLimit = ShowcaseState::kSmokeTestFrames;
    } else if (benchmark) {
        state.frameLimit = ShowcaseState::kBenchmarkFrames;
    }
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = showcaseWndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"HoloUIShowcaseWindow";
    RegisterClassExW(&wc);

    RECT r{0, 0, state.width, state.height};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"HoloUI - Full Feature Showcase",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        r.right - r.left,
        r.bottom - r.top,
        nullptr,
        nullptr,
        instance,
        &state);
    if (hwnd == nullptr) {
        UnregisterClassW(wc.lpszClassName, instance);
        return 1;
    }
    ShowWindow(hwnd, smokeTest ? SW_HIDE : SW_SHOW);

    int code = 1;
    if (backend == ShowcaseBackend::OpenGL) {
        code = runOpenGLWin32(hwnd, state);
    } else if (backend == ShowcaseBackend::D3D11) {
        code = runD3D11Win32(hwnd, state);
    } else if (backend == ShowcaseBackend::D3D12) {
        code = runD3D12Win32(hwnd, state);
    } else if (backend == ShowcaseBackend::Vulkan) {
        const char* exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "HoloShowcase";
        app.applicationVersion = 1;
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &app;
        ci.enabledExtensionCount = 2;
        ci.ppEnabledExtensionNames = exts;
        VkInstance vkInst = VK_NULL_HANDLE;
        if (vkCreateInstance(&ci, nullptr, &vkInst) == VK_SUCCESS) {
            VkWin32SurfaceCreateInfoKHR si{};
            si.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
            si.hinstance = instance;
            si.hwnd = hwnd;
            VkSurfaceKHR surf = VK_NULL_HANDLE;
            if (vkCreateWin32SurfaceKHR(vkInst, &si, nullptr, &surf) == VK_SUCCESS) {
                code = runVulkanShowcase(
                    vkInst,
                    surf,
                    state,
                    [](ShowcaseState& st, void*) {
                        return pumpWin32(st);
                    },
                    nullptr);
                vkDestroySurfaceKHR(vkInst, surf, nullptr);
            }
            vkDestroyInstance(vkInst, nullptr);
        }
    }

    state.printBenchmark(backendName(backend));
    if (IsWindow(hwnd)) {
        DestroyWindow(hwnd);
    }
    UnregisterClassW(wc.lpszClassName, instance);
    return code;
}

#elif defined(__linux__)

using GlxCreateContextAttribsArbFn = GLXContext (*)(
    Display*,
    GLXFBConfig,
    GLXContext,
    Bool,
    const int*);
using GlxSwapIntervalExtFn = void (*)(Display*, GLXDrawable, int);
using GlxSwapIntervalMesaFn = int (*)(unsigned int);
using GlxSwapIntervalSgiFn = int (*)(int);

constexpr int kGlxContextMajorVersionArb = 0x2091;
constexpr int kGlxContextMinorVersionArb = 0x2092;
constexpr int kGlxContextProfileMaskArb = 0x9126;
constexpr int kGlxContextCoreProfileBitArb = 0x00000001;

void disableGlxVsync(Display* display, GLXDrawable drawable, bool isEnabled) {
    if (!isEnabled) {
        return;
    }
    const auto swapExt = reinterpret_cast<GlxSwapIntervalExtFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXSwapIntervalEXT")));
    if (swapExt != nullptr) {
        swapExt(display, drawable, 0);
        return;
    }
    const auto swapMesa = reinterpret_cast<GlxSwapIntervalMesaFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXSwapIntervalMESA")));
    if (swapMesa != nullptr) {
        swapMesa(0);
        return;
    }
    const auto swapSgi = reinterpret_cast<GlxSwapIntervalSgiFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXSwapIntervalSGI")));
    if (swapSgi != nullptr) {
        swapSgi(0);
    }
}

struct X11Ctx {
    Display* display = nullptr;
    Atom wmDelete = None;
};

holo::Key mapX11Key(KeySym sym) {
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

bool pumpX11(ShowcaseState& state, void* raw) {
    auto* env = static_cast<X11Ctx*>(raw);
    while (XPending(env->display) > 0) {
        XEvent ev{};
        XNextEvent(env->display, &ev);
        if (ev.type == ConfigureNotify) {
            state.isMinimized = (ev.xconfigure.width <= 0 || ev.xconfigure.height <= 0);
            if (!state.isMinimized) {
                state.width = ev.xconfigure.width;
                state.height = ev.xconfigure.height;
            }
        } else if (ev.type == MotionNotify) {
            state.mouseX = static_cast<float>(ev.xmotion.x);
            state.mouseY = static_cast<float>(ev.xmotion.y);
        } else if (ev.type == ButtonPress) {
            if (ev.xbutton.button == Button1) {
                state.mouseDown = true;
            } else if (ev.xbutton.button == Button4 && state.ui != nullptr) {
                state.ui->addScroll(0.0f, 1.0f);
            } else if (ev.xbutton.button == Button5 && state.ui != nullptr) {
                state.ui->addScroll(0.0f, -1.0f);
            }
        } else if (ev.type == ButtonRelease && ev.xbutton.button == Button1) {
            state.mouseDown = false;
        } else if (ev.type == KeyPress) {
            char buf[16]{};
            KeySym sym = NoSymbol;
            const int n = XLookupString(&ev.xkey, buf, sizeof(buf) - 1, &sym, nullptr);
            if (sym == XK_Escape) {
                state.running = false;
            }
            if (state.ui != nullptr) {
                state.ui->setModifiers(
                    (ev.xkey.state & ShiftMask) != 0,
                    (ev.xkey.state & ControlMask) != 0,
                    (ev.xkey.state & Mod1Mask) != 0);
                const holo::Key k = mapX11Key(sym);
                if (k != holo::Key::None) {
                    state.ui->setKey(k, true);
                }
                if (n > 0 && static_cast<unsigned char>(buf[0]) >= 32) {
                    state.ui->addTextInput(std::string_view(buf, static_cast<size_t>(n)));
                }
            }
        } else if (ev.type == KeyRelease && state.ui != nullptr) {
            state.ui->setModifiers(
                (ev.xkey.state & ShiftMask) != 0,
                (ev.xkey.state & ControlMask) != 0,
                (ev.xkey.state & Mod1Mask) != 0);
            const holo::Key k = mapX11Key(XLookupKeysym(&ev.xkey, 0));
            if (k != holo::Key::None) {
                state.ui->setKey(k, false);
            }
        } else if (ev.type == ClientMessage && static_cast<Atom>(ev.xclient.data.l[0]) == env->wmDelete) {
            state.running = false;
        }
    }
    return state.running;
}

int launchShowcase(ShowcaseBackend backend, bool smokeTest, bool benchmark) {
    if (backend == ShowcaseBackend::D3D11 || backend == ShowcaseBackend::D3D12) {
        return 1;
    }
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) {
        return 1;
    }

    ShowcaseState state;
    state.isBenchmark = benchmark;
    if (smokeTest) {
        state.frameLimit = ShowcaseState::kSmokeTestFrames;
    } else if (benchmark) {
        state.frameLimit = ShowcaseState::kBenchmarkFrames;
    }
    if (backend == ShowcaseBackend::Vulkan) {
        Window win = XCreateSimpleWindow(
            dpy,
            DefaultRootWindow(dpy),
            0,
            0,
            static_cast<unsigned int>(state.width),
            static_cast<unsigned int>(state.height),
            1,
            0,
            0);
        XSelectInput(
            dpy,
            win,
            ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask |
                ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
        Atom wmDel = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(dpy, win, &wmDel, 1);
        if (!smokeTest) {
            XMapWindow(dpy, win);
        }

        const char* exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.pApplicationName = "HoloShowcase";
        app.applicationVersion = 1;
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &app;
        ci.enabledExtensionCount = 2;
        ci.ppEnabledExtensionNames = exts;

        int code = 1;
        VkInstance vkInst = VK_NULL_HANDLE;
        if (vkCreateInstance(&ci, nullptr, &vkInst) == VK_SUCCESS) {
            VkXlibSurfaceCreateInfoKHR si{};
            si.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
            si.dpy = dpy;
            si.window = win;
            VkSurfaceKHR surf = VK_NULL_HANDLE;
            if (vkCreateXlibSurfaceKHR(vkInst, &si, nullptr, &surf) == VK_SUCCESS) {
                X11Ctx env{dpy, wmDel};
                code = runVulkanShowcase(vkInst, surf, state, &pumpX11, &env);
                vkDestroySurfaceKHR(vkInst, surf, nullptr);
            }
            vkDestroyInstance(vkInst, nullptr);
        }
        XDestroyWindow(dpy, win);
        XCloseDisplay(dpy);
        state.printBenchmark(backendName(backend));
        return code;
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

    XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, cfg);
    if (vi == nullptr) {
        XCloseDisplay(dpy);
        return 1;
    }
    Colormap cmap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual, AllocNone);
    XSetWindowAttributes swa{};
    swa.colormap = cmap;
    swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask |
        ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask;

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
        const int ca[] = {
            kGlxContextMajorVersionArb, 3,
            kGlxContextMinorVersionArb, 3,
            kGlxContextProfileMaskArb, kGlxContextCoreProfileBitArb,
            None
        };
        glCtx = createArb(dpy, cfg, nullptr, True, ca);
    }
    if (glCtx == nullptr) {
        glCtx = glXCreateNewContext(dpy, cfg, GLX_RGBA_TYPE, nullptr, True);
    }
    XFree(vi);
    if (glCtx == nullptr || !glXMakeCurrent(dpy, win, glCtx)) {
        if (glCtx != nullptr) {
            glXDestroyContext(dpy, glCtx);
        }
        XDestroyWindow(dpy, win);
        XFreeColormap(dpy, cmap);
        XCloseDisplay(dpy);
        return 1;
    }

    X11Ctx env{dpy, wmDel};
    int code = 0;
    {
        holo::Context ui;
        state.ui = &ui;
        holo::OpenGLBackend backend(ui);
        if (!backend.isValid()) {
            code = 1;
        } else {
            disableGlxVsync(dpy, win, state.isBenchmark);
            const auto previewPixels = generateProceduralPreviewPixels(128, 96);
            state.previewTexture = backend.createTextureRgba8(128, 96, previewPixels.data());
            int frames = 0;
            while (pumpX11(state, &env)) {
                if (state.isMinimized) {
                    continue;
                }
                const holo::Color bg = ui.styleStore().resolveColorVar("bg");
                glViewport(0, 0, state.width, state.height);
                glClearColor(bg.r, bg.g, bg.b, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                buildShowcaseFrame(ui, state, ShowcaseBackend::OpenGL);
                backend.render();
                glXSwapBuffers(dpy, win);
                state.markFrameEnd();
                frames += 1;
                if (state.hasReachedFrameLimit(frames)) {
                    break;
                }
            }
            backend.destroyTexture(state.previewTexture);
        }
        state.ui = nullptr;
    }

    state.printBenchmark(backendName(backend));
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
    bool benchmark = false;
    ShowcaseBackend backend = ShowcaseBackend::OpenGL;

    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            smokeTest = true;
        } else if (std::strcmp(argv[i], "--benchmark") == 0) {
            benchmark = true;
        } else if (std::strcmp(argv[i], "--backend=vulkan") == 0) {
            backend = ShowcaseBackend::Vulkan;
        } else if (std::strcmp(argv[i], "--backend=d3d11") == 0) {
            backend = ShowcaseBackend::D3D11;
        } else if (std::strcmp(argv[i], "--backend=d3d12") == 0) {
            backend = ShowcaseBackend::D3D12;
        } else if (std::strcmp(argv[i], "--backend=opengl") == 0) {
            backend = ShowcaseBackend::OpenGL;
        }
    }

    return launchShowcase(backend, smokeTest, benchmark);
}
