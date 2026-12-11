#include "D3D12/D3D12Backend.h"

#include "Shader/D3D12/EffectPsDxbc.h"
#include "Shader/D3D12/EffectVsDxbc.h"
#include "Shader/D3D12/UIPsDxbc.h"
#include "Shader/D3D12/UIVsDxbc.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace holo {
namespace {
using Microsoft::WRL::ComPtr;

constexpr float kMinBlurRadius = 0.01f;
constexpr float kBlurHaloFactor = 2.0f;

struct EffectVertex {
    Vec2 position;
    Vec2 uv;
};

struct EffectRootConstants {
    float viewportAndPad[4];
    float modeAndStep[4];
    float colorAdjust[4];
    float maskBox[4];
    float maskRadii[4];
};

UINT alignRowPitch(UINT rowBytes) {
    return (rowBytes + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u) &
        ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u);
}

bool computeD3D12Scissor(
    const Rect& clipRect,
    int viewportWidth,
    int viewportHeight,
    D3D12_RECT& outRect) {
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
    outRect = D3D12_RECT{left, top, right, bottom};
    return true;
}

void writeQuadVerts(
    const Rect& screenRect,
    const Vec2& uvMin,
    const Vec2& uvMax,
    EffectVertex* dst) {
    const float x0 = screenRect.x;
    const float y0 = screenRect.y;
    const float x1 = screenRect.right();
    const float y1 = screenRect.bottom();

    dst[0] = EffectVertex{Vec2(x0, y0), Vec2(uvMin.x, uvMin.y)};
    dst[1] = EffectVertex{Vec2(x1, y0), Vec2(uvMax.x, uvMin.y)};
    dst[2] = EffectVertex{Vec2(x1, y1), Vec2(uvMax.x, uvMax.y)};
    dst[3] = EffectVertex{Vec2(x0, y0), Vec2(uvMin.x, uvMin.y)};
    dst[4] = EffectVertex{Vec2(x1, y1), Vec2(uvMax.x, uvMax.y)};
    dst[5] = EffectVertex{Vec2(x0, y1), Vec2(uvMin.x, uvMax.y)};
}
}

D3D12Backend::D3D12Backend(
    Context& context,
    ID3D12Device* device,
    DXGI_FORMAT rtvFormat,
    ID3D12CommandQueue* uploadQueue)
    : _context(context), _device(device), _uploadQueue(uploadQueue), _rtvFormat(rtvFormat) {
    _isInitialized = initializeResources();
}

D3D12Backend::~D3D12Backend() = default;

bool D3D12Backend::isValid() const {
    return _isInitialized;
}

void D3D12Backend::setBackdropTexture(TextureId textureId) {
    _backdropTexture = textureId;
}

TextureId D3D12Backend::createTextureRgba8(int width, int height, const uint8_t* pixels) {
    if (!_isInitialized || width <= 0 || height <= 0 || pixels == nullptr ||
        _uploadQueue == nullptr || _immAllocator == nullptr || _immCmdList == nullptr) {
        return kNoTexture;
    }

    if (FAILED(_immAllocator->Reset()) ||
        FAILED(_immCmdList->Reset(_immAllocator.Get(), nullptr))) {
        return kNoTexture;
    }

    GpuTexture tex;
    tex.srvIndex = allocateSrvSlot();
    if (tex.srvIndex == kInvalidDescriptorSlot) {
        return kNoTexture;
    }

    UploadBuffer staging;
    if (!recordTextureUpload(_immCmdList.Get(), tex, width, height, pixels, staging)) {
        freeSrvSlotImmediate(tex.srvIndex);
        return kNoTexture;
    }

    _immCmdList->Close();
    ID3D12CommandList* lists[] = {_immCmdList.Get()};
    _uploadQueue->ExecuteCommandLists(1, lists);

    _immFenceValue += 1;
    _uploadQueue->Signal(_immFence.Get(), _immFenceValue);
    if (_immFence->GetCompletedValue() < _immFenceValue) {
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (ev != nullptr) {
            if (SUCCEEDED(_immFence->SetEventOnCompletion(_immFenceValue, ev))) {
                WaitForSingleObject(ev, INFINITE);
            }
            CloseHandle(ev);
        }
    }

    const TextureId id = _nextTextureId++;
    _userTextures[id] = std::move(tex);
    return id;
}

TextureId D3D12Backend::registerExternalTexture(ID3D12Resource* resource, DXGI_FORMAT format) {
    if (!_isInitialized || resource == nullptr) {
        return kNoTexture;
    }

    const UINT srvSlot = allocateSrvSlot();
    if (srvSlot == kInvalidDescriptorSlot) {
        return kNoTexture;
    }

    const D3D12_RESOURCE_DESC resDesc = resource->GetDesc();
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Format = format != DXGI_FORMAT_UNKNOWN ? format : resDesc.Format;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    _device->CreateShaderResourceView(resource, &srvDesc, srvCpuHandle(srvSlot));

    GpuTexture tex;
    tex.resource = resource;
    tex.srvIndex = srvSlot;
    tex.width = static_cast<int>(resDesc.Width);
    tex.height = static_cast<int>(resDesc.Height);
    tex.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

    const TextureId id = _nextTextureId++;
    _userTextures[id] = std::move(tex);
    return id;
}

