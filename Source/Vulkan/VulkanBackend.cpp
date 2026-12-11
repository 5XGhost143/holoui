#include "Vulkan/VulkanBackend.h"

#include "Shader/Vulkan/EffectFragSpv.h"
#include "Shader/Vulkan/EffectVertSpv.h"
#include "Shader/Vulkan/UIFragSpv.h"
#include "Shader/Vulkan/UIVertSpv.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace holo {
namespace {
constexpr float kMinBlurRadius = 0.01f;
constexpr float kBlurHaloFactor = 2.0f;
constexpr uint32_t kMaxDescriptorSets = 512;

struct EffectVertex {
    Vec2 position;
    Vec2 uv;
};

struct EffectPushData {
    float viewportAndPad[4];
    float modeAndStep[4];
    float colorAdjust[4];
    float maskBox[4];
    float maskRadii[4];
};

VkShaderModule createVkShaderModule(VkDevice device, const uint8_t* bytes, size_t byteSize) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = byteSize;
    info.pCode = reinterpret_cast<const uint32_t*>(bytes);

    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device, &info, nullptr, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

bool computeScissorRect(
    const Rect& clipRect,
    int viewportWidth,
    int viewportHeight,
    VkRect2D& outScissor) {
    const int left = std::max(0, static_cast<int>(std::floor(clipRect.x)));
    const int top = std::max(0, static_cast<int>(std::floor(clipRect.y)));
    const int right = std::min(viewportWidth, static_cast<int>(std::ceil(clipRect.right())));
    const int bottom = std::min(viewportHeight, static_cast<int>(std::ceil(clipRect.bottom())));
    if (right <= left || bottom <= top) {
        return false;
    }
    outScissor.offset = VkOffset2D{left, top};
    outScissor.extent = VkExtent2D{
        static_cast<uint32_t>(right - left),
        static_cast<uint32_t>(bottom - top)
    };
    return true;
}

void transitionImageLayout(
    VkCommandBuffer cmd,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkAccessFlags srcAccess,
    VkAccessFlags dstAccess,
    VkPipelineStageFlags srcStage,
    VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void writeQuadVertices(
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

VulkanBackend::VulkanBackend(
    Context& context,
    VkPhysicalDevice physicalDevice,
    VkDevice device,
    VkQueue graphicsQueue,
    uint32_t queueFamilyIndex,
    VkRenderPass renderPass,
    VkSampleCountFlagBits samples)
    : _context(context) {
    _info.physicalDevice = physicalDevice;
    _info.device = device;
    _info.graphicsQueue = graphicsQueue;
    _info.queueFamilyIndex = queueFamilyIndex;
    _info.renderPass = renderPass;
    _info.samples = samples;
    _isInitialized = initializeResources();
}

VulkanBackend::VulkanBackend(Context& context, const VulkanBackendInfo& info)
    : _context(context), _info(info) {
    _isInitialized = initializeResources();
}

VulkanBackend::~VulkanBackend() {
    releaseResources();
}

bool VulkanBackend::isValid() const {
    return _isInitialized;
}

void VulkanBackend::setBackdropTexture(TextureId textureId) {
    _backdropTextureId = textureId;
}

TextureId VulkanBackend::createTextureRgba8(int width, int height, const uint8_t* pixels) {
    if (!_isInitialized || width <= 0 || height <= 0 || pixels == nullptr ||
        _info.graphicsQueue == VK_NULL_HANDLE) {
        return kNoTexture;
    }

    struct UploadPayload {
        VulkanBackend* self;
        TextureResource* tex;
        int w;
        int h;
        const uint8_t* data;
        BufferResource staging;
        bool ok;
    };

    TextureResource tex;
    UploadPayload payload{this, &tex, width, height, pixels, BufferResource{}, false};

    const bool ran = executeImmediateCommands(
        [](VkCommandBuffer cmd, void* ptr) {
            auto* p = static_cast<UploadPayload*>(ptr);
            p->ok = p->self->uploadTexturePixels(cmd, *p->tex, p->w, p->h, p->data, p->staging, false);
        },
        &payload);

    destroyBuffer(payload.staging);
    if (!ran || !payload.ok) {
        destroyTextureResource(tex);
        return kNoTexture;
    }

    const TextureId assigned = _nextTextureId++;
    _userTextures[assigned] = tex;
    return assigned;
}

TextureId VulkanBackend::registerExternalTexture(VkImageView imageView, VkSampler sampler) {
    if (!_isInitialized || imageView == VK_NULL_HANDLE) {
        return kNoTexture;
    }

    VkDescriptorSet desc = allocateTextureDescriptor(
        imageView,
        sampler != VK_NULL_HANDLE ? sampler : _linearSampler);
    if (desc == VK_NULL_HANDLE) {
        return kNoTexture;
    }

    TextureResource external;
    external.view = imageView;
    external.descriptorSet = desc;
    external.ownsImage = false;

    const TextureId assigned = _nextTextureId++;
    _userTextures[assigned] = external;
    return assigned;
}

void VulkanBackend::destroyTexture(TextureId textureId) {
    if (!_isInitialized || textureId == kNoTexture) {
        return;
    }
    const auto it = _userTextures.find(textureId);
    if (it != _userTextures.end()) {
        retireTextureResource(it->second);
        _userTextures.erase(it);
    }
}

void VulkanBackend::flushRetiredSlot(size_t slot) {
    for (VkFramebuffer fb : _retiredFramebuffers[slot]) {
        if (fb != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(_info.device, fb, nullptr);
        }
    }
    _retiredFramebuffers[slot].clear();

    for (TextureResource& tex : _retiredTextures[slot]) {
        destroyTextureResource(tex);
    }
    _retiredTextures[slot].clear();

    for (BufferResource& buf : _retiredBuffers[slot]) {
        destroyBuffer(buf);
    }
    _retiredBuffers[slot].clear();
}

void VulkanBackend::prepareFrame(VkCommandBuffer transferAndOffscreenCmd) {
    if (!_isInitialized || transferAndOffscreenCmd == VK_NULL_HANDLE) {
        return;
    }

    const Vec2 viewport = _context.viewportSize();
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    _frameSlot = (_frameSlot + 1) % kFramesInFlight;
    flushRetiredSlot(_frameSlot);

    const auto vertices = drawList.vertices();
    const auto indices = drawList.indices();

    if (!vertices.empty()) {
        if (ensureBufferCapacity(
                _vertexBuffers[_frameSlot],
                vertices.size_bytes(),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) {
            std::memcpy(_vertexBuffers[_frameSlot].mapped, vertices.data(), vertices.size_bytes());
        }
    }
    if (!indices.empty()) {
        if (ensureBufferCapacity(
                _indexBuffers[_frameSlot],
                indices.size_bytes(),
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) {
            std::memcpy(_indexBuffers[_frameSlot].mapped, indices.data(), indices.size_bytes());
        }
    }

    if (_whiteTexture.image == VK_NULL_HANDLE) {
        const uint8_t px[4] = {255, 255, 255, 255};
        uploadTexturePixels(
            transferAndOffscreenCmd,
            _whiteTexture,
            1,
            1,
            px,
            _whiteStagingBuffer);
    }
    syncFontAtlas(transferAndOffscreenCmd, _stagingBuffers[_frameSlot]);
    recordOffscreenPasses(transferAndOffscreenCmd);
    _preparedFrameIndex = _context.frameIndex();
}

void VulkanBackend::render(VkCommandBuffer commandBuffer) {
    if (!_isInitialized || commandBuffer == VK_NULL_HANDLE) {
        return;
    }

    const Vec2 viewport = _context.viewportSize();
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    if (_preparedFrameIndex != _context.frameIndex()) {
        if (_info.graphicsQueue != VK_NULL_HANDLE) {
            executeImmediateCommands(
                [](VkCommandBuffer cmd, void* ptr) {
                    static_cast<VulkanBackend*>(ptr)->prepareFrame(cmd);
                },
                this);
        }
    }

    const int viewportWidth = static_cast<int>(std::lround(viewport.x));
    const int viewportHeight = static_cast<int>(std::lround(viewport.y));

    VkViewport vkViewport{};
    vkViewport.x = 0.0f;
    vkViewport.y = 0.0f;
    vkViewport.width = viewport.x;
    vkViewport.height = viewport.y;
    vkViewport.minDepth = 0.0f;
    vkViewport.maxDepth = 1.0f;
    vkCmdSetViewport(commandBuffer, 0, 1, &vkViewport);

    auto bindUiMainPipeline = [&]() {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, _uiPipeline);
        const float pushViewport[2] = {viewport.x, viewport.y};
        vkCmdPushConstants(
            commandBuffer,
            _uiPipelineLayout,
            VK_SHADER_STAGE_VERTEX_BIT,
            0,
            sizeof(pushViewport),
            pushViewport);
        if (_vertexBuffers[_frameSlot].buffer != VK_NULL_HANDLE) {
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commandBuffer, 0, 1, &_vertexBuffers[_frameSlot].buffer, &offset);
        }
        if (_indexBuffers[_frameSlot].buffer != VK_NULL_HANDLE) {
            vkCmdBindIndexBuffer(
                commandBuffer,
                _indexBuffers[_frameSlot].buffer,
                0,
                VK_INDEX_TYPE_UINT32);
        }
    };

    bindUiMainPipeline();

    BufferResource& quadBuf = _effectQuadBuffers[_frameSlot];
    VkDeviceSize mainQuadOffset = quadBuf.capacity / 2;

    int layerDepth = 0;
    size_t popCursor = 0;
    size_t backdropCursor = 0;

    for (const DrawCommand& command : drawList.commands()) {
        if (command.kind == DrawCommandKind::PushLayer) {
            layerDepth += 1;
            continue;
        }

        if (command.kind == DrawCommandKind::PopLayer) {
            if (layerDepth > 0) {
                layerDepth -= 1;
            }
            const size_t popIdx = popCursor++;
            if (layerDepth > 0 || popIdx >= _preparedPopLayers.size()) {
                continue;
            }

            const PreparedPopLayer& prepared = _preparedPopLayers[popIdx];
            if (prepared.descriptor == VK_NULL_HANDLE) {
                continue;
            }

            const Rect fullViewport(0.0f, 0.0f, viewport.x, viewport.y);
            const Rect compositeBounds = prepared.params.bounds.isEmpty()
                ? fullViewport
                : prepared.params.bounds.intersect(fullViewport);

            VkRect2D scissor{};
            if (!compositeBounds.isEmpty() &&
                computeScissorRect(command.clipRect, viewportWidth, viewportHeight, scissor) &&
                mainQuadOffset + sizeof(EffectVertex) * 6 <= quadBuf.capacity) {
                vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

                const float invW = 1.0f / viewport.x;
                const float invH = 1.0f / viewport.y;
                auto* dstVerts = reinterpret_cast<EffectVertex*>(
                    static_cast<uint8_t*>(quadBuf.mapped) + mainQuadOffset);
                writeQuadVertices(
                    compositeBounds,
                    Vec2(compositeBounds.x * invW, compositeBounds.y * invH),
                    Vec2(compositeBounds.right() * invW, compositeBounds.bottom() * invH),
                    dstVerts);

                EffectPushData push{};
                push.viewportAndPad[0] = viewport.x;
                push.viewportAndPad[1] = viewport.y;
                push.modeAndStep[0] = 1.0f;
                push.colorAdjust[0] = prepared.params.brightness;
                push.colorAdjust[1] = prepared.params.grayscale;
                push.colorAdjust[2] = prepared.params.opacity;
                push.colorAdjust[3] = 0.0f;

                vkCmdBindPipeline(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    _effectCompositeMainPipeline);
                vkCmdPushConstants(
                    commandBuffer,
                    _effectPipelineLayout,
                    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                    0,
                    sizeof(EffectPushData),
                    &push);
                vkCmdBindDescriptorSets(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    _effectPipelineLayout,
                    0,
                    1,
                    &prepared.descriptor,
                    0,
                    nullptr);
                vkCmdBindVertexBuffers(commandBuffer, 0, 1, &quadBuf.buffer, &mainQuadOffset);
                vkCmdDraw(commandBuffer, 6, 1, 0, 0);
                mainQuadOffset += sizeof(EffectVertex) * 6;
                bindUiMainPipeline();
            }
            continue;
        }

        if (command.kind == DrawCommandKind::BackdropBlur) {
            const size_t bdIdx = backdropCursor++;
            if (layerDepth > 0 || bdIdx >= _preparedBackdropDescriptors.size()) {
                continue;
            }
            VkDescriptorSet blurredDesc = _preparedBackdropDescriptors[bdIdx];
            if (blurredDesc == VK_NULL_HANDLE) {
                continue;
            }

            const Rect& box = command.effect.bounds;
            VkRect2D scissor{};
            if (computeScissorRect(command.clipRect, viewportWidth, viewportHeight, scissor) &&
                mainQuadOffset + sizeof(EffectVertex) * 6 <= quadBuf.capacity) {
                vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

                const float invW = 1.0f / viewport.x;
                const float invH = 1.0f / viewport.y;
                auto* dstVerts = reinterpret_cast<EffectVertex*>(
                    static_cast<uint8_t*>(quadBuf.mapped) + mainQuadOffset);
                writeQuadVertices(
                    box,
                    Vec2(box.x * invW, box.y * invH),
                    Vec2(box.right() * invW, box.bottom() * invH),
                    dstVerts);

                EffectPushData push{};
                push.viewportAndPad[0] = viewport.x;
                push.viewportAndPad[1] = viewport.y;
                push.modeAndStep[0] = 1.0f;
                push.colorAdjust[0] = 1.0f;
                push.colorAdjust[1] = 0.0f;
                push.colorAdjust[2] = 1.0f;
                push.colorAdjust[3] = 1.0f;
                push.maskBox[0] = box.x + box.width * 0.5f;
                push.maskBox[1] = box.y + box.height * 0.5f;
                push.maskBox[2] = box.width * 0.5f;
                push.maskBox[3] = box.height * 0.5f;
                push.maskRadii[0] = command.effect.radii.topLeft;
                push.maskRadii[1] = command.effect.radii.topRight;
                push.maskRadii[2] = command.effect.radii.bottomRight;
                push.maskRadii[3] = command.effect.radii.bottomLeft;

                vkCmdBindPipeline(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    _effectCompositeMainPipeline);
                vkCmdPushConstants(
                    commandBuffer,
                    _effectPipelineLayout,
                    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                    0,
                    sizeof(EffectPushData),
                    &push);
                vkCmdBindDescriptorSets(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    _effectPipelineLayout,
                    0,
                    1,
                    &blurredDesc,
                    0,
                    nullptr);
                vkCmdBindVertexBuffers(commandBuffer, 0, 1, &quadBuf.buffer, &mainQuadOffset);
                vkCmdDraw(commandBuffer, 6, 1, 0, 0);
                mainQuadOffset += sizeof(EffectVertex) * 6;
                bindUiMainPipeline();
            }
            continue;
        }

        if (layerDepth > 0 || command.indexCount == 0) {
            continue;
        }

        recordDrawBatch(
            commandBuffer,
            command,
            viewportWidth,
            viewportHeight,
            _vertexBuffers[_frameSlot].buffer,
            _indexBuffers[_frameSlot].buffer);
    }
}

void VulkanBackend::recordDrawBatch(
    VkCommandBuffer cmd,
    const DrawCommand& command,
    int viewportWidth,
    int viewportHeight,
    VkBuffer vertexBuffer,
    VkBuffer indexBuffer) {
    if (vertexBuffer == VK_NULL_HANDLE || indexBuffer == VK_NULL_HANDLE) {
        return;
    }

    VkRect2D scissor{};
    if (!computeScissorRect(command.clipRect, viewportWidth, viewportHeight, scissor)) {
        return;
    }
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    VkDescriptorSet descriptor = _whiteTexture.descriptorSet;
    if (command.textureId == kFontAtlasTexture) {
        if (_fontAtlasTexture.descriptorSet != VK_NULL_HANDLE) {
            descriptor = _fontAtlasTexture.descriptorSet;
        }
    } else if (command.textureId != kNoTexture) {
        const auto it = _userTextures.find(command.textureId);
        if (it != _userTextures.end() && it->second.descriptorSet != VK_NULL_HANDLE) {
            descriptor = it->second.descriptorSet;
        }
    }

    vkCmdBindDescriptorSets(
        cmd,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        _uiPipelineLayout,
        0,
        1,
        &descriptor,
        0,
        nullptr);

    vkCmdDrawIndexed(
        cmd,
        command.indexCount,
        1,
        command.indexOffset,
        static_cast<int32_t>(command.vertexOffset),
        0);
}

void VulkanBackend::recordOffscreenPasses(VkCommandBuffer cmd) {
    _preparedPopLayers.clear();
    _preparedBackdropDescriptors.clear();
    _blurOutputCursor = 0;

    const DrawList& drawList = _context.drawList();
    size_t effectOpCount = 0;
    for (const DrawCommand& command : drawList.commands()) {
        if (command.kind != DrawCommandKind::Triangles) {
            effectOpCount += 1;
        }
    }

    const VkDeviceSize quadBytesNeeded =
        std::max<VkDeviceSize>(4096, (effectOpCount * 6 + 16) * sizeof(EffectVertex) * 6);
    ensureBufferCapacity(
        _effectQuadBuffers[_frameSlot],
        quadBytesNeeded,
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);

    if (effectOpCount == 0) {
        return;
    }

    const Vec2 viewport = _context.viewportSize();
    const int viewportWidth = static_cast<int>(std::lround(viewport.x));
    const int viewportHeight = static_cast<int>(std::lround(viewport.y));

    std::fill(_layerInUse.begin(), _layerInUse.end(), false);

    struct OpenLayer {
        size_t slot = kInvalidSlot;
        LayerEffectParams params;
    };
    std::vector<OpenLayer> stack;

    bool passOpen = false;
    size_t activePassSlot = kInvalidSlot;

    auto bindOffscreenUiState = [&]() {
        VkViewport vp{0.0f, 0.0f, viewport.x, viewport.y, 0.0f, 1.0f};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _offscreenUiPipeline);
        const float pushVp[2] = {viewport.x, viewport.y};
        vkCmdPushConstants(
            cmd,
            _uiPipelineLayout,
            VK_SHADER_STAGE_VERTEX_BIT,
            0,
            sizeof(pushVp),
            pushVp);
        if (_vertexBuffers[_frameSlot].buffer != VK_NULL_HANDLE) {
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &_vertexBuffers[_frameSlot].buffer, &offset);
        }
        if (_indexBuffers[_frameSlot].buffer != VK_NULL_HANDLE) {
            vkCmdBindIndexBuffer(cmd, _indexBuffers[_frameSlot].buffer, 0, VK_INDEX_TYPE_UINT32);
        }
    };

    auto beginLayerPass = [&](size_t slot, bool clearTarget) {
        if (slot == kInvalidSlot || _layerPool[slot].framebuffer == VK_NULL_HANDLE) {
            return;
        }
        if (passOpen && activePassSlot == slot && !clearTarget) {
            return;
        }
        if (passOpen) {
            vkCmdEndRenderPass(cmd);
            passOpen = false;
        }

        VkRenderPassBeginInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpInfo.renderPass = clearTarget ? _offscreenRenderPass : _offscreenLoadRenderPass;
        rpInfo.framebuffer = _layerPool[slot].framebuffer;
        rpInfo.renderArea.offset = VkOffset2D{0, 0};
        rpInfo.renderArea.extent = VkExtent2D{
            static_cast<uint32_t>(viewportWidth),
            static_cast<uint32_t>(viewportHeight)
        };
        VkClearValue clearVal{};
        rpInfo.clearValueCount = clearTarget ? 1u : 0u;
        rpInfo.pClearValues = clearTarget ? &clearVal : nullptr;

        vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);
        passOpen = true;
        activePassSlot = slot;
        bindOffscreenUiState();
    };

