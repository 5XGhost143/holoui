#include "Core/Holo.h"
#include "TestRegistry.h"

#if defined(HOLO_HAS_D3D12)

#include <dxgi1_6.h>

#include <array>
#include <cstdint>
#include <vector>

namespace {
using Microsoft::WRL::ComPtr;
}

HOLO_TEST(D3D12Render_WhenShapesTextAndOpacityGroupDrawn_MatchesExpectedPixels) {
    constexpr int kWidth = 200;
    constexpr int kHeight = 160;

    ComPtr<ID3D12Device> device;
    if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(device.GetAddressOf())))) {
        ComPtr<IDXGIFactory4> factory;
        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) {
            ComPtr<IDXGIAdapter> warp;
            if (SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(warp.GetAddressOf())))) {
                D3D12CreateDevice(
                    warp.Get(),
                    D3D_FEATURE_LEVEL_11_0,
                    IID_PPV_ARGS(device.GetAddressOf()));
            }
        }
    }
    if (device == nullptr) {
        return;
    }

    D3D12_COMMAND_QUEUE_DESC qDesc{};
    qDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    HOLO_EXPECT(SUCCEEDED(device->CreateCommandQueue(&qDesc, IID_PPV_ARGS(queue.GetAddressOf()))));

    ComPtr<ID3D12CommandAllocator> allocator;
    HOLO_EXPECT(SUCCEEDED(device->CreateCommandAllocator(
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        IID_PPV_ARGS(allocator.GetAddressOf()))));

    ComPtr<ID3D12GraphicsCommandList> cmdList;
    HOLO_EXPECT(SUCCEEDED(device->CreateCommandList(
        0,
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        allocator.Get(),
        nullptr,
        IID_PPV_ARGS(cmdList.GetAddressOf()))));

    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.NumDescriptors = 1;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    HOLO_EXPECT(SUCCEEDED(device->CreateDescriptorHeap(
        &rtvHeapDesc,
        IID_PPV_ARGS(rtvHeap.GetAddressOf()))));

    D3D12_HEAP_PROPERTIES defaultHeap{};
    defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rtDesc{};
    rtDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rtDesc.Width = kWidth;
    rtDesc.Height = kHeight;
    rtDesc.DepthOrArraySize = 1;
    rtDesc.MipLevels = 1;
    rtDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rtDesc.SampleDesc.Count = 1;
    rtDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    D3D12_CLEAR_VALUE clearVal{};
    clearVal.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    clearVal.Color[3] = 1.0f;

    ComPtr<ID3D12Resource> rtTex;
    HOLO_EXPECT(SUCCEEDED(device->CreateCommittedResource(
        &defaultHeap,
        D3D12_HEAP_FLAG_NONE,
        &rtDesc,
        D3D12_RESOURCE_STATE_RENDER_TARGET,
        &clearVal,
        IID_PPV_ARGS(rtTex.GetAddressOf()))));

    const D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(rtTex.Get(), nullptr, rtvHandle);

    constexpr UINT kRowPitch = (kWidth * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u) &
        ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u);
    D3D12_HEAP_PROPERTIES readbackHeap{};
    readbackHeap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rbDesc{};
    rbDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rbDesc.Width = static_cast<UINT64>(kRowPitch) * kHeight;
    rbDesc.Height = 1;
    rbDesc.DepthOrArraySize = 1;
    rbDesc.MipLevels = 1;
    rbDesc.SampleDesc.Count = 1;
    rbDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    ComPtr<ID3D12Resource> readbackBuf;
    HOLO_EXPECT(SUCCEEDED(device->CreateCommittedResource(
        &readbackHeap,
        D3D12_HEAP_FLAG_NONE,
        &rbDesc,
        D3D12_RESOURCE_STATE_COPY_DEST,
        nullptr,
        IID_PPV_ARGS(readbackBuf.GetAddressOf()))));

    holo::Context ui;
    holo::D3D12Backend backend(ui, device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, queue.Get());
    HOLO_EXPECT(backend.isValid());

    ui.beginFrame(static_cast<float>(kWidth), static_cast<float>(kHeight), 0.0f, 0.0f, false);
    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(20)
            .top(20)
            .width(100)
            .height(100)
            .radius(24)
            .border(6, holo::rgb(0, 255, 0))
            .background(holo::linearGradient(90.0f, holo::rgb(255, 0, 0), holo::rgb(0, 0, 255))));
    holo::end();

    holo::text(
        "12",
        holo::style()
            .position(holo::Absolute)
            .left(134)
            .top(24)
            .fontSize(26)
            .fontWeight(700)
            .color(holo::rgb(255, 220, 40)));

    holo::box(
        holo::style()
            .position(holo::Absolute)
            .left(130)
            .top(80)
            .width(60)
            .height(60)
            .opacity(0.5f));
    holo::box(
        holo::style().position(holo::Absolute).left(0).top(0).width(40).height(40).background("#ffffff"));
    holo::end();
    holo::box(
        holo::style().position(holo::Absolute).left(15).top(15).width(40).height(40).background("#ffffff"));
    holo::end();
    holo::end();

    std::vector<uint8_t> backdropPixels(static_cast<size_t>(kWidth * kHeight * 4), 0u);
    for (int y = 0; y < kHeight; y++) {
        for (int x = 0; x < kWidth; x++) {
            const size_t idx = static_cast<size_t>((y * kWidth + x) * 4);
            if (x < 60) {
                backdropPixels[idx + 0] = 255u;
            } else {
                backdropPixels[idx + 2] = 255u;
            }
            backdropPixels[idx + 3] = 255u;
        }
    }
    const holo::TextureId backdropTex = backend.createTextureRgba8(kWidth, kHeight, backdropPixels.data());
    HOLO_EXPECT(backdropTex != holo::kNoTexture);
    backend.setBackdropTexture(backdropTex);

    holo::box(
        holo::style().position(holo::Absolute).left(30).top(132).width(60).height(20).backdropBlur(10.0f));
    holo::end();

    ui.endFrame();

    const FLOAT clearBlack[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    cmdList->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);
    cmdList->ClearRenderTargetView(rtvHandle, clearBlack, 0, nullptr);

    backend.render(cmdList.Get(), rtvHandle);

    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = rtTex.Get();
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    cmdList->ResourceBarrier(1, &barrier);

    D3D12_TEXTURE_COPY_LOCATION dstLoc{};
    dstLoc.pResource = readbackBuf.Get();
    dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dstLoc.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    dstLoc.PlacedFootprint.Footprint.Width = kWidth;
    dstLoc.PlacedFootprint.Footprint.Height = kHeight;
    dstLoc.PlacedFootprint.Footprint.Depth = 1;
    dstLoc.PlacedFootprint.Footprint.RowPitch = kRowPitch;

    D3D12_TEXTURE_COPY_LOCATION srcLoc{};
    srcLoc.pResource = rtTex.Get();
    srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    srcLoc.SubresourceIndex = 0;

    cmdList->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
    HOLO_EXPECT(SUCCEEDED(cmdList->Close()));

    ID3D12CommandList* lists[] = {cmdList.Get()};
    queue->ExecuteCommandLists(1, lists);

    ComPtr<ID3D12Fence> fence;
    HOLO_EXPECT(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence.GetAddressOf()))));
    queue->Signal(fence.Get(), 1);
    if (fence->GetCompletedValue() < 1) {
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HOLO_EXPECT(ev != nullptr);
        if (ev != nullptr) {
            fence->SetEventOnCompletion(1, ev);
            WaitForSingleObject(ev, INFINITE);
            CloseHandle(ev);
        }
    }

    void* mapped = nullptr;
    HOLO_EXPECT(SUCCEEDED(readbackBuf->Map(0, nullptr, &mapped)));

    auto readPx = [&](int x, int y) -> std::array<uint8_t, 4> {
        const auto* row = static_cast<const uint8_t*>(mapped) + static_cast<size_t>(y) * kRowPitch;
        const size_t idx = static_cast<size_t>(x * 4);
        return {row[idx + 0], row[idx + 1], row[idx + 2], row[idx + 3]};
    };

    const auto corner = readPx(22, 22);
    HOLO_EXPECT(corner[0] == 0 && corner[1] == 0 && corner[2] == 0);

    const auto borderTop = readPx(70, 23);
    HOLO_EXPECT(borderTop[1] >= 245 && borderTop[0] <= 10 && borderTop[2] <= 10);

    const auto gradLeft = readPx(34, 70);
    const auto gradRight = readPx(106, 70);
    HOLO_EXPECT(gradLeft[0] > gradLeft[2] + 100);
    HOLO_EXPECT(gradRight[2] > gradRight[0] + 100);

    int textPixels = 0;
    for (int y = 24; y < 62; y++) {
        for (int x = 134; x < 195; x++) {
            const auto px = readPx(x, y);
            if (px[0] > 120 && px[1] > 90) {
                textPixels += 1;
            }
        }
    }
    HOLO_EXPECT(textPixels > 15);

    const auto groupOverlap = readPx(155, 105);
    HOLO_EXPECT(groupOverlap[0] >= 120 && groupOverlap[0] <= 136);

    const auto blurredSeam = readPx(58, 142);
    HOLO_EXPECT(blurredSeam[0] > 35 && blurredSeam[2] > 35);

    readbackBuf->Unmap(0, nullptr);
    backend.destroyTexture(backdropTex);
}

#endif