void D3D12Backend::destroyTexture(TextureId textureId) {
    const auto it = _userTextures.find(textureId);
    if (it != _userTextures.end()) {
        retireResource(it->second.resource);
        retireSrvSlot(it->second.srvIndex);
        _userTextures.erase(it);
    }
}

void D3D12Backend::render(ID3D12GraphicsCommandList* commandList) {
    const D3D12_CPU_DESCRIPTOR_HANDLE nullRtv{0};
    render(commandList, nullRtv);
}

void D3D12Backend::render(
    ID3D12GraphicsCommandList* commandList,
    D3D12_CPU_DESCRIPTOR_HANDLE currentRtvHandle) {
    if (!_isInitialized || commandList == nullptr) {
        return;
    }

    const Vec2 viewport = _context.viewportSize();
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    _frameSlot = (_frameSlot + 1) % kFramesInFlight;
    _retiredResources[_frameSlot].clear();
    for (UINT slot : _retiredSrvSlots[_frameSlot]) {
        freeSrvSlotImmediate(slot);
    }
    _retiredSrvSlots[_frameSlot].clear();

    if (!_whiteUploaded) {
        const uint8_t px[4] = {255, 255, 255, 255};
        if (recordTextureUpload(
                commandList,
                _whiteTexture,
                1,
                1,
                px,
                _whiteStagingBuffer)) {
            _whiteUploaded = true;
        }
    }

    const FontAtlas& atlas = _context.fontAtlas();
    if (atlas.revision() != _uploadedAtlasRevision || _fontAtlasTexture.resource == nullptr) {
        if (recordTextureUpload(
                commandList,
                _fontAtlasTexture,
                atlas.atlasWidth(),
                atlas.atlasHeight(),
                atlas.pixelsRgba8().data(),
                _atlasStagingBuffers[_frameSlot])) {
            _uploadedAtlasRevision = atlas.revision();
        }
    }

    const auto vertices = drawList.vertices();
    const auto indices = drawList.indices();
    if (!vertices.empty()) {
        if (!ensureUploadBuffer(_vertexBuffers[_frameSlot], vertices.size_bytes())) {
            return;
        }
        std::memcpy(_vertexBuffers[_frameSlot].mapped, vertices.data(), vertices.size_bytes());
    }
    if (!indices.empty()) {
        if (!ensureUploadBuffer(_indexBuffers[_frameSlot], indices.size_bytes())) {
            return;
        }
        std::memcpy(_indexBuffers[_frameSlot].mapped, indices.data(), indices.size_bytes());
    }

    size_t effectCount = 0;
    for (const DrawCommand& c : drawList.commands()) {
        if (c.kind != DrawCommandKind::Triangles) {
            effectCount += 1;
        }
    }
    ensureUploadBuffer(
        _effectQuadBuffers[_frameSlot],
        std::max<uint64_t>(4096, (effectCount * 4 + 8) * sizeof(EffectVertex) * 6));
    uint64_t quadOffset = 0;

    D3D12_VERTEX_BUFFER_VIEW vbView{};
    if (_vertexBuffers[_frameSlot].resource != nullptr) {
        vbView.BufferLocation = _vertexBuffers[_frameSlot].resource->GetGPUVirtualAddress();
        vbView.SizeInBytes = static_cast<UINT>(vertices.size_bytes());
        vbView.StrideInBytes = sizeof(DrawVertex);
    }

    D3D12_INDEX_BUFFER_VIEW ibView{};
    if (_indexBuffers[_frameSlot].resource != nullptr) {
        ibView.BufferLocation = _indexBuffers[_frameSlot].resource->GetGPUVirtualAddress();
        ibView.SizeInBytes = static_cast<UINT>(indices.size_bytes());
        ibView.Format = DXGI_FORMAT_R32_UINT;
    }

    ID3D12DescriptorHeap* heaps[] = {_srvHeap.Get()};
    commandList->SetDescriptorHeaps(1, heaps);

    const int viewportWidth = static_cast<int>(std::lround(viewport.x));
    const int viewportHeight = static_cast<int>(std::lround(viewport.y));
    const bool canSwitchRtv = currentRtvHandle.ptr != 0;

    struct ActiveLayer {
        size_t slot = 0;
        LayerEffectParams params;
        Rect clipRect;
    };
    std::vector<ActiveLayer> layerStack;
    std::fill(_layerInUse.begin(), _layerInUse.end(), false);

    auto activeRtvHandle = [&]() -> D3D12_CPU_DESCRIPTOR_HANDLE {
        if (layerStack.empty()) {
            return currentRtvHandle;
        }
        return rtvCpuHandle(_layerPool[layerStack.back().slot].rtvIndex);
    };
    auto activeUiPso = [&]() -> ID3D12PipelineState* {
        return layerStack.empty() ? _uiMainPso.Get() : _uiOffscreenPso.Get();
    };
    auto activeCompositePso = [&]() -> ID3D12PipelineState* {
        return layerStack.empty()
            ? _effectCompositeMainPso.Get()
            : _effectCompositeOffscreenPso.Get();
    };

    bindUiState(commandList, viewport, _uiMainPso.Get(), vbView, ibView);

    for (const DrawCommand& command : drawList.commands()) {
        if (command.kind == DrawCommandKind::PushLayer) {
            if (!canSwitchRtv) {
                continue;
            }
            const size_t slot = acquireLayerTarget(viewportWidth, viewportHeight);
            if (slot == kInvalidTargetSlot) {
                continue;
            }
            transitionResource(
                commandList,
                _layerPool[slot].color,
                D3D12_RESOURCE_STATE_RENDER_TARGET);

            const D3D12_CPU_DESCRIPTOR_HANDLE layerRtv = rtvCpuHandle(_layerPool[slot].rtvIndex);
            const FLOAT clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            commandList->OMSetRenderTargets(1, &layerRtv, FALSE, nullptr);
            commandList->ClearRenderTargetView(layerRtv, clearColor, 0, nullptr);

            layerStack.push_back(ActiveLayer{slot, command.effect, command.clipRect});
            bindUiState(commandList, viewport, _uiOffscreenPso.Get(), vbView, ibView);
            continue;
        }

        if (command.kind == DrawCommandKind::PopLayer) {
            if (!canSwitchRtv || layerStack.empty()) {
                continue;
            }
            const ActiveLayer finished = layerStack.back();
            layerStack.pop_back();
            const Rect fullViewport(0.0f, 0.0f, viewport.x, viewport.y);
            const Rect compositeBounds = finished.params.bounds.isEmpty()
                ? fullViewport
                : finished.params.bounds.intersect(fullViewport);

            transitionResource(
                commandList,
                _layerPool[finished.slot].color,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

            UINT compositeSrvIdx = _layerPool[finished.slot].color.srvIndex;
            if (finished.params.blurRadius > kMinBlurRadius && !compositeBounds.isEmpty()) {
                compositeSrvIdx = runTwoPassBlur(
                    commandList,
                    compositeSrvIdx,
                    compositeBounds,
                    finished.params.blurRadius,
                    viewportWidth,
                    viewportHeight,
                    _effectQuadBuffers[_frameSlot],
                    quadOffset);
            }

            const D3D12_CPU_DESCRIPTOR_HANDLE dstRtv = activeRtvHandle();
            commandList->OMSetRenderTargets(1, &dstRtv, FALSE, nullptr);
            const D3D12_VIEWPORT vp{0.0f, 0.0f, viewport.x, viewport.y, 0.0f, 1.0f};
            commandList->RSSetViewports(1, &vp);

            D3D12_RECT scissor{};
            if (!compositeBounds.isEmpty() &&
                computeD3D12Scissor(finished.clipRect, viewportWidth, viewportHeight, scissor) &&
                quadOffset + sizeof(EffectVertex) * 6 <= _effectQuadBuffers[_frameSlot].capacity) {
                commandList->RSSetScissorRects(1, &scissor);

                const float invW = 1.0f / viewport.x;
                const float invH = 1.0f / viewport.y;
                auto* dstVerts = reinterpret_cast<EffectVertex*>(
                    static_cast<uint8_t*>(_effectQuadBuffers[_frameSlot].mapped) + quadOffset);
                writeQuadVerts(
                    compositeBounds,
                    Vec2(compositeBounds.x * invW, compositeBounds.y * invH),
                    Vec2(compositeBounds.right() * invW, compositeBounds.bottom() * invH),
                    dstVerts);

                EffectRootConstants rc{};
                rc.viewportAndPad[0] = viewport.x;
                rc.viewportAndPad[1] = viewport.y;
                rc.modeAndStep[0] = 1.0f;
                rc.colorAdjust[0] = finished.params.brightness;
                rc.colorAdjust[1] = finished.params.grayscale;
                rc.colorAdjust[2] = finished.params.opacity;
                rc.colorAdjust[3] = 0.0f;

                commandList->SetPipelineState(activeCompositePso());
                commandList->SetGraphicsRootSignature(_effectRootSig.Get());
                commandList->SetGraphicsRoot32BitConstants(0, 20, &rc, 0);
                commandList->SetGraphicsRootDescriptorTable(1, srvGpuHandle(compositeSrvIdx));

                D3D12_VERTEX_BUFFER_VIEW qvb{};
                qvb.BufferLocation =
                    _effectQuadBuffers[_frameSlot].resource->GetGPUVirtualAddress() + quadOffset;
                qvb.SizeInBytes = sizeof(EffectVertex) * 6;
                qvb.StrideInBytes = sizeof(EffectVertex);
                commandList->IASetVertexBuffers(0, 1, &qvb);
                commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                commandList->DrawInstanced(6, 1, 0, 0);
                quadOffset += sizeof(EffectVertex) * 6;
            }

            _layerInUse[finished.slot] = false;
            commandList->OMSetRenderTargets(1, &dstRtv, FALSE, nullptr);
            bindUiState(commandList, viewport, activeUiPso(), vbView, ibView);
            continue;
        }

        if (command.kind == DrawCommandKind::BackdropBlur) {
            if (!canSwitchRtv) {
                continue;
            }
            UINT backdropSrvIndex = kInvalidDescriptorSlot;
            if (!layerStack.empty()) {
                OffscreenTarget& activeLayer = _layerPool[layerStack.back().slot];
                transitionResource(
                    commandList,
                    activeLayer.color,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                backdropSrvIndex = activeLayer.color.srvIndex;
            } else if (_backdropTexture != kNoTexture) {
                const auto it = _userTextures.find(_backdropTexture);
                if (it != _userTextures.end()) {
                    backdropSrvIndex = it->second.srvIndex;
                }
            }
            if (backdropSrvIndex == kInvalidDescriptorSlot) {
                continue;
            }

            const Rect& box = command.effect.bounds;
            const float pad = std::ceil(command.effect.blurRadius * kBlurHaloFactor);
            const Rect padded = Rect(
                box.x - pad,
                box.y - pad,
                box.width + pad * 2.0f,
                box.height + pad * 2.0f).intersect(Rect(0.0f, 0.0f, viewport.x, viewport.y));

            const UINT blurredIdx = runTwoPassBlur(
                commandList,
                backdropSrvIndex,
                padded,
                command.effect.blurRadius,
                viewportWidth,
                viewportHeight,
                _effectQuadBuffers[_frameSlot],
                quadOffset);

            if (!layerStack.empty()) {
                transitionResource(
                    commandList,
                    _layerPool[layerStack.back().slot].color,
                    D3D12_RESOURCE_STATE_RENDER_TARGET);
            }
            const D3D12_CPU_DESCRIPTOR_HANDLE dstRtv = activeRtvHandle();
            commandList->OMSetRenderTargets(1, &dstRtv, FALSE, nullptr);
            const D3D12_VIEWPORT vp{0.0f, 0.0f, viewport.x, viewport.y, 0.0f, 1.0f};
            commandList->RSSetViewports(1, &vp);

            D3D12_RECT scissor{};
            if (computeD3D12Scissor(command.clipRect, viewportWidth, viewportHeight, scissor) &&
                quadOffset + sizeof(EffectVertex) * 6 <= _effectQuadBuffers[_frameSlot].capacity) {
                commandList->RSSetScissorRects(1, &scissor);

                const float invW = 1.0f / viewport.x;
                const float invH = 1.0f / viewport.y;
                auto* dstVerts = reinterpret_cast<EffectVertex*>(
                    static_cast<uint8_t*>(_effectQuadBuffers[_frameSlot].mapped) + quadOffset);
                writeQuadVerts(
                    box,
                    Vec2(box.x * invW, box.y * invH),
                    Vec2(box.right() * invW, box.bottom() * invH),
                    dstVerts);

                EffectRootConstants rc{};
                rc.viewportAndPad[0] = viewport.x;
                rc.viewportAndPad[1] = viewport.y;
                rc.modeAndStep[0] = 1.0f;
                rc.colorAdjust[0] = 1.0f;
                rc.colorAdjust[1] = 0.0f;
                rc.colorAdjust[2] = 1.0f;
                rc.colorAdjust[3] = 1.0f;
                rc.maskBox[0] = box.x + box.width * 0.5f;
                rc.maskBox[1] = box.y + box.height * 0.5f;
                rc.maskBox[2] = box.width * 0.5f;
                rc.maskBox[3] = box.height * 0.5f;
                rc.maskRadii[0] = command.effect.radii.topLeft;
                rc.maskRadii[1] = command.effect.radii.topRight;
                rc.maskRadii[2] = command.effect.radii.bottomRight;
                rc.maskRadii[3] = command.effect.radii.bottomLeft;

                commandList->SetPipelineState(activeCompositePso());
                commandList->SetGraphicsRootSignature(_effectRootSig.Get());
                commandList->SetGraphicsRoot32BitConstants(0, 20, &rc, 0);
                commandList->SetGraphicsRootDescriptorTable(1, srvGpuHandle(blurredIdx));

                D3D12_VERTEX_BUFFER_VIEW qvb{};
                qvb.BufferLocation =
                    _effectQuadBuffers[_frameSlot].resource->GetGPUVirtualAddress() + quadOffset;
                qvb.SizeInBytes = sizeof(EffectVertex) * 6;
                qvb.StrideInBytes = sizeof(EffectVertex);
                commandList->IASetVertexBuffers(0, 1, &qvb);
                commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                commandList->DrawInstanced(6, 1, 0, 0);
                quadOffset += sizeof(EffectVertex) * 6;
            }

            bindUiState(commandList, viewport, activeUiPso(), vbView, ibView);
            continue;
        }

        if (command.indexCount == 0) {
            continue;
        }

        D3D12_RECT scissor{};
        if (!computeD3D12Scissor(command.clipRect, viewportWidth, viewportHeight, scissor)) {
            continue;
        }
        commandList->RSSetScissorRects(1, &scissor);

        UINT srvSlot = _whiteTexture.srvIndex;
        if (command.textureId == kFontAtlasTexture) {
            if (_fontAtlasTexture.resource != nullptr &&
                _fontAtlasTexture.srvIndex != kInvalidDescriptorSlot) {
                srvSlot = _fontAtlasTexture.srvIndex;
            }
        } else if (command.textureId != kNoTexture) {
            const auto it = _userTextures.find(command.textureId);
            if (it != _userTextures.end() && it->second.srvIndex != kInvalidDescriptorSlot) {
                srvSlot = it->second.srvIndex;
            }
        }

        commandList->SetGraphicsRootDescriptorTable(1, srvGpuHandle(srvSlot));
        commandList->DrawIndexedInstanced(
            command.indexCount,
            1,
            command.indexOffset,
            static_cast<INT>(command.vertexOffset),
            0);
    }
}

void D3D12Backend::bindUiState(
    ID3D12GraphicsCommandList* cmd,
    const Vec2& viewport,
    ID3D12PipelineState* pso,
    const D3D12_VERTEX_BUFFER_VIEW& vbView,
    const D3D12_INDEX_BUFFER_VIEW& ibView) {
    const D3D12_VIEWPORT vp{0.0f, 0.0f, viewport.x, viewport.y, 0.0f, 1.0f};
    cmd->RSSetViewports(1, &vp);
    cmd->SetPipelineState(pso);
    cmd->SetGraphicsRootSignature(_uiRootSig.Get());
    const float rootViewport[2] = {viewport.x, viewport.y};
    cmd->SetGraphicsRoot32BitConstants(0, 2, rootViewport, 0);
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (vbView.SizeInBytes > 0) {
        cmd->IASetVertexBuffers(0, 1, &vbView);
    }
    if (ibView.SizeInBytes > 0) {
        cmd->IASetIndexBuffer(&ibView);
    }
}

UINT D3D12Backend::allocateSrvSlot() {
    if (!_freeSrvSlots.empty()) {
        const UINT slot = _freeSrvSlots.back();
        _freeSrvSlots.pop_back();
        return slot;
    }
    if (_nextSrvSlot < kMaxSrvDescriptors) {
        return _nextSrvSlot++;
    }
    return kInvalidDescriptorSlot;
}

void D3D12Backend::freeSrvSlotImmediate(UINT index) {
    if (index > 1 && index < kMaxSrvDescriptors) {
        _freeSrvSlots.push_back(index);
    }
}

void D3D12Backend::retireResource(ComPtr<ID3D12Resource> resource) {
    if (resource != nullptr) {
        _retiredResources[_frameSlot].push_back(std::move(resource));
    }
}

void D3D12Backend::retireSrvSlot(UINT index) {
    if (index > 1 && index < kMaxSrvDescriptors) {
        _retiredSrvSlots[_frameSlot].push_back(index);
    }
}

D3D12_CPU_DESCRIPTOR_HANDLE D3D12Backend::srvCpuHandle(UINT index) const {
    D3D12_CPU_DESCRIPTOR_HANDLE h = _srvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(index) * _srvDescriptorSize;
    return h;
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Backend::srvGpuHandle(UINT index) const {
    D3D12_GPU_DESCRIPTOR_HANDLE h = _srvHeap->GetGPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<UINT64>(index) * _srvDescriptorSize;
    return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE D3D12Backend::rtvCpuHandle(UINT index) const {
    D3D12_CPU_DESCRIPTOR_HANDLE h = _rtvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(index) * _rtvDescriptorSize;
    return h;
}

bool D3D12Backend::ensureUploadBuffer(UploadBuffer& buf, uint64_t requiredBytes) {
    if (requiredBytes == 0) {
        return true;
    }
    if (buf.resource != nullptr && buf.capacity >= requiredBytes) {
        return true;
    }

    if (buf.resource != nullptr) {
        if (buf.mapped != nullptr) {
            buf.resource->Unmap(0, nullptr);
            buf.mapped = nullptr;
        }
        retireResource(std::move(buf.resource));
    }
    buf.resource.Reset();

    const uint64_t newCap = std::max<uint64_t>(requiredBytes * 2, 4096);
    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = newCap;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    if (FAILED(_device->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &desc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(buf.resource.GetAddressOf())))) {
        return false;
    }

    const D3D12_RANGE readRange{0, 0};
    if (FAILED(buf.resource->Map(0, &readRange, &buf.mapped))) {
        buf.resource.Reset();
        return false;
    }

    buf.capacity = newCap;
    return true;
}

void D3D12Backend::transitionResource(
    ID3D12GraphicsCommandList* cmd,
    GpuTexture& tex,
    D3D12_RESOURCE_STATES newState) {
    if (tex.resource == nullptr || tex.state == newState) {
        return;
    }
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = tex.resource.Get();
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = tex.state;
    barrier.Transition.StateAfter = newState;
    cmd->ResourceBarrier(1, &barrier);
    tex.state = newState;
}

bool D3D12Backend::recordTextureUpload(
    ID3D12GraphicsCommandList* cmd,
    GpuTexture& target,
    int width,
    int height,
    const uint8_t* pixels,
    UploadBuffer& staging) {
    if (target.srvIndex == kInvalidDescriptorSlot) {
        target.srvIndex = allocateSrvSlot();
        if (target.srvIndex == kInvalidDescriptorSlot) {
            return false;
        }
    }

    if (target.resource == nullptr || target.width != width || target.height != height) {
        if (target.resource != nullptr) {
            retireResource(std::move(target.resource));
            if (target.srvIndex > 1) {
                retireSrvSlot(target.srvIndex);
                target.srvIndex = allocateSrvSlot();
                if (target.srvIndex == kInvalidDescriptorSlot) {
                    return false;
                }
            }
        }
        target.resource.Reset();

        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

        D3D12_RESOURCE_DESC texDesc{};
        texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texDesc.Width = static_cast<UINT64>(width);
        texDesc.Height = static_cast<UINT>(height);
        texDesc.DepthOrArraySize = 1;
        texDesc.MipLevels = 1;
        texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texDesc.SampleDesc.Count = 1;

        if (FAILED(_device->CreateCommittedResource(
                &heapProps,
                D3D12_HEAP_FLAG_NONE,
                &texDesc,
                D3D12_RESOURCE_STATE_COPY_DEST,
                nullptr,
                IID_PPV_ARGS(target.resource.GetAddressOf())))) {
            return false;
        }
        target.width = width;
        target.height = height;
        target.state = D3D12_RESOURCE_STATE_COPY_DEST;

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MipLevels = 1;
        _device->CreateShaderResourceView(
            target.resource.Get(),
            &srvDesc,
            srvCpuHandle(target.srvIndex));
    } else {
        transitionResource(cmd, target, D3D12_RESOURCE_STATE_COPY_DEST);
    }

    const UINT srcRowBytes = static_cast<UINT>(width) * 4u;
    const UINT dstRowPitch = alignRowPitch(srcRowBytes);
    const uint64_t totalBytes = static_cast<uint64_t>(dstRowPitch) * static_cast<uint64_t>(height);
    if (!ensureUploadBuffer(staging, totalBytes)) {
        return false;
    }

    auto* dstBase = static_cast<uint8_t*>(staging.mapped);
    for (int y = 0; y < height; y++) {
        std::memcpy(
            dstBase + static_cast<size_t>(y) * dstRowPitch,
            pixels + static_cast<size_t>(y) * srcRowBytes,
            srcRowBytes);
    }

    D3D12_TEXTURE_COPY_LOCATION dstLoc{};
    dstLoc.pResource = target.resource.Get();
    dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dstLoc.SubresourceIndex = 0;

    D3D12_TEXTURE_COPY_LOCATION srcLoc{};
    srcLoc.pResource = staging.resource.Get();
    srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    srcLoc.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srcLoc.PlacedFootprint.Footprint.Width = static_cast<UINT>(width);
    srcLoc.PlacedFootprint.Footprint.Height = static_cast<UINT>(height);
    srcLoc.PlacedFootprint.Footprint.Depth = 1;
    srcLoc.PlacedFootprint.Footprint.RowPitch = dstRowPitch;

    cmd->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
    transitionResource(cmd, target, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    return true;
}

bool D3D12Backend::ensureOffscreenTarget(OffscreenTarget& target, int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (target.color.resource != nullptr &&
        target.color.width == width &&
        target.color.height == height) {
        return true;
    }

    if (target.color.resource != nullptr) {
        retireResource(std::move(target.color.resource));
        retireSrvSlot(target.color.srvIndex);
        target.color.srvIndex = kInvalidDescriptorSlot;
    }

    if (target.color.srvIndex == kInvalidDescriptorSlot) {
        target.color.srvIndex = allocateSrvSlot();
        if (target.color.srvIndex == kInvalidDescriptorSlot) {
            return false;
        }
    }
    if (target.rtvIndex == kInvalidDescriptorSlot) {
        if (_nextRtvSlot >= kMaxRtvDescriptors) {
            return false;
        }
        target.rtvIndex = _nextRtvSlot++;
    }

    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = static_cast<UINT64>(width);
    desc.Height = static_cast<UINT>(height);
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    D3D12_CLEAR_VALUE clearVal{};
    clearVal.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

    if (FAILED(_device->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            &clearVal,
            IID_PPV_ARGS(target.color.resource.GetAddressOf())))) {
        return false;
    }

    target.color.width = width;
    target.color.height = height;
    target.color.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    _device->CreateShaderResourceView(
        target.color.resource.Get(),
        &srvDesc,
        srvCpuHandle(target.color.srvIndex));
    _device->CreateRenderTargetView(
        target.color.resource.Get(),
        nullptr,
        rtvCpuHandle(target.rtvIndex));
    return true;
}

size_t D3D12Backend::acquireLayerTarget(int width, int height) {
    for (size_t i = 0; i < _layerPool.size(); i++) {
        if (!_layerInUse[i]) {
            if (!ensureOffscreenTarget(_layerPool[i], width, height)) {
                return kInvalidTargetSlot;
            }
            _layerInUse[i] = true;
            return i;
        }
    }
    OffscreenTarget created;
    if (!ensureOffscreenTarget(created, width, height)) {
        return kInvalidTargetSlot;
    }
    _layerPool.push_back(std::move(created));
    _layerInUse.push_back(true);
    return _layerPool.size() - 1;
}

UINT D3D12Backend::runTwoPassBlur(
    ID3D12GraphicsCommandList* cmd,
    UINT sourceSrvIndex,
    const Rect& region,
    float blurRadius,
    int viewportWidth,
    int viewportHeight,
    UploadBuffer& quadBuf,
    uint64_t& ioQuadOffset) {
    if (!ensureOffscreenTarget(_blurPing, viewportWidth, viewportHeight) ||
        !ensureOffscreenTarget(_blurPong, viewportWidth, viewportHeight)) {
        return sourceSrvIndex;
    }

    const float invW = 1.0f / static_cast<float>(viewportWidth);
    const float invH = 1.0f / static_cast<float>(viewportHeight);
    const Vec2 uvMin(region.x * invW, region.y * invH);
    const Vec2 uvMax(region.right() * invW, region.bottom() * invH);

    auto executePass = [&](OffscreenTarget& dst, UINT srcSrv, float stepX, float stepY) {
        if (ioQuadOffset + sizeof(EffectVertex) * 6 > quadBuf.capacity) {
            return;
        }
        transitionResource(cmd, dst.color, D3D12_RESOURCE_STATE_RENDER_TARGET);
        const D3D12_CPU_DESCRIPTOR_HANDLE dstRtv = rtvCpuHandle(dst.rtvIndex);
        const FLOAT clearZero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        cmd->OMSetRenderTargets(1, &dstRtv, FALSE, nullptr);
        cmd->ClearRenderTargetView(dstRtv, clearZero, 0, nullptr);

        const D3D12_VIEWPORT vp{
            0.0f,
            0.0f,
            static_cast<float>(viewportWidth),
            static_cast<float>(viewportHeight),
            0.0f,
            1.0f
        };
        cmd->RSSetViewports(1, &vp);

        D3D12_RECT scissor{};
        if (computeD3D12Scissor(region, viewportWidth, viewportHeight, scissor)) {
            cmd->RSSetScissorRects(1, &scissor);

            auto* dstVerts = reinterpret_cast<EffectVertex*>(
                static_cast<uint8_t*>(quadBuf.mapped) + ioQuadOffset);
            writeQuadVerts(region, uvMin, uvMax, dstVerts);

            EffectRootConstants rc{};
            rc.viewportAndPad[0] = static_cast<float>(viewportWidth);
            rc.viewportAndPad[1] = static_cast<float>(viewportHeight);
            rc.modeAndStep[0] = 0.0f;
            rc.modeAndStep[1] = stepX;
            rc.modeAndStep[2] = stepY;
            rc.modeAndStep[3] = blurRadius;

            cmd->SetPipelineState(_effectBlurPso.Get());
            cmd->SetGraphicsRootSignature(_effectRootSig.Get());
            cmd->SetGraphicsRoot32BitConstants(0, 20, &rc, 0);
            cmd->SetGraphicsRootDescriptorTable(1, srvGpuHandle(srcSrv));

            D3D12_VERTEX_BUFFER_VIEW qvb{};
            qvb.BufferLocation = quadBuf.resource->GetGPUVirtualAddress() + ioQuadOffset;
            qvb.SizeInBytes = sizeof(EffectVertex) * 6;
            qvb.StrideInBytes = sizeof(EffectVertex);
            cmd->IASetVertexBuffers(0, 1, &qvb);
            cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            cmd->DrawInstanced(6, 1, 0, 0);
            ioQuadOffset += sizeof(EffectVertex) * 6;
        }

        transitionResource(cmd, dst.color, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    };

    executePass(_blurPing, sourceSrvIndex, invW, 0.0f);
    executePass(_blurPong, _blurPing.color.srvIndex, 0.0f, invH);
    return _blurPong.color.srvIndex;
}

bool D3D12Backend::initializeResources() {
    if (_device == nullptr) {
        return false;
    }

    D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc{};
    srvHeapDesc.NumDescriptors = kMaxSrvDescriptors;
    srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(_device->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(_srvHeap.GetAddressOf())))) {
        return false;
    }
    _srvDescriptorSize = _device->GetDescriptorHandleIncrementSize(
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
    rtvHeapDesc.NumDescriptors = kMaxRtvDescriptors;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    if (FAILED(_device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(_rtvHeap.GetAddressOf())))) {
        return false;
    }
    _rtvDescriptorSize = _device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    _nextRtvSlot = 1;

    _whiteTexture.srvIndex = allocateSrvSlot();
    _fontAtlasTexture.srvIndex = allocateSrvSlot();

    auto buildRootSig = [&](UINT num32BitConstants, ComPtr<ID3D12RootSignature>& outSig) -> bool {
        D3D12_DESCRIPTOR_RANGE srvRange{};
        srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvRange.NumDescriptors = 1;
        srvRange.BaseShaderRegister = 0;

        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.ShaderRegister = 0;
        params[0].Constants.Num32BitValues = num32BitConstants;
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable.NumDescriptorRanges = 1;
        params[1].DescriptorTable.pDescriptorRanges = &srvRange;
        params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC sigDesc{};
        sigDesc.NumParameters = 2;
        sigDesc.pParameters = params;
        sigDesc.NumStaticSamplers = 1;
        sigDesc.pStaticSamplers = &sampler;
        sigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errorBlob;
        if (FAILED(D3D12SerializeRootSignature(
                &sigDesc,
                D3D_ROOT_SIGNATURE_VERSION_1,
                serialized.GetAddressOf(),
                errorBlob.GetAddressOf()))) {
            return false;
        }

        return SUCCEEDED(_device->CreateRootSignature(
            0,
            serialized->GetBufferPointer(),
            serialized->GetBufferSize(),
            IID_PPV_ARGS(outSig.GetAddressOf())));
    };

    if (!buildRootSig(2, _uiRootSig) || !buildRootSig(20, _effectRootSig)) {
        return false;
    }

    auto createUiPso = [&](DXGI_FORMAT format, ComPtr<ID3D12PipelineState>& outPso) -> bool {
        const D3D12_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, position)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, uv)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, primaryColor)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, secondaryColor)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, borderColor)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, localPosition)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, cornerRadii)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,
                static_cast<UINT>(offsetof(DrawVertex, borderWidth)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = _uiRootSig.Get();
        pso.VS = {shader::kD3D12UIVsDxbc, shader::kD3D12UIVsDxbcSize};
        pso.PS = {shader::kD3D12UIPsDxbc, shader::kD3D12UIPsDxbcSize};
        pso.InputLayout = {layout, 8};
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = format;
        pso.SampleDesc.Count = 1;
        pso.SampleMask = UINT_MAX;
        pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pso.RasterizerState.DepthClipEnable = TRUE;

        auto& rtBlend = pso.BlendState.RenderTarget[0];
        rtBlend.BlendEnable = TRUE;
        rtBlend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rtBlend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        return SUCCEEDED(_device->CreateGraphicsPipelineState(
            &pso,
            IID_PPV_ARGS(outPso.GetAddressOf())));
    };

    auto createEffectPso = [&](
        DXGI_FORMAT format,
        bool premulBlend,
        ComPtr<ID3D12PipelineState>& outPso) -> bool {
        const D3D12_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
                static_cast<UINT>(offsetof(EffectVertex, position)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0,
                static_cast<UINT>(offsetof(EffectVertex, uv)),
                D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = _effectRootSig.Get();
        pso.VS = {shader::kD3D12EffectVsDxbc, shader::kD3D12EffectVsDxbcSize};
        pso.PS = {shader::kD3D12EffectPsDxbc, shader::kD3D12EffectPsDxbcSize};
        pso.InputLayout = {layout, 2};
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = format;
        pso.SampleDesc.Count = 1;
        pso.SampleMask = UINT_MAX;
        pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pso.RasterizerState.DepthClipEnable = TRUE;

        auto& rtBlend = pso.BlendState.RenderTarget[0];
        rtBlend.BlendEnable = premulBlend ? TRUE : FALSE;
        rtBlend.SrcBlend = D3D12_BLEND_ONE;
        rtBlend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        return SUCCEEDED(_device->CreateGraphicsPipelineState(
            &pso,
            IID_PPV_ARGS(outPso.GetAddressOf())));
    };

    if (!createUiPso(_rtvFormat, _uiMainPso) ||
        !createUiPso(DXGI_FORMAT_R8G8B8A8_UNORM, _uiOffscreenPso) ||
        !createEffectPso(DXGI_FORMAT_R8G8B8A8_UNORM, false, _effectBlurPso) ||
        !createEffectPso(_rtvFormat, true, _effectCompositeMainPso) ||
        !createEffectPso(DXGI_FORMAT_R8G8B8A8_UNORM, true, _effectCompositeOffscreenPso)) {
        return false;
    }

    if (_uploadQueue != nullptr) {
        if (FAILED(_device->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                IID_PPV_ARGS(_immAllocator.GetAddressOf())))) {
            return false;
        }
        if (FAILED(_device->CreateCommandList(
                0,
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                _immAllocator.Get(),
                nullptr,
                IID_PPV_ARGS(_immCmdList.GetAddressOf())))) {
            return false;
        }
        _immCmdList->Close();
        if (FAILED(_device->CreateFence(
                0,
                D3D12_FENCE_FLAG_NONE,
                IID_PPV_ARGS(_immFence.GetAddressOf())))) {
            return false;
        }
    }

    return true;
}
}