    BufferResource& quadBuf = _effectQuadBuffers[_frameSlot];
    VkDeviceSize quadOffset = 0;

    for (size_t cmdIdx = 0; cmdIdx < drawList.commands().size(); cmdIdx++) {
        const DrawCommand& command = drawList.commands()[cmdIdx];

        if (command.kind == DrawCommandKind::PushLayer) {
            if (passOpen) {
                vkCmdEndRenderPass(cmd);
                passOpen = false;
            }
            const size_t slot = acquireLayerTarget(viewportWidth, viewportHeight);
            stack.push_back(OpenLayer{slot, command.effect});
            if (slot != kInvalidSlot) {
                beginLayerPass(slot, true);
            }
            continue;
        }

        if (command.kind == DrawCommandKind::PopLayer) {
            if (passOpen) {
                vkCmdEndRenderPass(cmd);
                passOpen = false;
            }
            if (stack.empty()) {
                _preparedPopLayers.push_back(PreparedPopLayer{});
                continue;
            }

            const OpenLayer finished = stack.back();
            stack.pop_back();
            if (finished.slot == kInvalidSlot) {
                _preparedPopLayers.push_back(PreparedPopLayer{});
                continue;
            }

            const Rect fullViewport(0.0f, 0.0f, viewport.x, viewport.y);
            const Rect compositeBounds = finished.params.bounds.isEmpty()
                ? fullViewport
                : finished.params.bounds.intersect(fullViewport);

            VkDescriptorSet resultDesc = _layerPool[finished.slot].color.descriptorSet;
            const bool didBlur = finished.params.blurRadius > kMinBlurRadius && !compositeBounds.isEmpty();
            if (didBlur) {
                resultDesc = recordTwoPassBlur(
                    cmd,
                    resultDesc,
                    compositeBounds,
                    finished.params.blurRadius,
                    viewportWidth,
                    viewportHeight,
                    quadBuf,
                    quadOffset);
            }

            if (!stack.empty()) {
                const size_t parentSlot = stack.back().slot;
                if (parentSlot != kInvalidSlot && resultDesc != VK_NULL_HANDLE &&
                    !compositeBounds.isEmpty()) {
                    beginLayerPass(parentSlot, false);
                    VkRect2D scissor{};
                    if (passOpen &&
                        computeScissorRect(command.clipRect, viewportWidth, viewportHeight, scissor) &&
                        quadOffset + sizeof(EffectVertex) * 6 <= quadBuf.capacity / 2) {
                        vkCmdSetScissor(cmd, 0, 1, &scissor);

                        const float invW = 1.0f / viewport.x;
                        const float invH = 1.0f / viewport.y;
                        auto* dstVerts = reinterpret_cast<EffectVertex*>(
                            static_cast<uint8_t*>(quadBuf.mapped) + quadOffset);
                        writeQuadVertices(
                            compositeBounds,
                            Vec2(compositeBounds.x * invW, compositeBounds.y * invH),
                            Vec2(compositeBounds.right() * invW, compositeBounds.bottom() * invH),
                            dstVerts);

                        EffectPushData push{};
                        push.viewportAndPad[0] = viewport.x;
                        push.viewportAndPad[1] = viewport.y;
                        push.modeAndStep[0] = 1.0f;
                        push.colorAdjust[0] = finished.params.brightness;
                        push.colorAdjust[1] = finished.params.grayscale;
                        push.colorAdjust[2] = finished.params.opacity;
                        push.colorAdjust[3] = 0.0f;

                        vkCmdBindPipeline(
                            cmd,
                            VK_PIPELINE_BIND_POINT_GRAPHICS,
                            _effectCompositeOffscreenPipeline);
                        vkCmdPushConstants(
                            cmd,
                            _effectPipelineLayout,
                            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                            0,
                            sizeof(EffectPushData),
                            &push);
                        vkCmdBindDescriptorSets(
                            cmd,
                            VK_PIPELINE_BIND_POINT_GRAPHICS,
                            _effectPipelineLayout,
                            0,
                            1,
                            &resultDesc,
                            0,
                            nullptr);
                        vkCmdBindVertexBuffers(cmd, 0, 1, &quadBuf.buffer, &quadOffset);
                        vkCmdDraw(cmd, 6, 1, 0, 0);
                        quadOffset += sizeof(EffectVertex) * 6;
                        bindOffscreenUiState();
                    }
                }
                _layerInUse[finished.slot] = false;
                _preparedPopLayers.push_back(PreparedPopLayer{});
            } else {
                if (didBlur) {
                    _layerInUse[finished.slot] = false;
                }
                _preparedPopLayers.push_back(PreparedPopLayer{resultDesc, finished.params});
            }
            continue;
        }

        if (command.kind == DrawCommandKind::BackdropBlur) {
            if (passOpen) {
                vkCmdEndRenderPass(cmd);
                passOpen = false;
            }
            VkDescriptorSet backdropSource = VK_NULL_HANDLE;
            if (!stack.empty() && stack.back().slot != kInvalidSlot) {
                backdropSource = _layerPool[stack.back().slot].color.descriptorSet;
            } else if (_backdropTextureId != kNoTexture) {
                const auto it = _userTextures.find(_backdropTextureId);
                if (it != _userTextures.end()) {
                    backdropSource = it->second.descriptorSet;
                }
            }
            if (backdropSource == VK_NULL_HANDLE) {
                _preparedBackdropDescriptors.push_back(VK_NULL_HANDLE);
                continue;
            }

            const Rect& box = command.effect.bounds;
            const float pad = std::ceil(command.effect.blurRadius * kBlurHaloFactor);
            const Rect padded = Rect(
                box.x - pad,
                box.y - pad,
                box.width + pad * 2.0f,
                box.height + pad * 2.0f).intersect(
                    Rect(0.0f, 0.0f, viewport.x, viewport.y));

            VkDescriptorSet blurred = recordTwoPassBlur(
                cmd,
                backdropSource,
                padded,
                command.effect.blurRadius,
                viewportWidth,
                viewportHeight,
                quadBuf,
                quadOffset);

            if (!stack.empty()) {
                const size_t parentSlot = stack.back().slot;
                if (parentSlot != kInvalidSlot && blurred != VK_NULL_HANDLE) {
                    beginLayerPass(parentSlot, false);
                    VkRect2D scissor{};
                    if (passOpen &&
                        computeScissorRect(command.clipRect, viewportWidth, viewportHeight, scissor) &&
                        quadOffset + sizeof(EffectVertex) * 6 <= quadBuf.capacity / 2) {
                        vkCmdSetScissor(cmd, 0, 1, &scissor);

                        const float invW = 1.0f / viewport.x;
                        const float invH = 1.0f / viewport.y;
                        auto* dstVerts = reinterpret_cast<EffectVertex*>(
                            static_cast<uint8_t*>(quadBuf.mapped) + quadOffset);
                        writeQuadVertices(
                            box,
                            Vec2(box.x * invW, box.y * invH),
                            Vec2(box.right() * invW, box.bottom() * invH),
                            dstVerts);

                        EffectPushData push{};
                        push.viewportAndPad[0] = viewport.x;
                        push.viewportAndPad[1] = viewport.y;
                        push.modeAndStep[0] = 1.0f;
                        push.colorAdjust[0] = 1.0f;
                        push.colorAdjust[1] = 0.0f;
                        push.colorAdjust[2] = 1.0f;
                        push.colorAdjust[3] = 1.0f;
                        push.maskBox[0] = box.x + box.width * 0.5f;
                        push.maskBox[1] = box.y + box.height * 0.5f;
                        push.maskBox[2] = box.width * 0.5f;
                        push.maskBox[3] = box.height * 0.5f;
                        push.maskRadii[0] = command.effect.radii.topLeft;
                        push.maskRadii[1] = command.effect.radii.topRight;
                        push.maskRadii[2] = command.effect.radii.bottomRight;
                        push.maskRadii[3] = command.effect.radii.bottomLeft;

                        vkCmdBindPipeline(
                            cmd,
                            VK_PIPELINE_BIND_POINT_GRAPHICS,
                            _effectCompositeOffscreenPipeline);
                        vkCmdPushConstants(
                            cmd,
                            _effectPipelineLayout,
                            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                            0,
                            sizeof(EffectPushData),
                            &push);
                        vkCmdBindDescriptorSets(
                            cmd,
                            VK_PIPELINE_BIND_POINT_GRAPHICS,
                            _effectPipelineLayout,
                            0,
                            1,
                            &blurred,
                            0,
                            nullptr);
                        vkCmdBindVertexBuffers(cmd, 0, 1, &quadBuf.buffer, &quadOffset);
                        vkCmdDraw(cmd, 6, 1, 0, 0);
                        quadOffset += sizeof(EffectVertex) * 6;
                        bindOffscreenUiState();
                    }
                }
                _preparedBackdropDescriptors.push_back(VK_NULL_HANDLE);
            } else {
                _preparedBackdropDescriptors.push_back(blurred);
            }
            continue;
        }

        if (!stack.empty() && stack.back().slot != kInvalidSlot && command.indexCount > 0) {
            if (!passOpen) {
                beginLayerPass(stack.back().slot, false);
            }
            if (passOpen) {
                recordDrawBatch(
                    cmd,
                    command,
                    viewportWidth,
                    viewportHeight,
                    _vertexBuffers[_frameSlot].buffer,
                    _indexBuffers[_frameSlot].buffer);
            }
        }
    }

