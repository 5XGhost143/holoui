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
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

namespace {

using Microsoft::WRL::ComPtr;

struct MinimalD3D12State {
    int width = 760;
    int height = 520;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float volume = 0.65f;
    int saveCount = 0;
};

void buildMinimalUI(holo::Context& ui, MinimalD3D12State& state) {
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
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (state != nullptr) {
        switch (msg) {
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

int runMinimalD3D12(bool smokeTest) {
    MinimalD3D12State state;
    HINSTANCE inst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"HoloD3D12MinimalWin";
    RegisterClassExW(&wc);

    RECT r{0, 0, state.width, state.height};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"HoloUI - Direct3D 12 Minimal",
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

    ComPtr<IDXGIFactory4> factory;
    ComPtr<ID3D12Device> device;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))) ||
        FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(device.GetAddressOf())))) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    device->CreateCommandQueue(&qd, IID_PPV_ARGS(queue.GetAddressOf()));

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.BufferCount = 2;
    sd.Width = static_cast<UINT>(state.width);
    sd.Height = static_cast<UINT>(state.height);
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.SampleDesc.Count = 1;

    ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(factory->CreateSwapChainForHwnd(
            queue.Get(),
            hwnd,
            &sd,
            nullptr,
            nullptr,
            sc1.GetAddressOf()))) {
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }
    ComPtr<IDXGISwapChain3> swapChain;
    sc1.As(&swapChain);

    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.NumDescriptors = 2;
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(rtvHeap.GetAddressOf()));
    const UINT rtvStride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    ComPtr<ID3D12Resource> buffers[2];
    for (UINT i = 0; i < 2; i++) {
        swapChain->GetBuffer(i, IID_PPV_ARGS(buffers[i].GetAddressOf()));
        D3D12_CPU_DESCRIPTOR_HANDLE h = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        h.ptr += static_cast<SIZE_T>(i) * rtvStride;
        device->CreateRenderTargetView(buffers[i].Get(), nullptr, h);
    }

    ComPtr<ID3D12CommandAllocator> alloc;
    device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(alloc.GetAddressOf()));
    ComPtr<ID3D12GraphicsCommandList> cmd;
    device->CreateCommandList(
        0,
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        alloc.Get(),
        nullptr,
        IID_PPV_ARGS(cmd.GetAddressOf()));
    cmd->Close();

    ComPtr<ID3D12Fence> fence;
    device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf()));
    uint64_t fenceVal = 0;
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    int code = 0;
    {
        holo::Context ui;
        holo::D3D12Backend backend(ui, device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, queue.Get());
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

                const FLOAT clearColor[4] = {0.09f, 0.09f, 0.13f, 1.0f};
                cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
                cmd->ClearRenderTargetView(rtv, clearColor, 0, nullptr);

                buildMinimalUI(ui, state);
                backend.render(cmd.Get(), rtv);

                D3D12_RESOURCE_BARRIER toPres = toRt;
                toPres.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
                toPres.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
                cmd->ResourceBarrier(1, &toPres);
                cmd->Close();

                ID3D12CommandList* lists[] = {cmd.Get()};
                queue->ExecuteCommandLists(1, lists);
                swapChain->Present(1, 0);

                fenceVal += 1;
                queue->Signal(fence.Get(), fenceVal);
                if (fence->GetCompletedValue() < fenceVal) {
                    fence->SetEventOnCompletion(fenceVal, fenceEvent);
                    WaitForSingleObject(fenceEvent, INFINITE);
                }

                frames += 1;
                if (smokeTest && frames >= 2) {
                    break;
                }
            }
        }
    }

    CloseHandle(fenceEvent);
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
    return runMinimalD3D12(smokeTest);
}
