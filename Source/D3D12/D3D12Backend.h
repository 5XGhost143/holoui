#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace holo {
class D3D12Backend {
public:
    D3D12Backend(
        Context& context,
        ID3D12Device* device,
        DXGI_FORMAT rtvFormat = DXGI_FORMAT_R8G8B8A8_UNORM,
        ID3D12CommandQueue* uploadQueue = nullptr);
    ~D3D12Backend();

    D3D12Backend(const D3D12Backend&) = delete;
    D3D12Backend& operator=(const D3D12Backend&) = delete;

    bool isValid() const;
    void render(ID3D12GraphicsCommandList* commandList);
    void render(
        ID3D12GraphicsCommandList* commandList,
        D3D12_CPU_DESCRIPTOR_HANDLE currentRtvHandle);

    void setBackdropTexture(TextureId textureId);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    TextureId registerExternalTexture(
        ID3D12Resource* resource,
        DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM);
    void destroyTexture(TextureId textureId);

private:
    static constexpr size_t kFramesInFlight = 3;
    static constexpr UINT kMaxSrvDescriptors = 512;
    static constexpr UINT kMaxRtvDescriptors = 64;
    static constexpr UINT kInvalidDescriptorSlot = UINT32_MAX;
    static constexpr size_t kInvalidTargetSlot = static_cast<size_t>(-1);

    struct UploadBuffer {
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        void* mapped = nullptr;
        uint64_t capacity = 0;
    };

    struct GpuTexture {
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        UINT srvIndex = kInvalidDescriptorSlot;
        int width = 0;
        int height = 0;
        D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    };

    struct OffscreenTarget {
        GpuTexture color;
        UINT rtvIndex = kInvalidDescriptorSlot;
    };

    bool initializeResources();
    UINT allocateSrvSlot();
    void freeSrvSlotImmediate(UINT index);
    void retireResource(Microsoft::WRL::ComPtr<ID3D12Resource> resource);
    void retireSrvSlot(UINT index);
    D3D12_CPU_DESCRIPTOR_HANDLE srvCpuHandle(UINT index) const;
    D3D12_GPU_DESCRIPTOR_HANDLE srvGpuHandle(UINT index) const;
    D3D12_CPU_DESCRIPTOR_HANDLE rtvCpuHandle(UINT index) const;

    bool ensureUploadBuffer(UploadBuffer& buf, uint64_t requiredBytes);
    bool recordTextureUpload(
        ID3D12GraphicsCommandList* cmd,
        GpuTexture& target,
        int width,
        int height,
        const uint8_t* pixels,
        UploadBuffer& staging);
    void transitionResource(
        ID3D12GraphicsCommandList* cmd,
        GpuTexture& tex,
        D3D12_RESOURCE_STATES newState);

    bool ensureOffscreenTarget(OffscreenTarget& target, int width, int height);
    size_t acquireLayerTarget(int width, int height);
    UINT runTwoPassBlur(
        ID3D12GraphicsCommandList* cmd,
        UINT sourceSrvIndex,
        const Rect& region,
        float blurRadius,
        int viewportWidth,
        int viewportHeight,
        UploadBuffer& quadBuf,
        uint64_t& ioQuadOffset);
    void bindUiState(
        ID3D12GraphicsCommandList* cmd,
        const Vec2& viewport,
        ID3D12PipelineState* pso,
        const D3D12_VERTEX_BUFFER_VIEW& vbView,
        const D3D12_INDEX_BUFFER_VIEW& ibView);

    Context& _context;
    Microsoft::WRL::ComPtr<ID3D12Device> _device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> _uploadQueue;
    DXGI_FORMAT _rtvFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> _srvHeap;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> _rtvHeap;
    UINT _srvDescriptorSize = 0;
    UINT _rtvDescriptorSize = 0;
    std::vector<UINT> _freeSrvSlots;
    UINT _nextSrvSlot = 0;
    UINT _nextRtvSlot = 0;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> _uiRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> _uiMainPso;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> _uiOffscreenPso;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> _effectRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> _effectBlurPso;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> _effectCompositeMainPso;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> _effectCompositeOffscreenPso;

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> _immAllocator;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> _immCmdList;
    Microsoft::WRL::ComPtr<ID3D12Fence> _immFence;
    uint64_t _immFenceValue = 0;

    std::array<UploadBuffer, kFramesInFlight> _vertexBuffers{};
    std::array<UploadBuffer, kFramesInFlight> _indexBuffers{};
    std::array<UploadBuffer, kFramesInFlight> _effectQuadBuffers{};
    std::array<UploadBuffer, kFramesInFlight> _atlasStagingBuffers{};
    std::array<std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>>, kFramesInFlight> _retiredResources{};
    std::array<std::vector<UINT>, kFramesInFlight> _retiredSrvSlots{};
    size_t _frameSlot = 0;

    GpuTexture _whiteTexture;
    UploadBuffer _whiteStagingBuffer;
    bool _whiteUploaded = false;
    GpuTexture _fontAtlasTexture;
    uint64_t _uploadedAtlasRevision = 0;

    OffscreenTarget _blurPing;
    OffscreenTarget _blurPong;
    std::vector<OffscreenTarget> _layerPool;
    std::vector<bool> _layerInUse;

    TextureId _nextTextureId = 100;
    std::unordered_map<TextureId, GpuTexture> _userTextures;
    TextureId _backdropTexture = kNoTexture;
    bool _isInitialized = false;
};
}
