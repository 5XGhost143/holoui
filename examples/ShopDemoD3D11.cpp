#include "ShopWin32Host.h"

#if defined(_WIN32) && defined(HOLO_HAS_D3D11)
#include "D3D11/D3D11Backend.h"

#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {
bool captureD3D11Backbuffer(
    ID3D11Device* device,
    ID3D11DeviceContext* deviceContext,
    ID3D11Texture2D* backBuffer,
    std::vector<uint8_t>& outRgba,
    int& outW,
    int& outH) {
    if (device == nullptr || deviceContext == nullptr || backBuffer == nullptr) {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) {
        return false;
    }
    deviceContext->CopyResource(staging.Get(), backBuffer);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(deviceContext->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
        return false;
    }
    outW = static_cast<int>(desc.Width);
    outH = static_cast<int>(desc.Height);
    outRgba.resize(static_cast<size_t>(outW) * static_cast<size_t>(outH) * 4u);
    const size_t rowBytes = static_cast<size_t>(outW) * 4u;
    const auto* srcBytes = static_cast<const uint8_t*>(mapped.pData);
    for (int y = 0; y < outH; y++) {
        std::memcpy(
            outRgba.data() + static_cast<size_t>(y) * rowBytes,
            srcBytes + static_cast<size_t>(y) * mapped.RowPitch,
            rowBytes);
    }
    deviceContext->Unmap(staging.Get(), 0);
    return true;
}

bool writePpmFile(
    const char* path,
    const std::vector<uint8_t>& rgba,
    int width,
    int height) {
    if (path == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.good()) {
        return false;
    }
    char hdr[48];
    const int hdrLen = std::snprintf(hdr, sizeof(hdr), "P6\n%d %d\n255\n", width, height);
    if (hdrLen <= 0) {
        return false;
    }
    ofs.write(hdr, static_cast<std::streamsize>(hdrLen));
    std::vector<uint8_t> rgb(static_cast<size_t>(width) * static_cast<size_t>(height) * 3u);
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    for (size_t i = 0; i < count; i++) {
        rgb[i * 3u + 0u] = rgba[i * 4u + 0u];
        rgb[i * 3u + 1u] = rgba[i * 4u + 1u];
        rgb[i * 3u + 2u] = rgba[i * 4u + 2u];
    }
    ofs.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    return ofs.good();
}

bool createRenderTarget(
    IDXGISwapChain* swapChain,
    ID3D11Device* device,
    Microsoft::WRL::ComPtr<ID3D11Texture2D>& outBackBuffer,
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView>& outRtv) {
    outRtv.Reset();
    outBackBuffer.Reset();
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(outBackBuffer.GetAddressOf())))) {
        return false;
    }
    return SUCCEEDED(device->CreateRenderTargetView(outBackBuffer.Get(), nullptr, outRtv.GetAddressOf()));
}