    if (passOpen) {
        vkCmdEndRenderPass(cmd);
    }
}

VulkanBackend::OffscreenTarget* VulkanBackend::acquireBlurOutputTarget(int width, int height) {
    if (_blurOutputCursor >= _blurOutputs.size()) {
        _blurOutputs.emplace_back();
    }
    OffscreenTarget& target = _blurOutputs[_blurOutputCursor];
    if (!ensureOffscreenTarget(target, width, height)) {
        return nullptr;
    }
    _blurOutputCursor += 1;
    return &target;
}

VkDescriptorSet VulkanBackend::recordTwoPassBlur(
    VkCommandBuffer cmd,
    VkDescriptorSet sourceDesc,
    const Rect& region,
    float blurRadius,
    int viewportWidth,
    int viewportHeight,
    BufferResource& quadVerts,
    VkDeviceSize& ioQuadByteOffset) {
    if (!ensureOffscreenTarget(_blurPing, viewportWidth, viewportHeight)) {
        return sourceDesc;
    }
    OffscreenTarget* blurOut = acquireBlurOutputTarget(viewportWidth, viewportHeight);
    if (blurOut == nullptr) {
        return sourceDesc;
    }

    const float invW = 1.0f / static_cast<float>(viewportWidth);
    const float invH = 1.0f / static_cast<float>(viewportHeight);
    const Vec2 uvMin(region.x * invW, region.y * invH);
    const Vec2 uvMax(region.right() * invW, region.bottom() * invH);

    auto runPass = [&](const OffscreenTarget& dst, VkDescriptorSet src, float stepX, float stepY) {
        if (ioQuadByteOffset + sizeof(EffectVertex) * 6 > quadVerts.capacity / 2) {
            return;
        }
        VkRenderPassBeginInfo rp{};
        rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rp.renderPass = _offscreenRenderPass;
        rp.framebuffer = dst.framebuffer;
        rp.renderArea.extent = VkExtent2D{
            static_cast<uint32_t>(viewportWidth),
            static_cast<uint32_t>(viewportHeight)
        };
        VkClearValue clearVal{};
        rp.clearValueCount = 1;
        rp.pClearValues = &clearVal;

        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport vp{
            0.0f,
            0.0f,
            static_cast<float>(viewportWidth),
            static_cast<float>(viewportHeight),
            0.0f,
            1.0f
        };
        vkCmdSetViewport(cmd, 0, 1, &vp);

        VkRect2D scissor{};
        if (computeScissorRect(region, viewportWidth, viewportHeight, scissor)) {
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            auto* dstVerts = reinterpret_cast<EffectVertex*>(
                static_cast<uint8_t*>(quadVerts.mapped) + ioQuadByteOffset);
            writeQuadVertices(region, uvMin, uvMax, dstVerts);

            EffectPushData push{};
            push.viewportAndPad[0] = static_cast<float>(viewportWidth);
            push.viewportAndPad[1] = static_cast<float>(viewportHeight);
            push.modeAndStep[0] = 0.0f;
            push.modeAndStep[1] = stepX;
            push.modeAndStep[2] = stepY;
            push.modeAndStep[3] = blurRadius;

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _effectBlurPipeline);
            vkCmdPushConstants(
                cmd,
                _effectPipelineLayout,
                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                0,
                sizeof(EffectPushData),
                &push);
            vkCmdBindDescriptorSets(
                cmd,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                _effectPipelineLayout,
                0,
                1,
                &src,
                0,
                nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &quadVerts.buffer, &ioQuadByteOffset);
            vkCmdDraw(cmd, 6, 1, 0, 0);
            ioQuadByteOffset += sizeof(EffectVertex) * 6;
        }

        vkCmdEndRenderPass(cmd);
    };

    runPass(_blurPing, sourceDesc, invW, 0.0f);
    runPass(*blurOut, _blurPing.color.descriptorSet, 0.0f, invH);
    return blurOut->color.descriptorSet;
}

