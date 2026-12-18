#include "D3D11/D3D11Backend.h"

#include "Shader/D3D11/EffectPsDxbc.h"
#include "Shader/D3D11/EffectVsDxbc.h"
#include "Shader/D3D11/UIPsDxbc.h"
#include "Shader/D3D11/UIVsDxbc.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace holo {
namespace {
using Microsoft::WRL::ComPtr;

struct UiConstantsData {
    float viewportSize[2];
    float padding[2];
};

enum class ActiveD3D11Pipeline : uint8_t {
    None = 0,
    Ui = 1,
    EffectBlur = 2,
    EffectComposite = 3
};

struct SavedD3D11State {
    UINT scissorRectsCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    UINT viewportsCount = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_RECT scissorRects[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    ComPtr<ID3D11RasterizerState> rs;
    ComPtr<ID3D11BlendState> blendState;
    FLOAT blendFactor[4]{};
    UINT sampleMask = 0;
    UINT stencilRef = 0;
    ComPtr<ID3D11DepthStencilState> depthStencilState;
    ComPtr<ID3D11ShaderResourceView> psShaderResources[2];
    ComPtr<ID3D11SamplerState> psSamplers[2];
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11GeometryShader> gs;
    ComPtr<ID3D11HullShader> hs;
    ComPtr<ID3D11DomainShader> ds;
    D3D11_PRIMITIVE_TOPOLOGY primitiveTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ComPtr<ID3D11Buffer> indexBuffer;
    ComPtr<ID3D11Buffer> vertexBuffer;
    ComPtr<ID3D11Buffer> vsConstantBuffer;
    ComPtr<ID3D11Buffer> psConstantBuffer;
    UINT indexBufferOffset = 0;
    UINT vertexBufferStride = 0;
    UINT vertexBufferOffset = 0;
    DXGI_FORMAT indexBufferFormat = DXGI_FORMAT_UNKNOWN;
    ComPtr<ID3D11InputLayout> inputLayout;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
};

SavedD3D11State captureD3D11State(ID3D11DeviceContext* ctx) {
    SavedD3D11State s;
    ctx->RSGetScissorRects(&s.scissorRectsCount, s.scissorRects);
    ctx->RSGetViewports(&s.viewportsCount, s.viewports);
    ctx->RSGetState(s.rs.GetAddressOf());
    ctx->OMGetBlendState(s.blendState.GetAddressOf(), s.blendFactor, &s.sampleMask);
    ctx->OMGetDepthStencilState(s.depthStencilState.GetAddressOf(), &s.stencilRef);
    ctx->OMGetRenderTargets(1, s.rtv.GetAddressOf(), s.dsv.GetAddressOf());
    ID3D11ShaderResourceView* srvs[2] = {nullptr, nullptr};
    ctx->PSGetShaderResources(0, 2, srvs);
    s.psShaderResources[0].Attach(srvs[0]);
    s.psShaderResources[1].Attach(srvs[1]);
    ID3D11SamplerState* samps[2] = {nullptr, nullptr};
    ctx->PSGetSamplers(0, 2, samps);
    s.psSamplers[0].Attach(samps[0]);
    s.psSamplers[1].Attach(samps[1]);
    ctx->PSGetShader(s.ps.GetAddressOf(), nullptr, nullptr);
    ctx->VSGetShader(s.vs.GetAddressOf(), nullptr, nullptr);
    ctx->GSGetShader(s.gs.GetAddressOf(), nullptr, nullptr);
    ctx->HSGetShader(s.hs.GetAddressOf(), nullptr, nullptr);
    ctx->DSGetShader(s.ds.GetAddressOf(), nullptr, nullptr);
    ctx->VSGetConstantBuffers(0, 1, s.vsConstantBuffer.GetAddressOf());
    ctx->PSGetConstantBuffers(0, 1, s.psConstantBuffer.GetAddressOf());
    ctx->IAGetPrimitiveTopology(&s.primitiveTopology);
    ctx->IAGetIndexBuffer(s.indexBuffer.GetAddressOf(), &s.indexBufferFormat, &s.indexBufferOffset);
    ctx->IAGetVertexBuffers(
        0,
        1,
        s.vertexBuffer.GetAddressOf(),
        &s.vertexBufferStride,
        &s.vertexBufferOffset);
    ctx->IAGetInputLayout(s.inputLayout.GetAddressOf());
    return s;
}

void restoreD3D11State(ID3D11DeviceContext* ctx, const SavedD3D11State& s) {
    ID3D11RenderTargetView* rtv = s.rtv.Get();
    ctx->OMSetRenderTargets(1, &rtv, s.dsv.Get());
    ctx->RSSetScissorRects(s.scissorRectsCount, s.scissorRects);
    ctx->RSSetViewports(s.viewportsCount, s.viewports);
    ctx->RSSetState(s.rs.Get());
    ctx->OMSetBlendState(s.blendState.Get(), s.blendFactor, s.sampleMask);
    ctx->OMSetDepthStencilState(s.depthStencilState.Get(), s.stencilRef);
    ID3D11ShaderResourceView* srvs[2] = {
        s.psShaderResources[0].Get(),
        s.psShaderResources[1].Get()
    };
    ctx->PSSetShaderResources(0, 2, srvs);
    ID3D11SamplerState* samps[2] = {
        s.psSamplers[0].Get(),
        s.psSamplers[1].Get()
    };
    ctx->PSSetSamplers(0, 2, samps);
    ctx->PSSetShader(s.ps.Get(), nullptr, 0);
    ctx->VSSetShader(s.vs.Get(), nullptr, 0);
    ctx->GSSetShader(s.gs.Get(), nullptr, 0);
    ctx->HSSetShader(s.hs.Get(), nullptr, 0);
    ctx->DSSetShader(s.ds.Get(), nullptr, 0);
    ID3D11Buffer* vsCb = s.vsConstantBuffer.Get();
    ctx->VSSetConstantBuffers(0, 1, &vsCb);
    ID3D11Buffer* psCb = s.psConstantBuffer.Get();
    ctx->PSSetConstantBuffers(0, 1, &psCb);
    ctx->IASetPrimitiveTopology(s.primitiveTopology);
    ctx->IASetIndexBuffer(s.indexBuffer.Get(), s.indexBufferFormat, s.indexBufferOffset);
    ID3D11Buffer* vb = s.vertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &s.vertexBufferStride, &s.vertexBufferOffset);
    ctx->IASetInputLayout(s.inputLayout.Get());
}

bool applyD3D11Scissor(
    ID3D11DeviceContext* ctx,
    const Rect& clipRect,
    int viewportWidth,
    int viewportHeight) {
    const LONG left = std::max<LONG>(0, static_cast<LONG>(std::floor(clipRect.x)));
    const LONG top = std::max<LONG>(0, static_cast<LONG>(std::floor(clipRect.y)));
    const LONG right = std::min<LONG>(
        static_cast<LONG>(viewportWidth),
        static_cast<LONG>(std::ceil(clipRect.right())));
    const LONG bottom = std::min<LONG>(
        static_cast<LONG>(viewportHeight),
        static_cast<LONG>(std::ceil(clipRect.bottom())));
    if (right <= left || bottom <= top) {
        return false;
    }
    const D3D11_RECT rect{left, top, right, bottom};
    ctx->RSSetScissorRects(1, &rect);
    return true;
}
}

