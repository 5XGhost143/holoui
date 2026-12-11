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

struct EffectConstantsData {
    float viewportAndPad[4];
    float modeAndStep[4];
    float colorAdjust[4];
    float maskBox[4];
    float maskRadii[4];
};

struct EffectVertex {
    Vec2 position;
    Vec2 uv;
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
    ComPtr<ID3D11ShaderResourceView> psShaderResource;
    ComPtr<ID3D11SamplerState> psSampler;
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
    ctx->PSGetShaderResources(0, 1, s.psShaderResource.GetAddressOf());
    ctx->PSGetSamplers(0, 1, s.psSampler.GetAddressOf());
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
    ID3D11ShaderResourceView* srv = s.psShaderResource.Get();
    ctx->PSSetShaderResources(0, 1, &srv);
    ID3D11SamplerState* samp = s.psSampler.Get();
    ctx->PSSetSamplers(0, 1, &samp);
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
}

D3D11Backend::~D3D11Backend() = default;

bool D3D11Backend::isValid() const {
    return _isInitialized;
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
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    const SavedD3D11State saved = captureD3D11State(ctx);
    syncFontAtlasTexture(ctx);

    const auto vertices = drawList.vertices();
    const auto indices = drawList.indices();
    if (!ensureVertexAndIndexCapacity(vertices.size(), indices.size())) {
        restoreD3D11State(ctx, saved);
        return;
    }

    if (!vertices.empty()) {
        D3D11_MAPPED_SUBRESOURCE vMap{};
        if (SUCCEEDED(ctx->Map(_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &vMap))) {
            std::memcpy(vMap.pData, vertices.data(), vertices.size_bytes());
            ctx->Unmap(_vertexBuffer.Get(), 0);
        }
    }
    if (!indices.empty()) {
        D3D11_MAPPED_SUBRESOURCE iMap{};
        if (SUCCEEDED(ctx->Map(_indexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &iMap))) {
            std::memcpy(iMap.pData, indices.data(), indices.size_bytes());
            ctx->Unmap(_indexBuffer.Get(), 0);
        }
    }

    const int viewportWidth = static_cast<int>(std::lround(viewport.x));
    const int viewportHeight = static_cast<int>(std::lround(viewport.y));

    std::vector<ActiveLayer> layerStack;
    std::fill(_layerInUse.begin(), _layerInUse.end(), false);

    auto activeRtv = [&]() -> ID3D11RenderTargetView* {
        return layerStack.empty() ? saved.rtv.Get() : _layerPool[layerStack.back().slot].rtv.Get();
    };
    auto activeDsv = [&]() -> ID3D11DepthStencilView* {
        return layerStack.empty() ? saved.dsv.Get() : nullptr;
    };

    bindUiPipeline(ctx, viewport, saved.rtv.Get(), saved.dsv.Get());

    for (const DrawCommand& command : drawList.commands()) {
        if (command.kind == DrawCommandKind::PushLayer) {
            const size_t slot = acquireLayerSlot(viewportWidth, viewportHeight);
            if (slot == kInvalidSlot) {
                continue;
            }
            layerStack.push_back(ActiveLayer{slot, command.effect, command.clipRect});
            const FLOAT clearRgba[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            ctx->ClearRenderTargetView(_layerPool[slot].rtv.Get(), clearRgba);
            bindUiPipeline(ctx, viewport, _layerPool[slot].rtv.Get(), nullptr);
            continue;
        }

        if (command.kind == DrawCommandKind::PopLayer) {
            if (layerStack.empty()) {
                continue;
            }
            const ActiveLayer finished = layerStack.back();
            layerStack.pop_back();
            const Rect fullViewport(0.0f, 0.0f, viewport.x, viewport.y);
            const Rect compositeBounds = finished.params.bounds.isEmpty()
                ? fullViewport
                : finished.params.bounds.intersect(fullViewport);

            ID3D11ShaderResourceView* compositeSrv = _layerPool[finished.slot].srv.Get();
            if (finished.params.blurRadius > 0.01f && !compositeBounds.isEmpty()) {
                compositeSrv = runTwoPassBlur(
                    ctx,
                    compositeSrv,
                    compositeBounds,
                    finished.params.blurRadius,
                    viewportWidth,
                    viewportHeight);
            }

            ID3D11RenderTargetView* dstRtv = activeRtv();
            ctx->OMSetRenderTargets(1, &dstRtv, activeDsv());
            const D3D11_VIEWPORT vp{0.0f, 0.0f, viewport.x, viewport.y, 0.0f, 1.0f};
            ctx->RSSetViewports(1, &vp);

            if (!compositeBounds.isEmpty() &&
                applyD3D11Scissor(ctx, finished.clipRect, viewportWidth, viewportHeight)) {
                const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                ctx->OMSetBlendState(_premulBlendState.Get(), blendFactor, 0xFFFFFFFFu);

                EffectConstantsData cbuf{};
                cbuf.viewportAndPad[0] = viewport.x;
                cbuf.viewportAndPad[1] = viewport.y;
                cbuf.modeAndStep[0] = 1.0f;
                cbuf.colorAdjust[0] = finished.params.brightness;
                cbuf.colorAdjust[1] = finished.params.grayscale;
                cbuf.colorAdjust[2] = finished.params.opacity;
                cbuf.colorAdjust[3] = 0.0f;

                D3D11_MAPPED_SUBRESOURCE mapped{};
                if (SUCCEEDED(ctx->Map(
                        _effectConstantBuffer.Get(),
                        0,
                        D3D11_MAP_WRITE_DISCARD,
                        0,
                        &mapped))) {
                    std::memcpy(mapped.pData, &cbuf, sizeof(cbuf));
                    ctx->Unmap(_effectConstantBuffer.Get(), 0);
                }

                ctx->VSSetShader(_effectVs.Get(), nullptr, 0);
                ctx->PSSetShader(_effectPs.Get(), nullptr, 0);
                ID3D11Buffer* effCb = _effectConstantBuffer.Get();
                ctx->VSSetConstantBuffers(0, 1, &effCb);
                ctx->PSSetConstantBuffers(0, 1, &effCb);
                ctx->PSSetShaderResources(0, 1, &compositeSrv);
                ID3D11SamplerState* samp = _linearSampler.Get();
                ctx->PSSetSamplers(0, 1, &samp);

                const float invW = 1.0f / viewport.x;
                const float invH = 1.0f / viewport.y;
                drawEffectQuad(
                    ctx,
                    compositeBounds,
                    Vec2(compositeBounds.x * invW, compositeBounds.y * invH),
                    Vec2(compositeBounds.right() * invW, compositeBounds.bottom() * invH));

                ID3D11ShaderResourceView* nullSrv = nullptr;
                ctx->PSSetShaderResources(0, 1, &nullSrv);
            }

            _layerInUse[finished.slot] = false;
            bindUiPipeline(ctx, viewport, activeRtv(), activeDsv());
            continue;
        }

        if (command.kind == DrawCommandKind::BackdropBlur) {
            executeBackdropBlur(
                ctx,
                command,
                viewportWidth,
                viewportHeight,
                activeRtv(),
                activeDsv(),
                layerStack.empty());
            bindUiPipeline(ctx, viewport, activeRtv(), activeDsv());
            continue;
        }

        if (command.indexCount == 0) {
            continue;
        }
        if (!applyD3D11Scissor(ctx, command.clipRect, viewportWidth, viewportHeight)) {
            continue;
        }

        ID3D11ShaderResourceView* srv = _whiteSrv.Get();
        if (command.textureId == kFontAtlasTexture) {
            if (_fontAtlasSrv != nullptr) {
                srv = _fontAtlasSrv.Get();
            }
        } else if (command.textureId != kNoTexture) {
            const auto it = _userTextures.find(command.textureId);
            if (it != _userTextures.end()) {
                srv = it->second.Get();
            }
        }

        ctx->PSSetShaderResources(0, 1, &srv);
        ctx->DrawIndexed(
            command.indexCount,
            command.indexOffset,
            static_cast<INT>(command.vertexOffset));
    }

    restoreD3D11State(ctx, saved);
}

bool D3D11Backend::ensureVertexAndIndexCapacity(size_t vertexCount, size_t indexCount) {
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

    return true;
}

bool D3D11Backend::ensureRenderTarget(RenderTargetSlot& slot, int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (slot.texture != nullptr && slot.width == width && slot.height == height) {
        return true;
    }

    slot = RenderTargetSlot{};

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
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
    return true;
}

size_t D3D11Backend::acquireLayerSlot(int width, int height) {
    for (size_t i = 0; i < _layerPool.size(); i++) {
        if (!_layerInUse[i]) {
            if (!ensureRenderTarget(_layerPool[i], width, height)) {
                return kInvalidSlot;
            }
            _layerInUse[i] = true;
            return i;
        }
    }
    RenderTargetSlot created;
    if (!ensureRenderTarget(created, width, height)) {
        return kInvalidSlot;
    }
    _layerPool.push_back(std::move(created));
    _layerInUse.push_back(true);
    return _layerPool.size() - 1;
}

ID3D11ShaderResourceView* D3D11Backend::runTwoPassBlur(
    ID3D11DeviceContext* ctx,
    ID3D11ShaderResourceView* sourceSrv,
    const Rect& region,
    float blurRadius,
    int viewportWidth,
    int viewportHeight) {
    if (!ensureRenderTarget(_blurPing, viewportWidth, viewportHeight) ||
        !ensureRenderTarget(_blurPong, viewportWidth, viewportHeight)) {
        return sourceSrv;
    }

    const float invW = 1.0f / static_cast<float>(viewportWidth);
    const float invH = 1.0f / static_cast<float>(viewportHeight);
    const Vec2 uvMin(region.x * invW, region.y * invH);
    const Vec2 uvMax(region.right() * invW, region.bottom() * invH);

    const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    ctx->OMSetBlendState(_opaqueBlendState.Get(), blendFactor, 0xFFFFFFFFu);
    ctx->VSSetShader(_effectVs.Get(), nullptr, 0);
    ctx->PSSetShader(_effectPs.Get(), nullptr, 0);
    ID3D11Buffer* effCb = _effectConstantBuffer.Get();
    ctx->VSSetConstantBuffers(0, 1, &effCb);
    ctx->PSSetConstantBuffers(0, 1, &effCb);
    ID3D11SamplerState* samp = _linearSampler.Get();
    ctx->PSSetSamplers(0, 1, &samp);

    const D3D11_VIEWPORT vp{
        0.0f,
        0.0f,
        static_cast<float>(viewportWidth),
        static_cast<float>(viewportHeight),
        0.0f,
        1.0f
    };
    ctx->RSSetViewports(1, &vp);

    auto executePass = [&](
        ID3D11RenderTargetView* dstRtv,
        ID3D11ShaderResourceView* srcSrv,
        float stepX,
        float stepY) {
        ID3D11ShaderResourceView* nullSrv = nullptr;
        ctx->PSSetShaderResources(0, 1, &nullSrv);
        ctx->OMSetRenderTargets(1, &dstRtv, nullptr);
        const FLOAT clearZero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        ctx->ClearRenderTargetView(dstRtv, clearZero);

        if (!applyD3D11Scissor(ctx, region, viewportWidth, viewportHeight)) {
            return;
        }

        EffectConstantsData cbuf{};
        cbuf.viewportAndPad[0] = static_cast<float>(viewportWidth);
        cbuf.viewportAndPad[1] = static_cast<float>(viewportHeight);
        cbuf.modeAndStep[0] = 0.0f;
        cbuf.modeAndStep[1] = stepX;
        cbuf.modeAndStep[2] = stepY;
        cbuf.modeAndStep[3] = blurRadius;

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(ctx->Map(_effectConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, &cbuf, sizeof(cbuf));
            ctx->Unmap(_effectConstantBuffer.Get(), 0);
        }

        ctx->PSSetShaderResources(0, 1, &srcSrv);
        drawEffectQuad(ctx, region, uvMin, uvMax);
    };

    executePass(_blurPing.rtv.Get(), sourceSrv, invW, 0.0f);
    executePass(_blurPong.rtv.Get(), _blurPing.srv.Get(), 0.0f, invH);

    ID3D11ShaderResourceView* nullSrv = nullptr;
    ctx->PSSetShaderResources(0, 1, &nullSrv);
    return _blurPong.srv.Get();
}

void D3D11Backend::executeBackdropBlur(
    ID3D11DeviceContext* ctx,
    const DrawCommand& command,
    int viewportWidth,
    int viewportHeight,
    ID3D11RenderTargetView* activeRtv,
    ID3D11DepthStencilView* activeDsv,
    bool isRootTarget) {
    const Rect& box = command.effect.bounds;
    if (box.isEmpty() || command.effect.blurRadius <= 0.01f) {
        return;
    }

    ID3D11ShaderResourceView* sourceSrv = nullptr;
    if (isRootTarget && _userBackdropTexture != kNoTexture) {
        const auto it = _userTextures.find(_userBackdropTexture);
        if (it != _userTextures.end()) {
            sourceSrv = it->second.Get();
        }
    }

    if (sourceSrv == nullptr && activeRtv != nullptr) {
        ComPtr<ID3D11Resource> rtResource;
        activeRtv->GetResource(rtResource.GetAddressOf());
        ComPtr<ID3D11Texture2D> rtTex;
        if (rtResource != nullptr && SUCCEEDED(rtResource.As(&rtTex))) {
            D3D11_TEXTURE2D_DESC rtDesc{};
            rtTex->GetDesc(&rtDesc);
            if (rtDesc.SampleDesc.Count == 1) {
                if (_backdropCopyTex == nullptr ||
                    _backdropCopyWidth != static_cast<int>(rtDesc.Width) ||
                    _backdropCopyHeight != static_cast<int>(rtDesc.Height)) {
                    _backdropCopyTex.Reset();
                    _backdropCopySrv.Reset();
                    D3D11_TEXTURE2D_DESC copyDesc = rtDesc;
                    copyDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    copyDesc.Usage = D3D11_USAGE_DEFAULT;
                    copyDesc.CPUAccessFlags = 0;
                    copyDesc.MiscFlags = 0;
                    if (SUCCEEDED(_device->CreateTexture2D(
                            &copyDesc,
                            nullptr,
                            _backdropCopyTex.GetAddressOf())) &&
                        SUCCEEDED(_device->CreateShaderResourceView(
                            _backdropCopyTex.Get(),
                            nullptr,
                            _backdropCopySrv.GetAddressOf()))) {
                        _backdropCopyWidth = static_cast<int>(rtDesc.Width);
                        _backdropCopyHeight = static_cast<int>(rtDesc.Height);
                    } else {
                        _backdropCopyTex.Reset();
                        _backdropCopySrv.Reset();
                        _backdropCopyWidth = 0;
                        _backdropCopyHeight = 0;
                    }
                }
                if (_backdropCopyTex != nullptr && _backdropCopySrv != nullptr) {
                    ctx->CopyResource(_backdropCopyTex.Get(), rtTex.Get());
                    sourceSrv = _backdropCopySrv.Get();
                }
            }
        }
    }

    if (sourceSrv == nullptr) {
        return;
    }

    const float pad = std::ceil(command.effect.blurRadius * 2.0f);
    const Rect padded = Rect(
        box.x - pad,
        box.y - pad,
        box.width + pad * 2.0f,
        box.height + pad * 2.0f).intersect(
            Rect(0.0f, 0.0f, static_cast<float>(viewportWidth), static_cast<float>(viewportHeight)));

    ID3D11ShaderResourceView* blurredSrv = runTwoPassBlur(
        ctx,
        sourceSrv,
        padded,
        command.effect.blurRadius,
        viewportWidth,
        viewportHeight);

    ctx->OMSetRenderTargets(1, &activeRtv, activeDsv);
    const D3D11_VIEWPORT vp{
        0.0f,
        0.0f,
        static_cast<float>(viewportWidth),
        static_cast<float>(viewportHeight),
        0.0f,
        1.0f
    };
    ctx->RSSetViewports(1, &vp);
    if (!applyD3D11Scissor(ctx, command.clipRect, viewportWidth, viewportHeight)) {
        return;
    }

    const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    ctx->OMSetBlendState(_premulBlendState.Get(), blendFactor, 0xFFFFFFFFu);

    const float invW = 1.0f / static_cast<float>(viewportWidth);
    const float invH = 1.0f / static_cast<float>(viewportHeight);

    EffectConstantsData cbuf{};
    cbuf.viewportAndPad[0] = static_cast<float>(viewportWidth);
    cbuf.viewportAndPad[1] = static_cast<float>(viewportHeight);
    cbuf.modeAndStep[0] = 1.0f;
    cbuf.colorAdjust[0] = 1.0f;
    cbuf.colorAdjust[1] = 0.0f;
    cbuf.colorAdjust[2] = 1.0f;
    cbuf.colorAdjust[3] = 1.0f;
    cbuf.maskBox[0] = box.x + box.width * 0.5f;
    cbuf.maskBox[1] = box.y + box.height * 0.5f;
    cbuf.maskBox[2] = box.width * 0.5f;
    cbuf.maskBox[3] = box.height * 0.5f;
    cbuf.maskRadii[0] = command.effect.radii.topLeft;
    cbuf.maskRadii[1] = command.effect.radii.topRight;
    cbuf.maskRadii[2] = command.effect.radii.bottomRight;
    cbuf.maskRadii[3] = command.effect.radii.bottomLeft;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(ctx->Map(_effectConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cbuf, sizeof(cbuf));
        ctx->Unmap(_effectConstantBuffer.Get(), 0);
    }

    ctx->VSSetShader(_effectVs.Get(), nullptr, 0);
    ctx->PSSetShader(_effectPs.Get(), nullptr, 0);
    ID3D11Buffer* effCb = _effectConstantBuffer.Get();
    ctx->VSSetConstantBuffers(0, 1, &effCb);
    ctx->PSSetConstantBuffers(0, 1, &effCb);
    ctx->PSSetShaderResources(0, 1, &blurredSrv);
    ID3D11SamplerState* samp = _linearSampler.Get();
    ctx->PSSetSamplers(0, 1, &samp);

    drawEffectQuad(
        ctx,
        box,
        Vec2(box.x * invW, box.y * invH),
        Vec2(box.right() * invW, box.bottom() * invH));

    ID3D11ShaderResourceView* nullSrv = nullptr;
    ctx->PSSetShaderResources(0, 1, &nullSrv);
}

void D3D11Backend::drawEffectQuad(
    ID3D11DeviceContext* ctx,
    const Rect& screenRect,
    const Vec2& uvMin,
    const Vec2& uvMax) {
    const float x0 = screenRect.x;
    const float y0 = screenRect.y;
    const float x1 = screenRect.right();
    const float y1 = screenRect.bottom();

    const EffectVertex quad[6] = {
        {Vec2(x0, y0), Vec2(uvMin.x, uvMin.y)},
        {Vec2(x1, y0), Vec2(uvMax.x, uvMin.y)},
        {Vec2(x1, y1), Vec2(uvMax.x, uvMax.y)},
        {Vec2(x0, y0), Vec2(uvMin.x, uvMin.y)},
        {Vec2(x1, y1), Vec2(uvMax.x, uvMax.y)},
        {Vec2(x0, y1), Vec2(uvMin.x, uvMax.y)}
    };

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(ctx->Map(_effectVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, quad, sizeof(quad));
        ctx->Unmap(_effectVertexBuffer.Get(), 0);
    }

    const UINT stride = sizeof(EffectVertex);
    const UINT offset = 0;
    ID3D11Buffer* vb = _effectVertexBuffer.Get();
    ctx->IASetInputLayout(_effectInputLayout.Get());
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->Draw(6, 0);
}

void D3D11Backend::bindUiPipeline(
    ID3D11DeviceContext* ctx,
    const Vec2& viewport,
    ID3D11RenderTargetView* targetRtv,
    ID3D11DepthStencilView* targetDsv) {
    ctx->OMSetRenderTargets(1, &targetRtv, targetDsv);

    const D3D11_VIEWPORT vp{0.0f, 0.0f, viewport.x, viewport.y, 0.0f, 1.0f};
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(_rasterizerState.Get());

    const FLOAT blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    ctx->OMSetBlendState(_alphaBlendState.Get(), blendFactor, 0xFFFFFFFFu);
    ctx->OMSetDepthStencilState(_depthDisabledState.Get(), 0);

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
    ID3D11SamplerState* samp = _linearSampler.Get();
    ctx->PSSetSamplers(0, 1, &samp);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);
}

void D3D11Backend::syncFontAtlasTexture(ID3D11DeviceContext* ctx) {
    const FontAtlas& atlas = _context.fontAtlas();
    if (atlas.revision() == _uploadedAtlasRevision && _fontAtlasSrv != nullptr) {
        return;
    }

    const int width = atlas.atlasWidth();
    const int height = atlas.atlasHeight();
    const auto pixels = atlas.pixelsRgba8();

    if (_fontAtlasTex == nullptr || width != _uploadedAtlasWidth || height != _uploadedAtlasHeight) {
        _fontAtlasTex.Reset();
        _fontAtlasSrv.Reset();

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
        initData.pSysMem = pixels.data();
        initData.SysMemPitch = static_cast<UINT>(width * 4);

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
            static_cast<UINT>(width * 4),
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
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, primaryColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, secondaryColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, borderColor)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, localPosition)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, cornerRadii)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
            static_cast<UINT>(offsetof(DrawVertex, borderWidth)), D3D11_INPUT_PER_VERTEX_DATA, 0}
    };

    if (FAILED(_device->CreateInputLayout(
            uiLayoutDesc,
            8,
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

    cbDesc.ByteWidth = sizeof(EffectConstantsData);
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