int runWin32D3D11Shop(bool smokeTest, const char* capturePath, int overrideW, int overrideH) {
    using Microsoft::WRL::ComPtr;
    holo_shop::ShopState state;
    holo_shop::initCatalog(state);
    if (overrideW > 0 && overrideH > 0) {
        state.width = overrideW;
        state.height = overrideH;
    }
    const bool headlessMode = smokeTest || capturePath != nullptr;

    holo_shop::Win32WindowHost host;
    if (!holo_shop::createShopWin32Window(
            state,
            L"HoloEmberMarketD3D11Win",
            L"Ember Market - D3D11",
            headlessMode,
            host)) {
        return 1;
    }

    DXGI_SWAP_CHAIN_DESC scDesc{};
    scDesc.BufferCount = 2;
    scDesc.BufferDesc.Width = static_cast<UINT>(state.width);
    scDesc.BufferDesc.Height = static_cast<UINT>(state.height);
    scDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.OutputWindow = host.hwnd;
    scDesc.SampleDesc.Count = 1;
    scDesc.Windowed = TRUE;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> deviceContext;
    const D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        &featureLevel,
        1,
        D3D11_SDK_VERSION,
        &scDesc,
        swapChain.GetAddressOf(),
        device.GetAddressOf(),
        nullptr,
        deviceContext.GetAddressOf());
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            0,
            &featureLevel,
            1,
            D3D11_SDK_VERSION,
            &scDesc,
            swapChain.GetAddressOf(),
            device.GetAddressOf(),
            nullptr,
            deviceContext.GetAddressOf());
    }
    if (FAILED(hr)) {
        return 1;
    }

    ComPtr<ID3D11Texture2D> backBuffer;
    ComPtr<ID3D11RenderTargetView> renderTargetView;
    if (!createRenderTarget(swapChain.Get(), device.Get(), backBuffer, renderTargetView)) {
        return 1;
    }

    holo::Context ui;
    holo_shop::configureShopContext(ui, state, host.hwnd, headlessMode, 9229);
    if (holo::LiveDebugBridge* bridge = ui.liveDebugBridge()) {
        bridge->setFrameCaptureCallback(
            [&](std::vector<uint8_t>& outRgba, int& outW, int& outH) {
                return captureD3D11Backbuffer(
                    device.Get(),
                    deviceContext.Get(),
                    backBuffer.Get(),
                    outRgba,
                    outW,
                    outH);
            });
    }

    holo::D3D11Backend backend(ui, device.Get(), deviceContext.Get());
    if (!backend.isValid()) {
        state.ui = nullptr;
        return 1;
    }

    int exitCode = 0;
    int frames = 0;
    int dirtyFrames = 2;
    int cachedW = static_cast<int>(scDesc.BufferDesc.Width);
    int cachedH = static_cast<int>(scDesc.BufferDesc.Height);
    auto prevTime = std::chrono::steady_clock::now();
    while (state.running) {
        bool hadEvents = false;
        if (!holo_shop::pumpWin32Messages(state, &hadEvents)) {
            break;
        }
        if (hadEvents) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (state.isMinimized) {
            holo_shop::waitForShopActivity(state);
            continue;
        }
        if (state.width != cachedW || state.height != cachedH) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (!headlessMode && dirtyFrames <= 0 && !ui.needsRedraw()) {
            if (holo_shop::waitForShopActivity(state)) {
                dirtyFrames = std::max(dirtyFrames, 2);
            }
            prevTime = std::chrono::steady_clock::now();
            continue;
        }
        if (state.width != cachedW || state.height != cachedH) {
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
            cachedW = state.width;
            cachedH = state.height;
        }

        const float dt = holo_shop::stepShopDeltaTime(headlessMode, frames, prevTime);
        const FLOAT clearColor[4] = {0.035f, 0.035f, 0.047f, 1.0f};
        ID3D11RenderTargetView* target = renderTargetView.Get();
        deviceContext->OMSetRenderTargets(1, &target, nullptr);
        deviceContext->ClearRenderTargetView(target, clearColor);

        holo_shop::buildShopUI(ui, state, dt);
        backend.render();

        frames += 1;
        if (dirtyFrames > 0) {
            dirtyFrames -= 1;
        }
        if (ui.needsRedraw()) {
            dirtyFrames = std::max(dirtyFrames, 2);
        }
        if (capturePath != nullptr && frames >= 2) {
            std::vector<uint8_t> rgba;
            int capW = 0;
            int capH = 0;
            if (captureD3D11Backbuffer(
                    device.Get(),
                    deviceContext.Get(),
                    backBuffer.Get(),
                    rgba,
                    capW,
                    capH)) {
                writePpmFile(capturePath, rgba, capW, capH);
            }
            break;
        }
        swapChain->Present(1, 0);

        if (smokeTest && frames >= 2) {
            break;
        }
    }

    state.ui = nullptr;
    return exitCode;
}
}
#endif

int main(int argc, char** argv) {
    const bool smokeTest = holo_shop::hasSmokeTestFlag(argc, argv);
    const char* capturePath = nullptr;
    int overrideW = 0;
    int overrideH = 0;
    for (int i = 1; i + 1 < argc; i++) {
        if (std::strcmp(argv[i], "--capture") == 0) {
            capturePath = argv[i + 1];
        } else if (std::strcmp(argv[i], "--width") == 0) {
            overrideW = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--height") == 0) {
            overrideH = std::atoi(argv[i + 1]);
        }
    }
#if defined(_WIN32) && defined(HOLO_HAS_D3D11)
    return runWin32D3D11Shop(smokeTest, capturePath, overrideW, overrideH);
#else
    (void)smokeTest;
    (void)capturePath;
    (void)overrideW;
    (void)overrideH;
    return holo_shop::runHeadlessCoreShop();
#endif
}