D3D11Backend::D3D11Backend(
    Context& context,
    ID3D11Device* device,
    ID3D11DeviceContext* deviceContext)
    : _context(context), _device(device), _immediateContext(deviceContext) {
    if (_device != nullptr && _immediateContext == nullptr) {
        _device->GetImmediateContext(_immediateContext.GetAddressOf());
    }
    _isInitialized = initializeResources();
    if (_isInitialized) {
        _context.setTextureCallbacks({
            [this](int width, int height, const uint8_t* rgba8) {
                return createTextureRgba8(width, height, rgba8);
            },
            [this](TextureId texId) {
                destroyTexture(texId);
            }
        });
    }
}

D3D11Backend::~D3D11Backend() {
    _context.setPopupWindowCallbacks({});
    _popupSwapchains.clear();
    _context.clearImageTextureCache();
    _context.setTextureCallbacks({});
}

bool D3D11Backend::isValid() const {
    return _isInitialized;
}

void D3D11Backend::setPreserveHostState(bool preserve) {
    _preserveHostState = preserve;
}

void D3D11Backend::setBackdropTexture(TextureId textureId) {
    _userBackdropTexture = textureId;
}

TextureId D3D11Backend::createTextureRgba8(int width, int height, const uint8_t* pixels) {
    if (!_isInitialized || width <= 0 || height <= 0 || pixels == nullptr) {
        return kNoTexture;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem = pixels;
    initData.SysMemPitch = static_cast<UINT>(width * 4);

    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(_device->CreateTexture2D(&desc, &initData, tex.GetAddressOf()))) {
        return kNoTexture;
    }

    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(_device->CreateShaderResourceView(tex.Get(), nullptr, srv.GetAddressOf()))) {
        return kNoTexture;
    }

    const TextureId id = _nextTextureId++;
    _userTextures[id] = srv;
    return id;
}

TextureId D3D11Backend::registerExternalTexture(ID3D11ShaderResourceView* srv) {
    if (!_isInitialized || srv == nullptr) {
        return kNoTexture;
    }
    const TextureId id = _nextTextureId++;
    _userTextures[id] = srv;
    return id;
}

