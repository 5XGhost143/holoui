#include "Core/Holo.h"

#include <cstring>
#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

namespace {

using Microsoft::WRL::ComPtr;

struct MinimalD3D11State {
    int width = 760;
    int height = 520;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float volume = 0.65f;
    int saveCount = 0;
};

void buildMinimalUI(holo::Context& ui, MinimalD3D11State& state) {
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
    holo::text("Hallo aus dem Direct3D-11-Minimalbeispiel!");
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

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<MinimalD3D11State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

int runMinimalD3D11(bool smokeTest) {
    MinimalD3D11State state;
    HINSTANCE inst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"HoloD3D11MinimalWin";
    RegisterClassExW(&wc);

    RECT r{0, 0, state.width, state.height};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"HoloUI - Direct3D 11 Minimal",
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
    if (FAILED(D3D11CreateDeviceAndSwapChain(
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
            ctx.GetAddressOf()))) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }

    ComPtr<ID3D11Texture2D> backBuf;
    ComPtr<ID3D11RenderTargetView> rtv;
    swapChain->GetBuffer(0, IID_PPV_ARGS(backBuf.GetAddressOf()));
    device->CreateRenderTargetView(backBuf.Get(), nullptr, rtv.GetAddressOf());

    int code = 0;
    {
        holo::Context ui;
        holo::D3D11Backend backend(ui, device.Get(), ctx.Get());
        if (!backend.isValid()) {
            code = 1;
        } else {
            int frames = 0;
            int cachedW = state.width;
            int cachedH = state.height;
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

                if (state.width != cachedW || state.height != cachedH) {
                    rtv.Reset();
                    backBuf.Reset();
                    swapChain->ResizeBuffers(
                        0,
                        static_cast<UINT>(state.width),
                        static_cast<UINT>(state.height),
                        DXGI_FORMAT_UNKNOWN,
                        0);
                    swapChain->GetBuffer(0, IID_PPV_ARGS(backBuf.GetAddressOf()));
                    device->CreateRenderTargetView(backBuf.Get(), nullptr, rtv.GetAddressOf());
                    cachedW = state.width;
                    cachedH = state.height;
                }

                const FLOAT clearColor[4] = {0.09f, 0.09f, 0.13f, 1.0f};
                ID3D11RenderTargetView* target = rtv.Get();
                ctx->OMSetRenderTargets(1, &target, nullptr);
                ctx->ClearRenderTargetView(target, clearColor);

                buildMinimalUI(ui, state);
                backend.render();
                swapChain->Present(1, 0);

                frames += 1;
                if (smokeTest && frames >= 2) {
                    break;
                }
            }
        }
    }

    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, inst);
    return code;
}

}

int main(int argc, char** argv) {
    bool smokeTest = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            smokeTest = true;
        }
    }
    return runMinimalD3D11(smokeTest);
}
