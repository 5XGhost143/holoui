#include "Core/Holo.h"
#include "TestRegistry.h"

#if defined(HOLO_HAS_D3D11)

#include <array>
#include <cstdint>

namespace {
using Microsoft::WRL::ComPtr;
}

HOLO_TEST(D3D11Render_WhenShapesTextBackdropBlurAndOpacityGroupDrawn_MatchesExpectedPixels) {
    constexpr int kWidth = 200;
    constexpr int kHeight = 160;

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        &level,
        1,
        D3D11_SDK_VERSION,
        device.GetAddressOf(),
        nullptr,
        ctx.GetAddressOf());
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            0,
            &level,
            1,
            D3D11_SDK_VERSION,
            device.GetAddressOf(),
            nullptr,
            ctx.GetAddressOf());
    }
    if (FAILED(hr)) {
        return;
    }

    D3D11_TEXTURE2D_DESC rtDesc{};
    rtDesc.Width = kWidth;
    rtDesc.Height = kHeight;
    rtDesc.MipLevels = 1;
    rtDesc.ArraySize = 1;
    rtDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rtDesc.SampleDesc.Count = 1;
    rtDesc.Usage = D3D11_USAGE_DEFAULT;
    rtDesc.BindFlags = D3D11_BIND_RENDER_TARGET;

    ComPtr<ID3D11Texture2D> rtTex;
    ComPtr<ID3D11RenderTargetView> rtv;
    HOLO_EXPECT(SUCCEEDED(device->CreateTexture2D(&rtDesc, nullptr, rtTex.GetAddressOf())));
    HOLO_EXPECT(SUCCEEDED(device->CreateRenderTargetView(rtTex.Get(), nullptr, rtv.GetAddressOf())));

    D3D11_TEXTURE2D_DESC stageDesc = rtDesc;
    stageDesc.Usage = D3D11_USAGE_STAGING;
    stageDesc.BindFlags = 0;
    stageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stagingTex;
    HOLO_EXPECT(SUCCEEDED(device->CreateTexture2D(&stageDesc, nullptr, stagingTex.GetAddressOf())));

    holo::Context ui;
    holo::D3D11Backend backend(ui, device.Get(), ctx.Get());
    HOLO_EXPECT(backend.isValid());

    const FLOAT clearBlack[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    ctx->ClearRenderTargetView(rtv.Get(), clearBlack);
    ID3D11RenderTargetView* boundRtv = rtv.Get();
    ctx->OMSetRenderTargets(1, &boundRtv, nullptr);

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
        "DX",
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

    holo::box(
        holo::style().position(holo::Absolute).left(20).top(130).width(40).height(24).background("#ff0000"));
    holo::end();
    holo::box(
        holo::style().position(holo::Absolute).left(60).top(130).width(40).height(24).background("#0000ff"));
    holo::end();
    holo::box(
        holo::style().position(holo::Absolute).left(30).top(132).width(60).height(20).backdropBlur(10.0f));
    holo::end();

    ui.endFrame();

    backend.render();

    ctx->CopyResource(stagingTex.Get(), rtTex.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HOLO_EXPECT(SUCCEEDED(ctx->Map(stagingTex.Get(), 0, D3D11_MAP_READ, 0, &mapped)));

    auto readPx = [&](int x, int y) -> std::array<uint8_t, 4> {
        const auto* row = static_cast<const uint8_t*>(mapped.pData) +
            static_cast<size_t>(y) * mapped.RowPitch;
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

    ctx->Unmap(stagingTex.Get(), 0);
}

#endif