void D3D11Backend::destroyTexture(TextureId textureId) {
    _userTextures.erase(textureId);
}

void D3D11Backend::render(ID3D11DeviceContext* overrideContext) {
    ID3D11DeviceContext* ctx = overrideContext != nullptr ? overrideContext : _immediateContext.Get();
    if (!_isInitialized || ctx == nullptr) {
        return;
    }

    const Vec2 viewport = _context.viewportSize();
    const Vec2 framebuffer = _context.framebufferSize();
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    RenderPlannerOptions planOptions;
    planOptions.framebufferWidth = static_cast<int>(std::lround(framebuffer.x));
    planOptions.framebufferHeight = static_cast<int>(std::lround(framebuffer.y));
    planOptions.flipFramebufferUvY = false;
    planOptions.hasUserBackdrop = _userBackdropTexture != kNoTexture;
    planOptions.userBackdropBottomLeftOrigin = false;
    RenderPlanner::build(drawList, _context.fontAtlas(), viewport, planOptions, _renderPlan);

    if (_renderPlan.steps.empty()) {
        return;
    }

    SavedD3D11State saved;
    ComPtr<ID3D11RenderTargetView> rootRtv;
    ComPtr<ID3D11DepthStencilView> rootDsv;
    if (_preserveHostState) {
        saved = captureD3D11State(ctx);
        rootRtv = saved.rtv;
        rootDsv = saved.dsv;
    } else {
        ctx->OMGetRenderTargets(1, rootRtv.GetAddressOf(), rootDsv.GetAddressOf());
    }

    executePlan(ctx, _renderPlan, rootRtv.Get(), rootDsv.Get());

    if (_preserveHostState) {
        restoreD3D11State(ctx, saved);
    }
}

bool D3D11Backend::renderToWindow(
    void* nativeWindowHandle,
    int width,
    int height,
    const RenderPlan& plan,
    bool present,
    ID3D11DeviceContext* overrideContext) {
    ID3D11DeviceContext* ctx = overrideContext != nullptr ? overrideContext : _immediateContext.Get();
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (!_isInitialized || ctx == nullptr || hwnd == nullptr || width <= 0 || height <= 0 || plan.steps.empty()) {
        return false;
    }

    const uintptr_t key = reinterpret_cast<uintptr_t>(nativeWindowHandle);
    PopupSwapchainSlot& slot = _popupSwapchains[key];
    if (slot.swapChain == nullptr) {
        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory> factory;
        if (FAILED(_device.As(&dxgiDevice)) ||
            FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) ||
            FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) {
            return false;
        }
        DXGI_SWAP_CHAIN_DESC scDesc{};
        scDesc.BufferCount = 2;
        scDesc.BufferDesc.Width = static_cast<UINT>(width);
        scDesc.BufferDesc.Height = static_cast<UINT>(height);
        scDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scDesc.OutputWindow = hwnd;
        scDesc.SampleDesc.Count = 1;
        scDesc.Windowed = TRUE;
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        if (FAILED(factory->CreateSwapChain(_device.Get(), &scDesc, slot.swapChain.GetAddressOf()))) {
            _popupSwapchains.erase(key);
            return false;
        }
    } else if (slot.width != width || slot.height != height) {
        ComPtr<ID3D11RenderTargetView> boundRtv;
        ComPtr<ID3D11DepthStencilView> boundDsv;
        ctx->OMGetRenderTargets(1, boundRtv.GetAddressOf(), boundDsv.GetAddressOf());
        if (boundRtv.Get() == slot.rtv.Get()) {
            ID3D11RenderTargetView* nullRtv = nullptr;
            ctx->OMSetRenderTargets(1, &nullRtv, boundDsv.Get());
        }
        boundRtv.Reset();
        boundDsv.Reset();
        slot.rtv.Reset();
        if (FAILED(slot.swapChain->ResizeBuffers(
                0,
                static_cast<UINT>(width),
                static_cast<UINT>(height),
                DXGI_FORMAT_UNKNOWN,
                0))) {
            return false;
        }
    }

    if (slot.rtv == nullptr) {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (FAILED(slot.swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()))) ||
            FAILED(_device->CreateRenderTargetView(backBuffer.Get(), nullptr, slot.rtv.GetAddressOf()))) {
            return false;
        }
    }
    slot.width = width;
    slot.height = height;

    SavedD3D11State saved;
    if (_preserveHostState) {
        saved = captureD3D11State(ctx);
    }

    const FLOAT clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    ctx->ClearRenderTargetView(slot.rtv.Get(), clearColor);
    executePlan(ctx, plan, slot.rtv.Get(), nullptr);

    if (_preserveHostState) {
        restoreD3D11State(ctx, saved);
    }
    if (present) {
        slot.swapChain->Present(0, 0);
    }
    return true;
}