uint32_t VulkanBackend::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(_info.physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((typeFilter & (1u << i)) != 0u &&
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool VulkanBackend::ensureBufferCapacity(
    BufferResource& resource,
    VkDeviceSize requiredBytes,
    VkBufferUsageFlags usage,
    bool deferDestroy) {
    if (requiredBytes == 0) {
        return true;
    }
    if (resource.buffer != VK_NULL_HANDLE && resource.capacity >= requiredBytes) {
        return true;
    }

    if (deferDestroy) {
        retireBuffer(resource);
    } else {
        destroyBuffer(resource);
    }

    const VkDeviceSize newCap = std::max<VkDeviceSize>(requiredBytes * 2, 4096);
    VkBufferCreateInfo bufInfo{};
    bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufInfo.size = newCap;
    bufInfo.usage = usage;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(_info.device, &bufInfo, nullptr, &resource.buffer) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(_info.device, resource.buffer, &req);

    const uint32_t memType = findMemoryType(
        req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (memType == UINT32_MAX) {
        destroyBuffer(resource);
        return false;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = req.size;
    allocInfo.memoryTypeIndex = memType;

    if (vkAllocateMemory(_info.device, &allocInfo, nullptr, &resource.memory) != VK_SUCCESS) {
        destroyBuffer(resource);
        return false;
    }

    vkBindBufferMemory(_info.device, resource.buffer, resource.memory, 0);
    if (vkMapMemory(_info.device, resource.memory, 0, newCap, 0, &resource.mapped) != VK_SUCCESS) {
        destroyBuffer(resource);
        return false;
    }

    resource.capacity = newCap;
    return true;
}

void VulkanBackend::destroyBuffer(BufferResource& resource) {
    if (resource.memory != VK_NULL_HANDLE) {
        if (resource.mapped != nullptr) {
            vkUnmapMemory(_info.device, resource.memory);
            resource.mapped = nullptr;
        }
        vkFreeMemory(_info.device, resource.memory, nullptr);
        resource.memory = VK_NULL_HANDLE;
    }
    if (resource.buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(_info.device, resource.buffer, nullptr);
        resource.buffer = VK_NULL_HANDLE;
    }
    resource.capacity = 0;
}

void VulkanBackend::retireBuffer(BufferResource& resource) {
    if (resource.buffer != VK_NULL_HANDLE || resource.memory != VK_NULL_HANDLE) {
        _retiredBuffers[_frameSlot].push_back(resource);
        resource = BufferResource{};
    }
}

bool VulkanBackend::createOwnedTexture(
    TextureResource& outTex,
    int width,
    int height,
    VkImageUsageFlags extraUsage,
    bool deferDestroy) {
    if (deferDestroy) {
        retireTextureResource(outTex);
    } else {
        destroyTextureResource(outTex);
    }

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imgInfo.extent = VkExtent3D{static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | extraUsage;
    imgInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(_info.device, &imgInfo, nullptr, &outTex.image) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(_info.device, outTex.image, &req);
    const uint32_t memType = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memType == UINT32_MAX) {
        destroyTextureResource(outTex);
        return false;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = req.size;
    allocInfo.memoryTypeIndex = memType;

    if (vkAllocateMemory(_info.device, &allocInfo, nullptr, &outTex.memory) != VK_SUCCESS) {
        destroyTextureResource(outTex);
        return false;
    }
    vkBindImageMemory(_info.device, outTex.image, outTex.memory, 0);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outTex.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;

    if (vkCreateImageView(_info.device, &viewInfo, nullptr, &outTex.view) != VK_SUCCESS) {
        destroyTextureResource(outTex);
        return false;
    }

    outTex.descriptorSet = allocateTextureDescriptor(outTex.view, _linearSampler);
    if (outTex.descriptorSet == VK_NULL_HANDLE) {
        destroyTextureResource(outTex);
        return false;
    }

    outTex.width = width;
    outTex.height = height;
    outTex.ownsImage = true;
    return true;
}

void VulkanBackend::destroyTextureResource(TextureResource& tex) {
    if (tex.descriptorSet != VK_NULL_HANDLE && _descriptorPool != VK_NULL_HANDLE) {
        vkFreeDescriptorSets(_info.device, _descriptorPool, 1, &tex.descriptorSet);
        tex.descriptorSet = VK_NULL_HANDLE;
    }
    if (tex.ownsImage) {
        if (tex.view != VK_NULL_HANDLE) {
            vkDestroyImageView(_info.device, tex.view, nullptr);
        }
        if (tex.image != VK_NULL_HANDLE) {
            vkDestroyImage(_info.device, tex.image, nullptr);
        }
        if (tex.memory != VK_NULL_HANDLE) {
            vkFreeMemory(_info.device, tex.memory, nullptr);
        }
    }
    tex = TextureResource{};
}

void VulkanBackend::retireTextureResource(TextureResource& tex) {
    if (tex.descriptorSet != VK_NULL_HANDLE || tex.image != VK_NULL_HANDLE ||
        tex.view != VK_NULL_HANDLE || tex.memory != VK_NULL_HANDLE) {
        _retiredTextures[_frameSlot].push_back(tex);
        tex = TextureResource{};
    }
}

VkDescriptorSet VulkanBackend::allocateTextureDescriptor(VkImageView view, VkSampler sampler) {
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = _descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &_textureSetLayout;

    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(_info.device, &allocInfo, &set) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    VkDescriptorImageInfo imageInfo{};
    imageInfo.sampler = sampler;
    imageInfo.imageView = view;
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imageInfo;

    vkUpdateDescriptorSets(_info.device, 1, &write, 0, nullptr);
    return set;
}

bool VulkanBackend::uploadTexturePixels(
    VkCommandBuffer cmd,
    TextureResource& target,
    int width,
    int height,
    const uint8_t* pixels,
    BufferResource& staging,
    bool deferDestroy) {
    const VkDeviceSize byteCount = static_cast<VkDeviceSize>(width) *
        static_cast<VkDeviceSize>(height) * 4;
    if (!ensureBufferCapacity(staging, byteCount, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, deferDestroy)) {
        return false;
    }
    std::memcpy(staging.mapped, pixels, static_cast<size_t>(byteCount));

    const bool recreated = (target.image == VK_NULL_HANDLE ||
        target.width != width ||
        target.height != height);
    if (recreated) {
        if (!createOwnedTexture(target, width, height, VK_IMAGE_USAGE_TRANSFER_DST_BIT, deferDestroy)) {
            return false;
        }
    }

    transitionImageLayout(
        cmd,
        target.image,
        recreated ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        recreated ? 0 : VK_ACCESS_SHADER_READ_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        recreated ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = VkExtent3D{
        static_cast<uint32_t>(width),
        static_cast<uint32_t>(height),
        1
    };
    vkCmdCopyBufferToImage(
        cmd,
        staging.buffer,
        target.image,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1,
        &region);

    transitionImageLayout(
        cmd,
        target.image,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    return true;
}

bool VulkanBackend::executeImmediateCommands(
    void (*recordFn)(VkCommandBuffer, void*),
    void* userData) {
    if (_internalCmdPool == VK_NULL_HANDLE || _info.graphicsQueue == VK_NULL_HANDLE) {
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = _internalCmdPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(_info.device, &allocInfo, &cmd) != VK_SUCCESS) {
        return false;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &beginInfo);

    recordFn(cmd, userData);

    vkEndCommandBuffer(cmd);

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;

    const VkResult res = vkQueueSubmit(_info.graphicsQueue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(_info.graphicsQueue);
    vkFreeCommandBuffers(_info.device, _internalCmdPool, 1, &cmd);
    return res == VK_SUCCESS;
}

void VulkanBackend::syncFontAtlas(VkCommandBuffer cmd, BufferResource& staging) {
    const FontAtlas& atlas = _context.fontAtlas();
    if (atlas.revision() == _uploadedAtlasRevision && _fontAtlasTexture.image != VK_NULL_HANDLE) {
        return;
    }

    if (uploadTexturePixels(
            cmd,
            _fontAtlasTexture,
            atlas.atlasWidth(),
            atlas.atlasHeight(),
            atlas.pixelsRgba8().data(),
            staging)) {
        _uploadedAtlasRevision = atlas.revision();
    }
}

bool VulkanBackend::ensureOffscreenTarget(OffscreenTarget& target, int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (target.framebuffer != VK_NULL_HANDLE &&
        target.color.width == width &&
        target.color.height == height) {
        return true;
    }

    retireOffscreenTarget(target);
    if (!createOwnedTexture(target.color, width, height, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
        return false;
    }

    VkFramebufferCreateInfo fbInfo{};
    fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbInfo.renderPass = _offscreenRenderPass;
    fbInfo.attachmentCount = 1;
    fbInfo.pAttachments = &target.color.view;
    fbInfo.width = static_cast<uint32_t>(width);
    fbInfo.height = static_cast<uint32_t>(height);
    fbInfo.layers = 1;

    if (vkCreateFramebuffer(_info.device, &fbInfo, nullptr, &target.framebuffer) != VK_SUCCESS) {
        destroyOffscreenTarget(target);
        return false;
    }
    return true;
}

void VulkanBackend::destroyOffscreenTarget(OffscreenTarget& target) {
    if (target.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(_info.device, target.framebuffer, nullptr);
        target.framebuffer = VK_NULL_HANDLE;
    }
    destroyTextureResource(target.color);
}

void VulkanBackend::retireOffscreenTarget(OffscreenTarget& target) {
    if (target.framebuffer != VK_NULL_HANDLE) {
        _retiredFramebuffers[_frameSlot].push_back(target.framebuffer);
        target.framebuffer = VK_NULL_HANDLE;
    }
    retireTextureResource(target.color);
}

size_t VulkanBackend::acquireLayerTarget(int width, int height) {
    for (size_t i = 0; i < _layerPool.size(); i++) {
        if (!_layerInUse[i]) {
            if (!ensureOffscreenTarget(_layerPool[i], width, height)) {
                return kInvalidSlot;
            }
            _layerInUse[i] = true;
            return i;
        }
    }

    OffscreenTarget created;
    if (!ensureOffscreenTarget(created, width, height)) {
        return kInvalidSlot;
    }
    _layerPool.push_back(created);
    _layerInUse.push_back(true);
    return _layerPool.size() - 1;
}

bool VulkanBackend::initializeResources() {
    if (_info.physicalDevice == VK_NULL_HANDLE ||
        _info.device == VK_NULL_HANDLE ||
        _info.renderPass == VK_NULL_HANDLE) {
        return false;
    }

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = kMaxDescriptorSets;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = kMaxDescriptorSets;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    if (vkCreateDescriptorPool(_info.device, &poolInfo, nullptr, &_descriptorPool) != VK_SUCCESS) {
        return false;
    }

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo setLayoutInfo{};
    setLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayoutInfo.bindingCount = 1;
    setLayoutInfo.pBindings = &binding;
    if (vkCreateDescriptorSetLayout(
            _info.device,
            &setLayoutInfo,
            nullptr,
            &_textureSetLayout) != VK_SUCCESS) {
        return false;
    }

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(_info.device, &samplerInfo, nullptr, &_linearSampler) != VK_SUCCESS) {
        return false;
    }

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkAttachmentDescription clearAttachment{};
    clearAttachment.format = VK_FORMAT_R8G8B8A8_UNORM;
    clearAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    clearAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    clearAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    clearAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    clearAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    clearAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    clearAttachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkRenderPassCreateInfo clearRpInfo{};
    clearRpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    clearRpInfo.attachmentCount = 1;
    clearRpInfo.pAttachments = &clearAttachment;
    clearRpInfo.subpassCount = 1;
    clearRpInfo.pSubpasses = &subpass;
    clearRpInfo.dependencyCount = 2;
    clearRpInfo.pDependencies = deps;
    if (vkCreateRenderPass(
            _info.device,
            &clearRpInfo,
            nullptr,
            &_offscreenRenderPass) != VK_SUCCESS) {
        return false;
    }

    VkAttachmentDescription loadAttachment = clearAttachment;
    loadAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    loadAttachment.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    loadAttachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkRenderPassCreateInfo loadRpInfo = clearRpInfo;
    loadRpInfo.pAttachments = &loadAttachment;
    if (vkCreateRenderPass(
            _info.device,
            &loadRpInfo,
            nullptr,
            &_offscreenLoadRenderPass) != VK_SUCCESS) {
        return false;
    }

    VkPushConstantRange uiPushRange{};
    uiPushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    uiPushRange.offset = 0;
    uiPushRange.size = sizeof(float) * 2;

    VkPipelineLayoutCreateInfo uiLayoutInfo{};
    uiLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    uiLayoutInfo.setLayoutCount = 1;
    uiLayoutInfo.pSetLayouts = &_textureSetLayout;
    uiLayoutInfo.pushConstantRangeCount = 1;
    uiLayoutInfo.pPushConstantRanges = &uiPushRange;
    if (vkCreatePipelineLayout(
            _info.device,
            &uiLayoutInfo,
            nullptr,
            &_uiPipelineLayout) != VK_SUCCESS) {
        return false;
    }

    VkPushConstantRange effPushRange{};
    effPushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    effPushRange.offset = 0;
    effPushRange.size = sizeof(EffectPushData);

    VkPipelineLayoutCreateInfo effLayoutInfo{};
    effLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    effLayoutInfo.setLayoutCount = 1;
    effLayoutInfo.pSetLayouts = &_textureSetLayout;
    effLayoutInfo.pushConstantRangeCount = 1;
    effLayoutInfo.pPushConstantRanges = &effPushRange;
    if (vkCreatePipelineLayout(
            _info.device,
            &effLayoutInfo,
            nullptr,
            &_effectPipelineLayout) != VK_SUCCESS) {
        return false;
    }

    const VkShaderModule uiVert = createVkShaderModule(
        _info.device,
        shader::kVulkanUIVertSpv,
        shader::kVulkanUIVertSpvSize);
    const VkShaderModule uiFrag = createVkShaderModule(
        _info.device,
        shader::kVulkanUIFragSpv,
        shader::kVulkanUIFragSpvSize);
    const VkShaderModule effVert = createVkShaderModule(
        _info.device,
        shader::kVulkanEffectVertSpv,
        shader::kVulkanEffectVertSpvSize);
    const VkShaderModule effFrag = createVkShaderModule(
        _info.device,
        shader::kVulkanEffectFragSpv,
        shader::kVulkanEffectFragSpvSize);

    if (uiVert == VK_NULL_HANDLE || uiFrag == VK_NULL_HANDLE ||
        effVert == VK_NULL_HANDLE || effFrag == VK_NULL_HANDLE) {
        if (uiVert != VK_NULL_HANDLE) {
            vkDestroyShaderModule(_info.device, uiVert, nullptr);
        }
        if (uiFrag != VK_NULL_HANDLE) {
            vkDestroyShaderModule(_info.device, uiFrag, nullptr);
        }
        if (effVert != VK_NULL_HANDLE) {
            vkDestroyShaderModule(_info.device, effVert, nullptr);
        }
        if (effFrag != VK_NULL_HANDLE) {
            vkDestroyShaderModule(_info.device, effFrag, nullptr);
        }
        return false;
    }

    auto createUiGraphicsPipeline = [&](
        VkRenderPass rp,
        uint32_t subpassIdx,
        VkSampleCountFlagBits samples) -> VkPipeline {
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = uiVert;
        stages[0].pName = "vsMain";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = uiFrag;
        stages[1].pName = "psMain";

        VkVertexInputBindingDescription vBinding{};
        vBinding.binding = 0;
        vBinding.stride = sizeof(DrawVertex);
        vBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        VkVertexInputAttributeDescription attrs[8]{};
        attrs[0] = {
            0, 0, VK_FORMAT_R32G32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, position))
        };
        attrs[1] = {
            1, 0, VK_FORMAT_R32G32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, uv))
        };
        attrs[2] = {
            2, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, primaryColor))
        };
        attrs[3] = {
            3, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, secondaryColor))
        };
        attrs[4] = {
            4, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, borderColor))
        };
        attrs[5] = {
            5, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, localPosition))
        };
        attrs[6] = {
            6, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, cornerRadii))
        };
        attrs[7] = {
            7, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, borderWidth))
        };

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &vBinding;
        vi.vertexAttributeDescriptionCount = 8;
        vi.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = samples;

        VkPipelineColorBlendAttachmentState blendAtt{};
        blendAtt.blendEnable = VK_TRUE;
        blendAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        blendAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAtt.colorBlendOp = VK_BLEND_OP_ADD;
        blendAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAtt.alphaBlendOp = VK_BLEND_OP_ADD;
        blendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &blendAtt;

        const VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{};
        dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynStates;

        VkGraphicsPipelineCreateInfo gp{};
        gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gp.stageCount = 2;
        gp.pStages = stages;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dyn;
        gp.layout = _uiPipelineLayout;
        gp.renderPass = rp;
        gp.subpass = subpassIdx;

        VkPipeline out = VK_NULL_HANDLE;
        vkCreateGraphicsPipelines(_info.device, VK_NULL_HANDLE, 1, &gp, nullptr, &out);
        return out;
    };

    auto createEffectPipeline = [&](
        VkRenderPass rp,
        uint32_t subpassIdx,
        VkSampleCountFlagBits samples,
        bool premulBlend) -> VkPipeline {
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = effVert;
        stages[0].pName = "vsMain";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = effFrag;
        stages[1].pName = "psMain";

        VkVertexInputBindingDescription vBinding{};
        vBinding.binding = 0;
        vBinding.stride = sizeof(EffectVertex);
        vBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        VkVertexInputAttributeDescription attrs[2]{};
        attrs[0] = {0, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(EffectVertex, position))};
        attrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(EffectVertex, uv))};

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &vBinding;
        vi.vertexAttributeDescriptionCount = 2;
        vi.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = samples;

        VkPipelineColorBlendAttachmentState blendAtt{};
        blendAtt.blendEnable = premulBlend ? VK_TRUE : VK_FALSE;
        blendAtt.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAtt.colorBlendOp = VK_BLEND_OP_ADD;
        blendAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAtt.alphaBlendOp = VK_BLEND_OP_ADD;
        blendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &blendAtt;

        const VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{};
        dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynStates;

        VkGraphicsPipelineCreateInfo gp{};
        gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gp.stageCount = 2;
        gp.pStages = stages;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dyn;
        gp.layout = _effectPipelineLayout;
        gp.renderPass = rp;
        gp.subpass = subpassIdx;

        VkPipeline out = VK_NULL_HANDLE;
        vkCreateGraphicsPipelines(_info.device, VK_NULL_HANDLE, 1, &gp, nullptr, &out);
        return out;
    };

    _uiPipeline = createUiGraphicsPipeline(_info.renderPass, _info.subpass, _info.samples);
    _offscreenUiPipeline = createUiGraphicsPipeline(_offscreenRenderPass, 0, VK_SAMPLE_COUNT_1_BIT);
    _effectBlurPipeline = createEffectPipeline(
        _offscreenRenderPass,
        0,
        VK_SAMPLE_COUNT_1_BIT,
        false);
    _effectCompositeMainPipeline = createEffectPipeline(
        _info.renderPass,
        _info.subpass,
        _info.samples,
        true);
    _effectCompositeOffscreenPipeline = createEffectPipeline(
        _offscreenRenderPass,
        0,
        VK_SAMPLE_COUNT_1_BIT,
        true);

    vkDestroyShaderModule(_info.device, uiVert, nullptr);
    vkDestroyShaderModule(_info.device, uiFrag, nullptr);
    vkDestroyShaderModule(_info.device, effVert, nullptr);
    vkDestroyShaderModule(_info.device, effFrag, nullptr);

    if (_uiPipeline == VK_NULL_HANDLE || _offscreenUiPipeline == VK_NULL_HANDLE ||
        _effectBlurPipeline == VK_NULL_HANDLE || _effectCompositeMainPipeline == VK_NULL_HANDLE ||
        _effectCompositeOffscreenPipeline == VK_NULL_HANDLE) {
        return false;
    }

    if (_info.graphicsQueue != VK_NULL_HANDLE) {
        VkCommandPoolCreateInfo poolCreate{};
        poolCreate.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolCreate.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolCreate.queueFamilyIndex = _info.queueFamilyIndex;
        if (vkCreateCommandPool(_info.device, &poolCreate, nullptr, &_internalCmdPool) != VK_SUCCESS) {
            return false;
        }

        struct WhiteInit {
            VulkanBackend* self;
            BufferResource staging;
            bool ok;
        };
        WhiteInit init{this, BufferResource{}, false};
        executeImmediateCommands(
            [](VkCommandBuffer cmd, void* ptr) {
                auto* w = static_cast<WhiteInit*>(ptr);
                const uint8_t px[4] = {255, 255, 255, 255};
                w->ok = w->self->uploadTexturePixels(
                    cmd,
                    w->self->_whiteTexture,
                    1,
                    1,
                    px,
                    w->staging,
                    false);
            },
            &init);
        destroyBuffer(init.staging);
        if (!init.ok) {
            return false;
        }
    }

    return true;
}

