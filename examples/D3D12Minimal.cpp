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
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

namespace {
using Microsoft::WRL::ComPtr;

constexpr float kDefaultDeltaTime = 1.0f / 60.0f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxDeltaTime = 0.1f;
constexpr int kSmokeTestFrameCount = 2;
constexpr UINT kSwapChainBufferCount = 2;

struct MinimalD3D12State {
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

void buildMinimalUI(holo::Context& ui, MinimalD3D12State& state, float deltaTime) {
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
    holo::text("Hallo aus dem Direct3D-12-Minimalbeispiel!");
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
    auto* state = reinterpret_cast<MinimalD3D12State*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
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

bool createD3D12DeviceWithFallback(IDXGIFactory4* factory, ComPtr<ID3D12Device>& outDevice) {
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

bool acquireSwapChainBuffers(
    IDXGISwapChain3* swapChain,
    ID3D12Device* device,
    ID3D12DescriptorHeap* rtvHeap,
    UINT rtvStride,
    ComPtr<ID3D12Resource> (&buffers)[kSwapChainBufferCount]) {
    for (UINT i = 0; i < kSwapChainBufferCount; i++) {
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

void waitForGpuQueue(ID3D12CommandQueue* queue, ID3D12Fence* fence, HANDLE fenceEvent, uint64_t& fenceValue) {
    fenceValue += 1;
    queue->Signal(fence, fenceValue);
    if (fence->GetCompletedValue() < fenceValue) {
        fence->SetEventOnCompletion(fenceValue, fenceEvent);
        WaitForSingleObject(fenceEvent, INFINITE);
    }
}

int runMinimalD3D12(bool smokeTest) {
    MinimalD3D12State state;
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = wndProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"HoloD3D12MinimalWin";
    RegisterClassExW(&windowClass);

    RECT windowRect{0, 0, state.width, state.height};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        windowClass.lpszClassName,
        L"HoloUI - Direct3D 12 Minimal",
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

    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))) ||
        !createD3D12DeviceWithFallback(factory.Get(), device)) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(queue.GetAddressOf())))) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.BufferCount = kSwapChainBufferCount;
    swapChainDesc.Width = static_cast<UINT>(state.width);
    swapChainDesc.Height = static_cast<UINT>(state.height);
    swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapChainDesc.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> swapChain1;
    ComPtr<IDXGISwapChain3> swapChain;
    if (FAILED(factory->CreateSwapChainForHwnd(
            queue.Get(),
            hwnd,
            &swapChainDesc,
            nullptr,
            nullptr,
            swapChain1.GetAddressOf())) ||
        FAILED(swapChain1.As(&swapChain))) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.NumDescriptors = kSwapChainBufferCount;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    if (FAILED(device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(rtvHeap.GetAddressOf())))) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }
    const UINT rtvStride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    ComPtr<ID3D12Resource> buffers[kSwapChainBufferCount];
    if (!acquireSwapChainBuffers(swapChain.Get(), device.Get(), rtvHeap.Get(), rtvStride, buffers)) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    ComPtr<ID3D12CommandAllocator> commandAllocator;
    ComPtr<ID3D12GraphicsCommandList> commandList;
    ComPtr<ID3D12Fence> fence;
    if (FAILED(device->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            IID_PPV_ARGS(commandAllocator.GetAddressOf()))) ||
        FAILED(device->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            commandAllocator.Get(),
            nullptr,
            IID_PPV_ARGS(commandList.GetAddressOf()))) ||
        FAILED(commandList->Close()) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf())))) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    uint64_t fenceValue = 0;
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (fenceEvent == nullptr) {
        DestroyWindow(hwnd);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return 1;
    }

    int exitCode = 0;
    {
        holo::Context ui;
        holo::D3D12Backend backend(ui, device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, queue.Get());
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
                    waitForGpuQueue(queue.Get(), fence.Get(), fenceEvent, fenceValue);
                    for (UINT i = 0; i < kSwapChainBufferCount; i++) {
                        buffers[i].Reset();
                    }
                    if (FAILED(swapChain->ResizeBuffers(
                            kSwapChainBufferCount,
                            static_cast<UINT>(state.width),
                            static_cast<UINT>(state.height),
                            DXGI_FORMAT_R8G8B8A8_UNORM,
                            0)) ||
                        !acquireSwapChainBuffers(
                            swapChain.Get(),
                            device.Get(),
                            rtvHeap.Get(),
                            rtvStride,
                            buffers)) {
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

                const UINT bufferIndex = swapChain->GetCurrentBackBufferIndex();
                commandAllocator->Reset();
                commandList->Reset(commandAllocator.Get(), nullptr);

                D3D12_RESOURCE_BARRIER toRenderTarget{};
                toRenderTarget.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                toRenderTarget.Transition.pResource = buffers[bufferIndex].Get();
                toRenderTarget.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                toRenderTarget.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
                toRenderTarget.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
                commandList->ResourceBarrier(1, &toRenderTarget);

                D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
                rtv.ptr += static_cast<SIZE_T>(bufferIndex) * rtvStride;

                const FLOAT clearColor[4] = {0.09f, 0.09f, 0.13f, 1.0f};
                commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                commandList->ClearRenderTargetView(rtv, clearColor, 0, nullptr);

                buildMinimalUI(ui, state, deltaTime);
                backend.render(commandList.Get(), rtv);

                D3D12_RESOURCE_BARRIER toPresent = toRenderTarget;
                toPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
                toPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
                commandList->ResourceBarrier(1, &toPresent);
                commandList->Close();

                ID3D12CommandList* lists[] = {commandList.Get()};
                queue->ExecuteCommandLists(1, lists);
                swapChain->Present(1, 0);

                waitForGpuQueue(queue.Get(), fence.Get(), fenceEvent, fenceValue);

                renderedFrames += 1;
                if (smokeTest && renderedFrames >= kSmokeTestFrameCount) {
                    break;
                }
            }
        }
    }

    waitForGpuQueue(queue.Get(), fence.Get(), fenceEvent, fenceValue);
    CloseHandle(fenceEvent);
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
    return runMinimalD3D12(smokeTest);
}