void D3D11Backend::destroyPopupSwapchain(void* nativeWindowHandle) {
    _popupSwapchains.erase(reinterpret_cast<uintptr_t>(nativeWindowHandle));
}

void D3D11Backend::enableNativePopupWindows(bool enabled) {
    if (!enabled) {
        _context.setPopupWindowCallbacks({});
        return;
    }
    PopupWindowCallbacks cb;
    cb.createPopupWindow = [this](const Rect& bounds) -> uint64_t {
        const int x = static_cast<int>(std::lround(bounds.x));
        const int y = static_cast<int>(std::lround(bounds.y));
        const int w = std::max(16, static_cast<int>(std::lround(bounds.width)));
        const int h = std::max(16, static_cast<int>(std::lround(bounds.height)));
        HWND hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
            L"STATIC",
            L"HoloPopup",
            WS_POPUP | WS_VISIBLE,
            x,
            y,
            w,
            h,
            static_cast<HWND>(_context.nativeWindowHandle()),
            nullptr,
            GetModuleHandleW(nullptr),
            nullptr);
        return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(hwnd));
    };
    cb.updatePopupWindow = [](uint64_t popupHandle, const Rect& bounds) {
        HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(popupHandle));
        if (hwnd != nullptr && IsWindow(hwnd)) {
            SetWindowPos(
                hwnd,
                HWND_TOPMOST,
                static_cast<int>(std::lround(bounds.x)),
                static_cast<int>(std::lround(bounds.y)),
                std::max(16, static_cast<int>(std::lround(bounds.width))),
                std::max(16, static_cast<int>(std::lround(bounds.height))),
                SWP_NOACTIVATE);
        }
    };
    cb.destroyPopupWindow = [this](uint64_t popupHandle) {
        HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(popupHandle));
        destroyPopupSwapchain(hwnd);
        if (hwnd != nullptr && IsWindow(hwnd)) {
            DestroyWindow(hwnd);
        }
    };
    _context.setPopupWindowCallbacks(std::move(cb));
}