void VulkanBackend::releaseResources() {
    if (_info.device == VK_NULL_HANDLE) {
        return;
    }
    vkDeviceWaitIdle(_info.device);

    for (size_t i = 0; i < kFramesInFlight; i++) {
        flushRetiredSlot(i);
    }

    for (auto& [_, tex] : _userTextures) {
        destroyTextureResource(tex);
    }
    _userTextures.clear();

    for (OffscreenTarget& layer : _layerPool) {
        destroyOffscreenTarget(layer);
    }
    _layerPool.clear();
    _layerInUse.clear();
    destroyOffscreenTarget(_blurPing);
    for (OffscreenTarget& blurTarget : _blurOutputs) {
        destroyOffscreenTarget(blurTarget);
    }
    _blurOutputs.clear();

    destroyTextureResource(_fontAtlasTexture);
    destroyTextureResource(_whiteTexture);
    destroyBuffer(_whiteStagingBuffer);

    for (size_t i = 0; i < kFramesInFlight; i++) {
        destroyBuffer(_vertexBuffers[i]);
        destroyBuffer(_indexBuffers[i]);
        destroyBuffer(_effectQuadBuffers[i]);
        destroyBuffer(_stagingBuffers[i]);
    }

    if (_internalCmdPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(_info.device, _internalCmdPool, nullptr);
        _internalCmdPool = VK_NULL_HANDLE;
    }
    if (_effectCompositeOffscreenPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_info.device, _effectCompositeOffscreenPipeline, nullptr);
        _effectCompositeOffscreenPipeline = VK_NULL_HANDLE;
    }
    if (_effectCompositeMainPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_info.device, _effectCompositeMainPipeline, nullptr);
        _effectCompositeMainPipeline = VK_NULL_HANDLE;
    }
    if (_effectBlurPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_info.device, _effectBlurPipeline, nullptr);
        _effectBlurPipeline = VK_NULL_HANDLE;
    }
    if (_offscreenUiPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_info.device, _offscreenUiPipeline, nullptr);
        _offscreenUiPipeline = VK_NULL_HANDLE;
    }
    if (_uiPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_info.device, _uiPipeline, nullptr);
        _uiPipeline = VK_NULL_HANDLE;
    }
    if (_effectPipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(_info.device, _effectPipelineLayout, nullptr);
        _effectPipelineLayout = VK_NULL_HANDLE;
    }
    if (_uiPipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(_info.device, _uiPipelineLayout, nullptr);
        _uiPipelineLayout = VK_NULL_HANDLE;
    }
    if (_offscreenLoadRenderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(_info.device, _offscreenLoadRenderPass, nullptr);
        _offscreenLoadRenderPass = VK_NULL_HANDLE;
    }
    if (_offscreenRenderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(_info.device, _offscreenRenderPass, nullptr);
        _offscreenRenderPass = VK_NULL_HANDLE;
    }
    if (_linearSampler != VK_NULL_HANDLE) {
        vkDestroySampler(_info.device, _linearSampler, nullptr);
        _linearSampler = VK_NULL_HANDLE;
    }
    if (_textureSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(_info.device, _textureSetLayout, nullptr);
        _textureSetLayout = VK_NULL_HANDLE;
    }
    if (_descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(_info.device, _descriptorPool, nullptr);
        _descriptorPool = VK_NULL_HANDLE;
    }

    _isInitialized = false;
}
}
