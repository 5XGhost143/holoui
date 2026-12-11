#include "Core/Holo.h"

#include <algorithm>
#include <chrono>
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

constexpr float kDefaultDeltaTime = 1.0f / 60.0f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxDeltaTime = 0.1f;
constexpr int kSmokeTestFrameCount = 2;

struct MinimalD3D11State {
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

void buildMinimalUI(holo::Context& ui, MinimalD3D11State& state, float deltaTime) {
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

bool createRenderTarget(
    IDXGISwapChain* swapChain,
    ID3D11Device* device,
    ComPtr<ID3D11Texture2D>& outBackBuffer,
    ComPtr<ID3D11RenderTargetView>& outRtv) {
    outRtv.Reset();
    outBackBuffer.Reset();
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(outBackBuffer.GetAddressOf())))) {
        return false;
    }
    return SUCCEEDED(device->CreateRenderTargetView(outBackBuffer.Get(), nullptr, outRtv.GetAddressOf()));
}

int runMinimalD3D11(bool smokeTest) {
    MinimalD3D11State state;
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = wndProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"HoloD3D11MinimalWin";
    RegisterClassExW(&windowClass);

    RECT windowRect{0, 0, state.width, state.height};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"HoloUI - Direct3D 11 Minimal",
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

    DXGI_SWAP_CHAIN_DESC swapChainDesc{};
    swapChainDesc.BufferCount = 2;
    swapChainDesc.BufferDesc.Width = static_cast<UINT>(state.width);
    swapChainDesc.BufferDesc.Height = static_cast<UINT>(state.height);
    swapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.OutputWindow = hwnd;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.Windowed = TRUE;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> deviceContext;
    const D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    HRESULT createResult = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        &featureLevel,
        1,
        D3D11_SDK_VERSION,
        &swapChainDesc,
        swapChain.GetAddressOf(),
        device.GetAddressOf(),
        nullptr,
        deviceContext.GetAddressOf());
    if (FAILED(createResult)) {
        createResult = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            0,
            &featureLevel,
            1,
            D3D11_SDK_VERSION,
            &swapChainDesc,
            swapChain.GetAddressOf(),
            device.GetAddressOf(),
            nullptr,
            deviceContext.GetAddressOf());
    }
    if (FAILED(createResult)) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    ComPtr<ID3D11Texture2D> backBuffer;
    ComPtr<ID3D11RenderTargetView> renderTargetView;
    if (!createRenderTarget(swapChain.Get(), device.Get(), backBuffer, renderTargetView)) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    int exitCode = 0;
    {
        holo::Context ui;
        holo::D3D11Backend backend(ui, device.Get(), deviceContext.Get());
        if (!backend.isValid()) {
            exitCode = 1;
        } else {
            int renderedFrames = 0;
            int cachedWidth = state.width;
            int cachedHeight = state.height;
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

                if (state.width != cachedWidth || state.height != cachedHeight) {
                    renderTargetView.Reset();
                    backBuffer.Reset();
                    if (FAILED(swapChain->ResizeBuffers(
                            0,
                            static_cast<UINT>(state.width),
                            static_cast<UINT>(state.height),
                            DXGI_FORMAT_UNKNOWN,
                            0)) ||
                        !createRenderTarget(swapChain.Get(), device.Get(), backBuffer, renderTargetView)) {
                        exitCode = 1;
                        break;
                    }
                    cachedWidth = state.width;
                    cachedHeight = state.height;
                }

                const auto currentTime = std::chrono::steady_clock::now();
                float deltaTime = kDefaultDeltaTime;
                if (!smokeTest && renderedFrames > 0) {
                    const float rawSeconds = std::chrono::duration<float>(currentTime - previousTime).count();
                    deltaTime = std::clamp(rawSeconds, kMinDeltaTime, kMaxDeltaTime);
                }
                previousTime = currentTime;

                const FLOAT clearColor[4] = {0.09f, 0.09f, 0.13f, 1.0f};
                ID3D11RenderTargetView* target = renderTargetView.Get();
                deviceContext->OMSetRenderTargets(1, &target, nullptr);
                deviceContext->ClearRenderTargetView(target, clearColor);

                buildMinimalUI(ui, state, deltaTime);
                backend.render();
                swapChain->Present(1, 0);

                renderedFrames += 1;
                if (smokeTest && renderedFrames >= kSmokeTestFrameCount) {
                    break;
                }
            }
        }
    }

    if (IsWindow(hwnd)) {
        DestroyWindow(hwnd);
    }
    UnregisterClassW(windowClass.lpszClassName, instance);
    return exitCode;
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