void D3D11Backend::executePlan(
    ID3D11DeviceContext* ctx,
    const RenderPlan& plan,
    ID3D11RenderTargetView* rootRtvPtr,
    ID3D11DepthStencilView* rootDsvPtr) {
    ComPtr<ID3D11RenderTargetView> rootRtv(rootRtvPtr);
    ComPtr<ID3D11DepthStencilView> rootDsv(rootDsvPtr);
    const Vec2 viewport = (plan.logicalViewport.x > 0.0f && plan.logicalViewport.y > 0.0f)
        ? plan.logicalViewport
        : Vec2(
            static_cast<float>(std::max(1, plan.viewportWidth)),
            static_cast<float>(std::max(1, plan.viewportHeight)));

    syncFontAtlasTexture(ctx);

    if (!ensureVertexAndIndexCapacity(
            plan.uiVertices.size(),
            plan.uiIndices.size(),
            plan.effectVertices.size()) ||
        !ensureOffscreenTargets(plan)) {
        return;
    }

    if (plan.geometryHash != _lastGeometryHash || _lastGeometryHash == 0) {
        if (!plan.uiVertices.empty()) {
            D3D11_MAPPED_SUBRESOURCE vMap{};
            if (SUCCEEDED(ctx->Map(_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &vMap))) {
                std::memcpy(vMap.pData, plan.uiVertices.data(), plan.uiVertices.size_bytes());
                ctx->Unmap(_vertexBuffer.Get(), 0);
            }
        }
        if (!plan.uiIndices.empty()) {
            D3D11_MAPPED_SUBRESOURCE iMap{};
            if (SUCCEEDED(ctx->Map(_indexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &iMap))) {
                std::memcpy(iMap.pData, plan.uiIndices.data(), plan.uiIndices.size_bytes());
                ctx->Unmap(_indexBuffer.Get(), 0);
            }
        }
        _lastGeometryHash = plan.geometryHash;
    }

    if (!plan.effectVertices.empty()) {
        D3D11_MAPPED_SUBRESOURCE eMap{};
        if (SUCCEEDED(ctx->Map(_effectVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &eMap))) {
            std::memcpy(
                eMap.pData,
                plan.effectVertices.data(),
                plan.effectVertices.size() * sizeof(EffectVertex));
            ctx->Unmap(_effectVertexBuffer.Get(), 0);
        }
    }

    ctx->RSSetState(_rasterizerState.Get());
    ctx->OMSetDepthStencilState(_depthDisabledState.Get(), 0);
    ID3D11SamplerState* linearSamp = _linearSampler.Get();
    ID3D11SamplerState* linearSamplers[2] = {linearSamp, linearSamp};
    ctx->PSSetSamplers(0, 2, linearSamplers);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);

    ActiveD3D11Pipeline activePipeline = ActiveD3D11Pipeline::None;
    int activeTargetW = plan.viewportWidth;
    int activeTargetH = plan.viewportHeight;
    ID3D11ShaderResourceView* boundSrv = nullptr;

    auto resolveRtv = [&](uint32_t targetIdx) -> ID3D11RenderTargetView* {
        if (targetIdx == kMainRenderTarget) {
            return rootRtv.Get();
        }
        return _offscreenTargets[targetIdx - 1].rtv.Get();
    };

    auto resolveDsv = [&](uint32_t targetIdx) -> ID3D11DepthStencilView* {
        return targetIdx == kMainRenderTarget ? rootDsv.Get() : nullptr;
    };

    auto resolveSrv = [&](uint32_t targetIdx) -> ID3D11ShaderResourceView* {
        if (targetIdx == kUserBackdropTarget) {
            if (_userBackdropTexture != kNoTexture) {
                const auto it = _userTextures.find(_userBackdropTexture);
                if (it != _userTextures.end()) {
                    return it->second.Get();
                }
            }
            return _whiteSrv.Get();
        }
        if (targetIdx == kMainRenderTarget || targetIdx - 1 >= _offscreenTargets.size()) {
            return _whiteSrv.Get();
        }
        return _offscreenTargets[targetIdx - 1].srv.Get();
    };

    auto ensureUiPipeline = [&]() {
        if (activePipeline == ActiveD3D11Pipeline::Ui) {
            return;
        }
        const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        ctx->OMSetBlendState(_alphaBlendState.Get(), blendFactor, 0xFFFFFFFFu);

        UiConstantsData cbuf{};
        cbuf.viewportSize[0] = viewport.x;
        cbuf.viewportSize[1] = viewport.y;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(ctx->Map(_uiConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, &cbuf, sizeof(cbuf));
            ctx->Unmap(_uiConstantBuffer.Get(), 0);
        }

        ctx->IASetInputLayout(_uiInputLayout.Get());
        const UINT stride = sizeof(DrawVertex);
        const UINT offset = 0;
        ID3D11Buffer* vb = _vertexBuffer.Get();
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetIndexBuffer(_indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        ctx->VSSetShader(_uiVs.Get(), nullptr, 0);
        ID3D11Buffer* cb = _uiConstantBuffer.Get();
        ctx->VSSetConstantBuffers(0, 1, &cb);
        ctx->PSSetShader(_uiPs.Get(), nullptr, 0);
        activePipeline = ActiveD3D11Pipeline::Ui;
    };

    auto ensureEffectPipeline = [&](bool isBlur) {
        const ActiveD3D11Pipeline wanted = isBlur
            ? ActiveD3D11Pipeline::EffectBlur
            : ActiveD3D11Pipeline::EffectComposite;
        if (activePipeline == wanted) {
            return;
        }
        const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        ctx->OMSetBlendState(
            isBlur ? _opaqueBlendState.Get() : _premulBlendState.Get(),
            blendFactor,
            0xFFFFFFFFu);

        if (activePipeline != ActiveD3D11Pipeline::EffectBlur &&
            activePipeline != ActiveD3D11Pipeline::EffectComposite) {
            ctx->IASetInputLayout(_effectInputLayout.Get());
            const UINT stride = sizeof(EffectVertex);
            const UINT offset = 0;
            ID3D11Buffer* evb = _effectVertexBuffer.Get();
            ctx->IASetVertexBuffers(0, 1, &evb, &stride, &offset);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(_effectVs.Get(), nullptr, 0);
            ctx->PSSetShader(_effectPs.Get(), nullptr, 0);
            ID3D11Buffer* effCb = _effectConstantBuffer.Get();
            ctx->VSSetConstantBuffers(0, 1, &effCb);
            ctx->PSSetConstantBuffers(0, 1, &effCb);
        }
        activePipeline = wanted;
    };

    for (const RenderStep& step : plan.steps) {
        if (step.kind == RenderStepKind::BeginTarget) {
            ID3D11ShaderResourceView* nullSrvs[2] = {nullptr, nullptr};
            ctx->PSSetShaderResources(0, 2, nullSrvs);
            boundSrv = nullptr;

            ID3D11RenderTargetView* targetRtv = resolveRtv(step.targetIndex);
            ctx->OMSetRenderTargets(1, &targetRtv, resolveDsv(step.targetIndex));
            activeTargetW = step.targetWidth;
            activeTargetH = step.targetHeight;
            const D3D11_VIEWPORT vp{
                0.0f,
                0.0f,
                static_cast<float>(activeTargetW),
                static_cast<float>(activeTargetH),
                0.0f,
                1.0f
            };
            ctx->RSSetViewports(1, &vp);
            if (step.clearTarget && targetRtv != nullptr) {
                const FLOAT clearZero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                ctx->ClearRenderTargetView(targetRtv, clearZero);
            }
            continue;
        }

        if (step.kind == RenderStepKind::CopyBackdrop) {
            if (step.targetIndex == kMainRenderTarget ||
                step.targetIndex - 1 >= _offscreenTargets.size()) {
                continue;
            }
            ID3D11RenderTargetView* srcRtv = resolveRtv(step.sourceTargetIndex);
            if (srcRtv == nullptr) {
                continue;
            }
            ComPtr<ID3D11Resource> rtResource;
            srcRtv->GetResource(rtResource.GetAddressOf());
            ComPtr<ID3D11Texture2D> srcTex;
            if (rtResource == nullptr || FAILED(rtResource.As(&srcTex))) {
                continue;
            }
            D3D11_TEXTURE2D_DESC srcDesc{};
            srcTex->GetDesc(&srcDesc);
            RenderTargetSlot& dstSlot = _offscreenTargets[step.targetIndex - 1];
            if (!ensureRenderTarget(
                    dstSlot,
                    static_cast<int>(srcDesc.Width),
                    static_cast<int>(srcDesc.Height),
                    srcDesc.Format)) {
                continue;
            }
            if (srcDesc.SampleDesc.Count > 1) {
                ctx->ResolveSubresource(dstSlot.texture.Get(), 0, srcTex.Get(), 0, srcDesc.Format);
            } else {
                ctx->CopyResource(dstSlot.texture.Get(), srcTex.Get());
            }
            continue;
        }

        if (step.kind == RenderStepKind::DrawBatch) {
            if (step.indexCount == 0 || !applyD3D11Scissor(ctx, step.clipRect, activeTargetW, activeTargetH)) {
                continue;
            }
            ensureUiPipeline();

            ID3D11ShaderResourceView* srv = _whiteSrv.Get();
            if (step.textureId == kFontAtlasTexture) {
                if (_fontAtlasSrv != nullptr) {
                    srv = _fontAtlasSrv.Get();
                }
            } else if (step.textureId != kNoTexture) {
                const auto it = _userTextures.find(step.textureId);
                if (it != _userTextures.end()) {
                    srv = it->second.Get();
                }
            }
            if (boundSrv != srv) {
                ctx->PSSetShaderResources(0, 1, &srv);
                boundSrv = srv;
            }
            ctx->DrawIndexed(step.indexCount, step.indexOffset, 0);
            continue;
        }

        if (step.kind == RenderStepKind::EffectQuad) {
            if (!applyD3D11Scissor(ctx, step.clipRect, activeTargetW, activeTargetH)) {
                continue;
            }
            const bool hasBackdrop = step.backdropTargetIndex != kNoBackdropTarget;
            ensureEffectPipeline(step.effectMode == EffectQuadMode::BlurPass || hasBackdrop);

            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (SUCCEEDED(ctx->Map(_effectConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
                std::memcpy(mapped.pData, &step.effectConstants, sizeof(EffectConstants));
                ctx->Unmap(_effectConstantBuffer.Get(), 0);
            }

            ID3D11ShaderResourceView* srcSrv = resolveSrv(step.sourceTargetIndex);
            ID3D11ShaderResourceView* backdropSrv = hasBackdrop
                ? resolveSrv(step.backdropTargetIndex)
                : _whiteSrv.Get();
            ID3D11ShaderResourceView* srvs[2] = {srcSrv, backdropSrv};
            ctx->PSSetShaderResources(0, 2, srvs);
            boundSrv = srcSrv;
            ctx->Draw(6, step.effectVertexOffset);
        }
    }
}

bool D3D11Backend::ensureVertexAndIndexCapacity(
    size_t vertexCount,
    size_t indexCount,
    size_t effectVertexCount) {
    if (vertexCount > _vertexCapacity) {
        _vertexCapacity = std::max<size_t>(vertexCount * 2, 1024);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(_vertexCapacity * sizeof(DrawVertex));
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        _vertexBuffer.Reset();
        if (FAILED(_device->CreateBuffer(&desc, nullptr, _vertexBuffer.GetAddressOf()))) {
            return false;
        }
    }

    if (indexCount > _indexCapacity) {
        _indexCapacity = std::max<size_t>(indexCount * 2, 2048);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(_indexCapacity * sizeof(uint32_t));
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        _indexBuffer.Reset();
        if (FAILED(_device->CreateBuffer(&desc, nullptr, _indexBuffer.GetAddressOf()))) {
            return false;
        }
    }

    if (effectVertexCount > _effectVertexCapacity) {
        _effectVertexCapacity = std::max<size_t>(effectVertexCount * 2, 24);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(_effectVertexCapacity * sizeof(EffectVertex));
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        _effectVertexBuffer.Reset();
        if (FAILED(_device->CreateBuffer(&desc, nullptr, _effectVertexBuffer.GetAddressOf()))) {
            return false;
        }
    }

    return true;
}

bool D3D11Backend::ensureOffscreenTargets(const RenderPlan& plan) {
    if (_offscreenTargets.size() < plan.offscreenTargets.size()) {
        _offscreenTargets.resize(plan.offscreenTargets.size());
    }
    for (size_t i = 0; i < plan.offscreenTargets.size(); i++) {
        const RenderTargetSpec& spec = plan.offscreenTargets[i];
        const DXGI_FORMAT fmt = _offscreenTargets[i].format != DXGI_FORMAT_UNKNOWN
            ? _offscreenTargets[i].format
            : DXGI_FORMAT_R8G8B8A8_UNORM;
        if (!ensureRenderTarget(_offscreenTargets[i], spec.width, spec.height, fmt)) {
            return false;
        }
    }
    return true;
}

bool D3D11Backend::ensureRenderTarget(
    RenderTargetSlot& slot,
    int width,
    int height,
    DXGI_FORMAT format) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (slot.texture != nullptr &&
        slot.width == width &&
        slot.height == height &&
        slot.format == format) {
        return true;
    }

    slot = RenderTargetSlot{};

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(_device->CreateTexture2D(&desc, nullptr, slot.texture.GetAddressOf()))) {
        return false;
    }
    if (FAILED(_device->CreateRenderTargetView(
            slot.texture.Get(),
            nullptr,
            slot.rtv.GetAddressOf()))) {
        return false;
    }
    if (FAILED(_device->CreateShaderResourceView(
            slot.texture.Get(),
            nullptr,
            slot.srv.GetAddressOf()))) {
        return false;
    }

    slot.width = width;
    slot.height = height;
    slot.format = format;
    return true;
}

