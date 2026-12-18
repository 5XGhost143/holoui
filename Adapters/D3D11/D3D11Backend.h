#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"
#include "Rendering/RenderPlanner.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <wrl/client.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace holo {
class D3D11Backend {
public:
    D3D11Backend(Context& context, ID3D11Device* device, ID3D11DeviceContext* deviceContext = nullptr);
    ~D3D11Backend();

    D3D11Backend(const D3D11Backend&) = delete;
    D3D11Backend& operator=(const D3D11Backend&) = delete;

    bool isValid() const;
    void render(ID3D11DeviceContext* overrideContext = nullptr);
    bool renderToWindow(
        void* nativeWindowHandle,
        int width,
        int height,
        const RenderPlan& plan,
        bool present = true,
        ID3D11DeviceContext* overrideContext = nullptr);
    void destroyPopupSwapchain(void* nativeWindowHandle);
    void enableNativePopupWindows(bool enabled = true);

    void setPreserveHostState(bool preserve);
    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(ID3D11ShaderResourceView* srv);
    void destroyTexture(TextureId textureId);

private:
    struct RenderTargetSlot {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
        int width = 0;
        int height = 0;
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    };

    bool initializeResources();
    void syncFontAtlasTexture(ID3D11DeviceContext* ctx);
    bool ensureVertexAndIndexCapacity(size_t vertexCount, size_t indexCount, size_t effectVertexCount);
    bool ensureRenderTarget(RenderTargetSlot& slot, int width, int height, DXGI_FORMAT format);
    bool ensureOffscreenTargets(const RenderPlan& plan);
    void executePlan(
        ID3D11DeviceContext* ctx,
        const RenderPlan& plan,
        ID3D11RenderTargetView* rootRtv,
        ID3D11DepthStencilView* rootDsv);

    struct PopupSwapchainSlot {
        Microsoft::WRL::ComPtr<IDXGISwapChain> swapChain;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        int width = 0;
        int height = 0;
    };

    Context& _context;
    Microsoft::WRL::ComPtr<ID3D11Device> _device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> _immediateContext;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> _uiVs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> _uiPs;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> _uiInputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> _uiConstantBuffer;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> _effectVs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> _effectPs;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> _effectInputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> _effectConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> _effectVertexBuffer;

    Microsoft::WRL::ComPtr<ID3D11Buffer> _vertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> _indexBuffer;
    size_t _vertexCapacity = 0;
    size_t _indexCapacity = 0;
    size_t _effectVertexCapacity = 0;

    Microsoft::WRL::ComPtr<ID3D11BlendState> _alphaBlendState;
    Microsoft::WRL::ComPtr<ID3D11BlendState> _premulBlendState;
    Microsoft::WRL::ComPtr<ID3D11BlendState> _opaqueBlendState;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> _rasterizerState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> _depthDisabledState;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> _linearSampler;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> _whiteSrv;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> _fontAtlasTex;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> _fontAtlasSrv;
    uint64_t _uploadedAtlasRevision = 0;
    int _uploadedAtlasWidth = 0;
    int _uploadedAtlasHeight = 0;
    uint64_t _lastGeometryHash = 0;

    TextureId _userBackdropTexture = kNoTexture;
    bool _preserveHostState = true;
    std::vector<RenderTargetSlot> _offscreenTargets;
    RenderPlan _renderPlan;

    TextureId _nextTextureId = 100;
    std::unordered_map<TextureId, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> _userTextures;
    std::unordered_map<uintptr_t, PopupSwapchainSlot> _popupSwapchains;
    bool _isInitialized = false;
};
}