void D3D11Backend::syncFontAtlasTexture(ID3D11DeviceContext* ctx) {
    const FontAtlas& atlas = _context.fontAtlas();
    if (atlas.revision() == _uploadedAtlasRevision && _fontAtlasSrv != nullptr) {
        return;
    }

    const int width = atlas.atlasWidth();
    const int height = atlas.atlasHeight();
    const auto pixels = atlas.pixelsR8();

    if (_fontAtlasTex == nullptr || width != _uploadedAtlasWidth || height != _uploadedAtlasHeight) {
        _fontAtlasTex.Reset();
        _fontAtlasSrv.Reset();

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA initData{};
        initData.pSysMem = pixels.data();
        initData.SysMemPitch = static_cast<UINT>(width);

        if (SUCCEEDED(_device->CreateTexture2D(&desc, &initData, _fontAtlasTex.GetAddressOf())) &&
            SUCCEEDED(_device->CreateShaderResourceView(
                _fontAtlasTex.Get(),
                nullptr,
                _fontAtlasSrv.GetAddressOf()))) {
            _uploadedAtlasWidth = width;
            _uploadedAtlasHeight = height;
            _uploadedAtlasRevision = atlas.revision();
        } else {
            _fontAtlasTex.Reset();
            _fontAtlasSrv.Reset();
            _uploadedAtlasWidth = 0;
            _uploadedAtlasHeight = 0;
        }
    } else {
        ctx->UpdateSubresource(
            _fontAtlasTex.Get(),
            0,
            nullptr,
            pixels.data(),
            static_cast<UINT>(width),
            0);
        _uploadedAtlasRevision = atlas.revision();
    }
}

bool D3D11Backend::initializeResources() {
    if (_device == nullptr || _immediateContext == nullptr) {
        return false;
    }

    if (FAILED(_device->CreateVertexShader(
            shader::kD3D11UIVsDxbc,
            shader::kD3D11UIVsDxbcSize,
            nullptr,
            _uiVs.GetAddressOf()))) {
        return false;
    }
    if (FAILED(_device->CreatePixelShader(
            shader::kD3D11UIPsDxbc,
            shader::kD3D11UIPsDxbcSize,
            nullptr,
            _uiPs.GetAddressOf()))) {
        return false;
    }
    if (FAILED(_device->CreateVertexShader(
            shader::kD3D11EffectVsDxbc,
            shader::kD3D11EffectVsDxbcSize,
            nullptr,
            _effectVs.GetAddressOf()))) {
        return false;
    }
    if (FAILED(_device->CreatePixelShader(
            shader::kD3D11EffectPsDxbc,
            shader::kD3D11EffectPsDxbcSize,
            nullptr,
            _effectPs.GetAddressOf()))) {
        return false;
    }

    const D3D11_INPUT_ELEMENT_DESC uiLayoutDesc[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, position)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, uv)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0,
            static_cast<UINT>(offsetof(DrawVertex, primaryColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 0,
            static_cast<UINT>(offsetof(DrawVertex, secondaryColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 2, DXGI_FORMAT_R8G8B8A8_UNORM, 0,
            static_cast<UINT>(offsetof(DrawVertex, borderColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, localPosition)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, cornerRadii)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, borderWidth)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, borderStyle)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 3, DXGI_FORMAT_R8G8B8A8_UNORM, 0,
            static_cast<UINT>(offsetof(DrawVertex, midColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, gradientMidStop)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 6, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, borderTop)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 4, DXGI_FORMAT_R8G8B8A8_UNORM, 0,
            static_cast<UINT>(offsetof(DrawVertex, stop3Color)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 5, DXGI_FORMAT_R8G8B8A8_UNORM, 0,
            static_cast<UINT>(offsetof(DrawVertex, stop4Color)), D3D11_INPUT_PER_VERTEX_DATA, 0}
    };

    if (FAILED(_device->CreateInputLayout(
            uiLayoutDesc,
            14,
            shader::kD3D11UIVsDxbc,
            shader::kD3D11UIVsDxbcSize,
            _uiInputLayout.GetAddressOf()))) {
        return false;
    }

    const D3D11_INPUT_ELEMENT_DESC effLayoutDesc[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
            static_cast<UINT>(offsetof(EffectVertex, position)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
            static_cast<UINT>(offsetof(EffectVertex, uv)), D3D11_INPUT_PER_VERTEX_DATA, 0}
    };
    if (FAILED(_device->CreateInputLayout(
            effLayoutDesc,
            2,
            shader::kD3D11EffectVsDxbc,
            shader::kD3D11EffectVsDxbcSize,
            _effectInputLayout.GetAddressOf()))) {
        return false;
    }

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth = sizeof(UiConstantsData);
    cbDesc.Usage = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(_device->CreateBuffer(&cbDesc, nullptr, _uiConstantBuffer.GetAddressOf()))) {
        return false;
    }

    cbDesc.ByteWidth = sizeof(EffectConstants);
    if (FAILED(_device->CreateBuffer(&cbDesc, nullptr, _effectConstantBuffer.GetAddressOf()))) {
        return false;
    }

    D3D11_BUFFER_DESC evbDesc{};
    evbDesc.ByteWidth = sizeof(EffectVertex) * 6;
    evbDesc.Usage = D3D11_USAGE_DYNAMIC;
    evbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    evbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(_device->CreateBuffer(&evbDesc, nullptr, _effectVertexBuffer.GetAddressOf()))) {
        return false;
    }

    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(_device->CreateBlendState(&blendDesc, _alphaBlendState.GetAddressOf()))) {
        return false;
    }

    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    if (FAILED(_device->CreateBlendState(&blendDesc, _premulBlendState.GetAddressOf()))) {
        return false;
    }

    blendDesc.RenderTarget[0].BlendEnable = FALSE;
    if (FAILED(_device->CreateBlendState(&blendDesc, _opaqueBlendState.GetAddressOf()))) {
        return false;
    }

    D3D11_RASTERIZER_DESC rsDesc{};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE;
    rsDesc.ScissorEnable = TRUE;
    rsDesc.DepthClipEnable = TRUE;
    if (FAILED(_device->CreateRasterizerState(&rsDesc, _rasterizerState.GetAddressOf()))) {
        return false;
    }

    D3D11_DEPTH_STENCIL_DESC dsDesc{};
    dsDesc.DepthEnable = FALSE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dsDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    dsDesc.StencilEnable = FALSE;
    if (FAILED(_device->CreateDepthStencilState(&dsDesc, _depthDisabledState.GetAddressOf()))) {
        return false;
    }

    D3D11_SAMPLER_DESC sampDesc{};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    if (FAILED(_device->CreateSamplerState(&sampDesc, _linearSampler.GetAddressOf()))) {
        return false;
    }

    const uint8_t whitePx[4] = {255, 255, 255, 255};
    D3D11_TEXTURE2D_DESC whiteDesc{};
    whiteDesc.Width = 1;
    whiteDesc.Height = 1;
    whiteDesc.MipLevels = 1;
    whiteDesc.ArraySize = 1;
    whiteDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    whiteDesc.SampleDesc.Count = 1;
    whiteDesc.Usage = D3D11_USAGE_IMMUTABLE;
    whiteDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA whiteInit{whitePx, 4, 0};
    ComPtr<ID3D11Texture2D> whiteTex;
    if (FAILED(_device->CreateTexture2D(&whiteDesc, &whiteInit, whiteTex.GetAddressOf()))) {
        return false;
    }
    if (FAILED(_device->CreateShaderResourceView(
            whiteTex.Get(),
            nullptr,
            _whiteSrv.GetAddressOf()))) {
        return false;
    }

    return true;
}
}
