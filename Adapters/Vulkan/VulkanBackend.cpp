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
constexpr uint32_t kMaxDescriptorSets = 512;

enum class ActiveVulkanPipeline : uint8_t {
    None = 0,
    Ui = 1,
    EffectBlur = 2,
    EffectComposite = 3,
    EffectBlendMain = 4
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
    if (oldLayout == newLayout) {
        return;
    }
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

VkDeviceSize bytesPerPixelForVkFormat(VkFormat format) {
    return format == VK_FORMAT_R8_UNORM ? 1u : 4u;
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

VulkanBackend::VulkanBackend(Context& context, const VulkanBackendInfo& info)
    : _context(context), _info(info) {
    _info.framesInFlight = std::max<uint32_t>(1u, _info.framesInFlight);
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

VulkanBackend::~VulkanBackend() {
    _context.clearImageTextureCache();
    _context.setTextureCallbacks({});
    releaseResources();
}

bool VulkanBackend::isValid() const {
    return _isInitialized;
}

size_t VulkanBackend::allocatedMemoryBlockCount() const {
    return _allocator.blockCount();
}

void VulkanBackend::setBackdropTexture(TextureId textureId) {
    _backdropTextureId = textureId;
}

TextureId VulkanBackend::createTextureRgba8(int width, int height, const uint8_t* pixels) {
    if (!_isInitialized || width <= 0 || height <= 0 || pixels == nullptr) {
        return kNoTexture;
    }

    TextureResource tex;
    if (!createOwnedTexture(
            tex,
            width,
            height,
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            false)) {
        return kNoTexture;
    }

    BufferResource staging;
    const VkDeviceSize byteCount = static_cast<VkDeviceSize>(width) *
        static_cast<VkDeviceSize>(height) * 4u;
    if (!ensureBufferCapacity(staging, byteCount, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false)) {
        destroyTextureResource(tex);
        return kNoTexture;
    }
    std::memcpy(staging.allocation.mapped, pixels, static_cast<size_t>(byteCount));

    const TextureId assigned = _nextTextureId++;
    _userTextures[assigned] = tex;
    _pendingUploads.push_back(PendingTextureUpload{assigned, staging});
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
    external.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    external.ownsImage = false;

    const TextureId assigned = _nextTextureId++;
    _userTextures[assigned] = external;
    return assigned;
}

void VulkanBackend::destroyTexture(TextureId textureId) {
    if (!_isInitialized || textureId == kNoTexture) {
        return;
    }
    for (auto it = _pendingUploads.begin(); it != _pendingUploads.end();) {
        if (it->textureId == textureId) {
            retireBuffer(it->staging);
            it = _pendingUploads.erase(it);
        } else {
            ++it;
        }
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
    const Vec2 framebuffer = _context.framebufferSize();
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    RenderPlannerOptions planOptions;
    planOptions.framebufferWidth = static_cast<int>(std::lround(framebuffer.x));
    planOptions.framebufferHeight = static_cast<int>(std::lround(framebuffer.y));
    planOptions.flipFramebufferUvY = false;
    planOptions.supportsMainTargetCopy = false;
    planOptions.deferMainTargetEffects = true;
    planOptions.hasUserBackdrop = _backdropTextureId != kNoTexture;
    planOptions.userBackdropBottomLeftOrigin = false;
    RenderPlanner::build(drawList, _context.fontAtlas(), viewport, planOptions, _renderPlan);

    if (_renderPlan.steps.empty()) {
        return;
    }

    const size_t ringCount = static_cast<size_t>(_info.framesInFlight);
    _frameSlot = (_frameSlot + 1) % ringCount;
    flushRetiredSlot(_frameSlot);

    if (_vertexBufferHashes[_frameSlot] != _renderPlan.geometryHash || _renderPlan.geometryHash == 0) {
        if (!_renderPlan.uiVertices.empty()) {
            if (ensureBufferCapacity(
                    _vertexBuffers[_frameSlot],
                    _renderPlan.uiVertices.size_bytes(),
                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) {
                std::memcpy(
                    _vertexBuffers[_frameSlot].allocation.mapped,
                    _renderPlan.uiVertices.data(),
                    _renderPlan.uiVertices.size_bytes());
            }
        }
        if (!_renderPlan.uiIndices.empty()) {
            if (ensureBufferCapacity(
                    _indexBuffers[_frameSlot],
                    _renderPlan.uiIndices.size_bytes(),
                    VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) {
                std::memcpy(
                    _indexBuffers[_frameSlot].allocation.mapped,
                    _renderPlan.uiIndices.data(),
                    _renderPlan.uiIndices.size_bytes());
            }
        }
        _vertexBufferHashes[_frameSlot] = _renderPlan.geometryHash;
    }

    if (!_renderPlan.effectVertices.empty()) {
        const VkDeviceSize effBytes = static_cast<VkDeviceSize>(_renderPlan.effectVertices.size()) *
            sizeof(EffectVertex);
        if (ensureBufferCapacity(
                _effectQuadBuffers[_frameSlot],
                effBytes,
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) {
            std::memcpy(
                _effectQuadBuffers[_frameSlot].allocation.mapped,
                _renderPlan.effectVertices.data(),
                static_cast<size_t>(effBytes));
        }
    }

    if (_whiteTexture.image == VK_NULL_HANDLE) {
        const uint8_t px[4] = {255, 255, 255, 255};
        uploadTexturePixels(
            transferAndOffscreenCmd,
            _whiteTexture,
            1,
            1,
            VK_FORMAT_R8G8B8A8_UNORM,
            px,
            _whiteStagingBuffer);
    }
    flushPendingUploads(transferAndOffscreenCmd);
    syncFontAtlas(transferAndOffscreenCmd, _stagingBuffers[_frameSlot]);

    if (ensureOffscreenTargets()) {
        recordOffscreenSteps(transferAndOffscreenCmd);
    }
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

    if (_renderPlan.steps.empty()) {
        return;
    }

    const Vec2 logicalViewport = (_renderPlan.logicalViewport.x > 0.0f &&
        _renderPlan.logicalViewport.y > 0.0f)
        ? _renderPlan.logicalViewport
        : viewport;
    recordMainSteps(commandBuffer, _renderPlan, logicalViewport, true);
}

void VulkanBackend::renderPlan(VkCommandBuffer commandBuffer, const RenderPlan& plan) {
    if (!_isInitialized || commandBuffer == VK_NULL_HANDLE || plan.steps.empty()) {
        return;
    }
    if (_whiteTexture.image == VK_NULL_HANDLE) {
        executeImmediateCommands(
            [](VkCommandBuffer cmd, void* user) {
                VulkanBackend* self = static_cast<VulkanBackend*>(user);
                const uint8_t px[4] = {255, 255, 255, 255};
                self->uploadTexturePixels(
                    cmd,
                    self->_whiteTexture,
                    1,
                    1,
                    VK_FORMAT_R8G8B8A8_UNORM,
                    px,
                    self->_whiteStagingBuffer);
            },
            this);
    }
    const Vec2 viewport = (plan.logicalViewport.x > 0.0f && plan.logicalViewport.y > 0.0f)
        ? plan.logicalViewport
        : Vec2(
            static_cast<float>(std::max(1, plan.viewportWidth)),
            static_cast<float>(std::max(1, plan.viewportHeight)));
    const VkDeviceSize vbBytes = plan.uiVertices.size_bytes();
    const VkDeviceSize ibBytes = plan.uiIndices.size_bytes();
    if (vbBytes > 0 && ibBytes > 0) {
        if (!ensureBufferCapacity(
                _planVertexBuffers[_frameSlot],
                vbBytes,
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) ||
            !ensureBufferCapacity(
                _planIndexBuffers[_frameSlot],
                ibBytes,
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) {
            return;
        }
        if (_planVertexBuffers[_frameSlot].allocation.mapped != nullptr) {
            std::memcpy(
                _planVertexBuffers[_frameSlot].allocation.mapped,
                plan.uiVertices.data(),
                static_cast<size_t>(vbBytes));
        }
        if (_planIndexBuffers[_frameSlot].allocation.mapped != nullptr) {
            std::memcpy(
                _planIndexBuffers[_frameSlot].allocation.mapped,
                plan.uiIndices.data(),
                static_cast<size_t>(ibBytes));
        }
    }
    recordMainSteps(commandBuffer, plan, viewport, false);
}

void VulkanBackend::recordMainSteps(
    VkCommandBuffer commandBuffer,
    const RenderPlan& plan,
    const Vec2& viewport,
    bool usePreparedBuffers) {
    const int viewportWidth = plan.viewportWidth;
    const int viewportHeight = plan.viewportHeight;

    VkViewport vkViewport{};
    vkViewport.x = 0.0f;
    vkViewport.y = 0.0f;
    vkViewport.width = static_cast<float>(viewportWidth);
    vkViewport.height = static_cast<float>(viewportHeight);
    vkViewport.minDepth = 0.0f;
    vkViewport.maxDepth = 1.0f;
    vkCmdSetViewport(commandBuffer, 0, 1, &vkViewport);

    ActiveVulkanPipeline activePipeline = ActiveVulkanPipeline::None;
    VkDescriptorSet lastDescriptor = VK_NULL_HANDLE;
    uint32_t currentTarget = kMainRenderTarget;

    auto resolveDescriptor = [&](uint32_t targetIdx) -> VkDescriptorSet {
        if (targetIdx == kUserBackdropTarget) {
            if (_backdropTextureId != kNoTexture) {
                const auto it = _userTextures.find(_backdropTextureId);
                if (it != _userTextures.end()) {
                    return it->second.descriptorSet;
                }
            }
            return _whiteTexture.descriptorSet;
        }
        if (targetIdx == kMainRenderTarget || targetIdx - 1 >= _offscreenTargets.size()) {
            return _whiteTexture.descriptorSet;
        }
        return _offscreenTargets[targetIdx - 1].color.descriptorSet;
    };

    auto ensureUiPipeline = [&]() {
        if (activePipeline == ActiveVulkanPipeline::Ui) {
            return;
        }
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, _uiPipeline);
        const float pushViewport[2] = {viewport.x, viewport.y};
        vkCmdPushConstants(
            commandBuffer,
            _uiPipelineLayout,
            VK_SHADER_STAGE_VERTEX_BIT,
            0,
            sizeof(pushViewport),
            pushViewport);
        const BufferResource& activeVb = usePreparedBuffers
            ? _vertexBuffers[_frameSlot]
            : _planVertexBuffers[_frameSlot];
        const BufferResource& activeIb = usePreparedBuffers
            ? _indexBuffers[_frameSlot]
            : _planIndexBuffers[_frameSlot];
        if (activeVb.buffer != VK_NULL_HANDLE) {
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commandBuffer, 0, 1, &activeVb.buffer, &offset);
        }
        if (activeIb.buffer != VK_NULL_HANDLE) {
            vkCmdBindIndexBuffer(
                commandBuffer,
                activeIb.buffer,
                0,
                VK_INDEX_TYPE_UINT32);
        }
        activePipeline = ActiveVulkanPipeline::Ui;
        lastDescriptor = VK_NULL_HANDLE;
    };

    for (const RenderStep& step : plan.steps) {
        if (step.kind == RenderStepKind::BeginTarget) {
            currentTarget = step.targetIndex;
            continue;
        }

        if (currentTarget != kMainRenderTarget) {
            continue;
        }

        if (step.kind == RenderStepKind::DrawBatch) {
            if (step.indexCount == 0) {
                continue;
            }
            VkRect2D scissor{};
            if (!computeScissorRect(step.clipRect, viewportWidth, viewportHeight, scissor)) {
                continue;
            }
            ensureUiPipeline();
            vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

            VkDescriptorSet texDesc = _whiteTexture.descriptorSet;
            if (step.textureId == kFontAtlasTexture) {
                if (_fontAtlasTexture.descriptorSet != VK_NULL_HANDLE) {
                    texDesc = _fontAtlasTexture.descriptorSet;
                }
            } else if (step.textureId != kNoTexture) {
                const auto it = _userTextures.find(step.textureId);
                if (it != _userTextures.end() && it->second.descriptorSet != VK_NULL_HANDLE) {
                    texDesc = it->second.descriptorSet;
                }
            }
            if (texDesc != VK_NULL_HANDLE && lastDescriptor != texDesc) {
                vkCmdBindDescriptorSets(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    _uiPipelineLayout,
                    0,
                    1,
                    &texDesc,
                    0,
                    nullptr);
                lastDescriptor = texDesc;
            }
            vkCmdDrawIndexed(commandBuffer, step.indexCount, 1, step.indexOffset, 0, 0);
            continue;
        }

        if (step.kind == RenderStepKind::EffectQuad && usePreparedBuffers) {
            if (_effectQuadBuffers[_frameSlot].buffer == VK_NULL_HANDLE) {
                continue;
            }
            VkRect2D scissor{};
            if (!computeScissorRect(step.clipRect, viewportWidth, viewportHeight, scissor)) {
                continue;
            }
            VkDescriptorSet srcDesc = resolveDescriptor(step.sourceTargetIndex);
            if (srcDesc == VK_NULL_HANDLE) {
                continue;
            }

            const bool hasBackdrop = step.backdropTargetIndex != kNoBackdropTarget;
            VkDescriptorSet backdropDesc = hasBackdrop
                ? resolveDescriptor(step.backdropTargetIndex)
                : srcDesc;
            if (backdropDesc == VK_NULL_HANDLE) {
                backdropDesc = srcDesc;
            }

            const ActiveVulkanPipeline wanted = hasBackdrop
                ? ActiveVulkanPipeline::EffectBlendMain
                : ActiveVulkanPipeline::EffectComposite;
            if (activePipeline != wanted) {
                vkCmdBindPipeline(
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    hasBackdrop ? _effectBlendMainPipeline : _effectCompositeMainPipeline);
                activePipeline = wanted;
                lastDescriptor = VK_NULL_HANDLE;
            }

            vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
            vkCmdPushConstants(
                commandBuffer,
                _effectPipelineLayout,
                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                0,
                sizeof(EffectConstants),
                &step.effectConstants);
            VkDescriptorSet effSets[2] = {srcDesc, backdropDesc};
            vkCmdBindDescriptorSets(
                commandBuffer,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                _effectPipelineLayout,
                0,
                2,
                effSets,
                0,
                nullptr);
            lastDescriptor = srcDesc;
            const VkDeviceSize quadOffset = static_cast<VkDeviceSize>(step.effectVertexOffset) *
                sizeof(EffectVertex);
            vkCmdBindVertexBuffers(
                commandBuffer,
                0,
                1,
                &_effectQuadBuffers[_frameSlot].buffer,
                &quadOffset);
            vkCmdDraw(commandBuffer, 6, 1, 0, 0);
        }
    }
}

void VulkanBackend::recordOffscreenSteps(VkCommandBuffer cmd) {
    bool passOpen = false;
    uint32_t currentTarget = kMainRenderTarget;
    int activeTargetW = _renderPlan.viewportWidth;
    int activeTargetH = _renderPlan.viewportHeight;
    ActiveVulkanPipeline activePipeline = ActiveVulkanPipeline::None;
    VkDescriptorSet lastDescriptor = VK_NULL_HANDLE;

    auto closePass = [&]() {
        if (passOpen) {
            vkCmdEndRenderPass(cmd);
            passOpen = false;
            activePipeline = ActiveVulkanPipeline::None;
            lastDescriptor = VK_NULL_HANDLE;
        }
    };

    auto resolveDescriptor = [&](uint32_t targetIdx) -> VkDescriptorSet {
        if (targetIdx == kUserBackdropTarget) {
            if (_backdropTextureId != kNoTexture) {
                const auto it = _userTextures.find(_backdropTextureId);
                if (it != _userTextures.end()) {
                    return it->second.descriptorSet;
                }
            }
            return _whiteTexture.descriptorSet;
        }
        if (targetIdx == kMainRenderTarget || targetIdx - 1 >= _offscreenTargets.size()) {
            return _whiteTexture.descriptorSet;
        }
        return _offscreenTargets[targetIdx - 1].color.descriptorSet;
    };

    auto ensureOffscreenUi = [&]() {
        if (activePipeline == ActiveVulkanPipeline::Ui) {
            return;
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _offscreenUiPipeline);
        const Vec2 logicalVp = (_renderPlan.logicalViewport.x > 0.0f && _renderPlan.logicalViewport.y > 0.0f)
            ? _renderPlan.logicalViewport
            : Vec2(
                static_cast<float>(std::max(1, _renderPlan.viewportWidth)),
                static_cast<float>(std::max(1, _renderPlan.viewportHeight)));
        const float pushVp[2] = {logicalVp.x, logicalVp.y};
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
        activePipeline = ActiveVulkanPipeline::Ui;
        lastDescriptor = VK_NULL_HANDLE;
    };

    for (const RenderStep& step : _renderPlan.steps) {
        if (step.kind == RenderStepKind::BeginTarget) {
            closePass();
            currentTarget = step.targetIndex;
            activeTargetW = step.targetWidth;
            activeTargetH = step.targetHeight;

            if (currentTarget == kMainRenderTarget ||
                currentTarget - 1 >= _offscreenTargets.size()) {
                continue;
            }

            OffscreenTarget& target = _offscreenTargets[currentTarget - 1];
            if (target.framebuffer == VK_NULL_HANDLE) {
                continue;
            }

            VkRenderPassBeginInfo rpInfo{};
            rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            rpInfo.renderPass = step.clearTarget ? _offscreenRenderPass : _offscreenLoadRenderPass;
            rpInfo.framebuffer = target.framebuffer;
            rpInfo.renderArea.extent = VkExtent2D{
                static_cast<uint32_t>(activeTargetW),
                static_cast<uint32_t>(activeTargetH)
            };
            VkClearValue clearVal{};
            rpInfo.clearValueCount = step.clearTarget ? 1u : 0u;
            rpInfo.pClearValues = step.clearTarget ? &clearVal : nullptr;

            vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);
            target.color.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            passOpen = true;

            VkViewport vp{};
            vp.width = static_cast<float>(activeTargetW);
            vp.height = static_cast<float>(activeTargetH);
            vp.maxDepth = 1.0f;
            vkCmdSetViewport(cmd, 0, 1, &vp);
            continue;
        }

        if (step.kind == RenderStepKind::CopyBackdrop) {
            if (step.sourceTargetIndex == kMainRenderTarget ||
                step.sourceTargetIndex - 1 >= _offscreenTargets.size() ||
                step.targetIndex == kMainRenderTarget ||
                step.targetIndex - 1 >= _offscreenTargets.size()) {
                continue;
            }
            closePass();

            TextureResource& src = _offscreenTargets[step.sourceTargetIndex - 1].color;
            TextureResource& dst = _offscreenTargets[step.targetIndex - 1].color;

            transitionImageLayout(
                cmd,
                src.image,
                src.layout,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);
            const VkAccessFlags dstSrcAccess = dst.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                ? VK_ACCESS_SHADER_READ_BIT
                : 0;
            const VkPipelineStageFlags dstSrcStage = dst.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
                : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            transitionImageLayout(
                cmd,
                dst.image,
                dst.layout,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                dstSrcAccess,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                dstSrcStage,
                VK_PIPELINE_STAGE_TRANSFER_BIT);

            VkImageCopy copyRegion{};
            copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            copyRegion.srcSubresource.layerCount = 1;
            copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            copyRegion.dstSubresource.layerCount = 1;
            copyRegion.extent = VkExtent3D{
                static_cast<uint32_t>(dst.width),
                static_cast<uint32_t>(dst.height),
                1
            };
            vkCmdCopyImage(
                cmd,
                src.image,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                dst.image,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1,
                &copyRegion);

            transitionImageLayout(
                cmd,
                src.image,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            transitionImageLayout(
                cmd,
                dst.image,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            src.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            dst.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            continue;
        }

        if (currentTarget == kMainRenderTarget || !passOpen) {
            continue;
        }

        if (step.kind == RenderStepKind::DrawBatch) {
            if (step.indexCount == 0) {
                continue;
            }
            VkRect2D scissor{};
            if (!computeScissorRect(step.clipRect, activeTargetW, activeTargetH, scissor)) {
                continue;
            }
            ensureOffscreenUi();
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            VkDescriptorSet texDesc = _whiteTexture.descriptorSet;
            if (step.textureId == kFontAtlasTexture) {
                if (_fontAtlasTexture.descriptorSet != VK_NULL_HANDLE) {
                    texDesc = _fontAtlasTexture.descriptorSet;
                }
            } else if (step.textureId != kNoTexture) {
                const auto it = _userTextures.find(step.textureId);
                if (it != _userTextures.end() && it->second.descriptorSet != VK_NULL_HANDLE) {
                    texDesc = it->second.descriptorSet;
                }
            }
            if (texDesc != VK_NULL_HANDLE && lastDescriptor != texDesc) {
                vkCmdBindDescriptorSets(
                    cmd,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    _uiPipelineLayout,
                    0,
                    1,
                    &texDesc,
                    0,
                    nullptr);
                lastDescriptor = texDesc;
            }
            vkCmdDrawIndexed(cmd, step.indexCount, 1, step.indexOffset, 0, 0);
            continue;
        }

        if (step.kind == RenderStepKind::EffectQuad) {
            if (_effectQuadBuffers[_frameSlot].buffer == VK_NULL_HANDLE) {
                continue;
            }
            VkRect2D scissor{};
            if (!computeScissorRect(step.clipRect, activeTargetW, activeTargetH, scissor)) {
                continue;
            }
            VkDescriptorSet srcDesc = resolveDescriptor(step.sourceTargetIndex);
            if (srcDesc == VK_NULL_HANDLE) {
                continue;
            }

            const bool hasBackdrop = step.backdropTargetIndex != kNoBackdropTarget;
            VkDescriptorSet backdropDesc = hasBackdrop
                ? resolveDescriptor(step.backdropTargetIndex)
                : srcDesc;
            if (backdropDesc == VK_NULL_HANDLE) {
                backdropDesc = srcDesc;
            }

            const bool isOpaque = step.effectMode == EffectQuadMode::BlurPass || hasBackdrop;
            const ActiveVulkanPipeline wanted = isOpaque
                ? ActiveVulkanPipeline::EffectBlur
                : ActiveVulkanPipeline::EffectComposite;
            if (activePipeline != wanted) {
                vkCmdBindPipeline(
                    cmd,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    isOpaque ? _effectBlurPipeline : _effectCompositeOffscreenPipeline);
                activePipeline = wanted;
                lastDescriptor = VK_NULL_HANDLE;
            }

            vkCmdSetScissor(cmd, 0, 1, &scissor);
            vkCmdPushConstants(
                cmd,
                _effectPipelineLayout,
                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                0,
                sizeof(EffectConstants),
                &step.effectConstants);
            VkDescriptorSet effSets[2] = {srcDesc, backdropDesc};
            vkCmdBindDescriptorSets(
                cmd,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                _effectPipelineLayout,
                0,
                2,
                effSets,
                0,
                nullptr);
            lastDescriptor = srcDesc;
            const VkDeviceSize quadOffset = static_cast<VkDeviceSize>(step.effectVertexOffset) *
                sizeof(EffectVertex);
            vkCmdBindVertexBuffers(
                cmd,
                0,
                1,
                &_effectQuadBuffers[_frameSlot].buffer,
                &quadOffset);
            vkCmdDraw(cmd, 6, 1, 0, 0);
        }
    }

    closePass();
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

    if (!_allocator.allocate(
            req,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true,
            resource.allocation)) {
        destroyBuffer(resource);
        return false;
    }

    vkBindBufferMemory(_info.device, resource.buffer, resource.allocation.memory, resource.allocation.offset);
    resource.capacity = newCap;
    return true;
}

void VulkanBackend::destroyBuffer(BufferResource& resource) {
    if (resource.buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(_info.device, resource.buffer, nullptr);
        resource.buffer = VK_NULL_HANDLE;
    }
    _allocator.free(resource.allocation);
    resource.capacity = 0;
}

void VulkanBackend::retireBuffer(BufferResource& resource) {
    if (resource.buffer != VK_NULL_HANDLE || resource.allocation.size > 0) {
        _retiredBuffers[_frameSlot].push_back(resource);
        resource = BufferResource{};
    }
}

bool VulkanBackend::createOwnedTexture(
    TextureResource& outTex,
    int width,
    int height,
    VkFormat format,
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
    imgInfo.format = format;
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
    if (!_allocator.allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, outTex.allocation)) {
        destroyTextureResource(outTex);
        return false;
    }
    vkBindImageMemory(_info.device, outTex.image, outTex.allocation.memory, outTex.allocation.offset);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outTex.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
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
    outTex.format = format;
    outTex.layout = VK_IMAGE_LAYOUT_UNDEFINED;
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
        _allocator.free(tex.allocation);
    }
    tex = TextureResource{};
}

void VulkanBackend::retireTextureResource(TextureResource& tex) {
    if (tex.descriptorSet != VK_NULL_HANDLE || tex.image != VK_NULL_HANDLE ||
        tex.view != VK_NULL_HANDLE || tex.allocation.size > 0) {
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
    VkFormat format,
    const uint8_t* pixels,
    BufferResource& staging,
    bool deferDestroy) {
    const VkDeviceSize byteCount = static_cast<VkDeviceSize>(width) *
        static_cast<VkDeviceSize>(height) * bytesPerPixelForVkFormat(format);
    if (!ensureBufferCapacity(staging, byteCount, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, deferDestroy)) {
        return false;
    }
    std::memcpy(staging.allocation.mapped, pixels, static_cast<size_t>(byteCount));

    const bool recreated = (target.image == VK_NULL_HANDLE ||
        target.width != width ||
        target.height != height ||
        target.format != format);
    if (recreated) {
        if (!createOwnedTexture(target, width, height, format, VK_IMAGE_USAGE_TRANSFER_DST_BIT, deferDestroy)) {
            return false;
        }
    }

    transitionImageLayout(
        cmd,
        target.image,
        target.layout,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        target.layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_SHADER_READ_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        target.layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
            : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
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
    target.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    return true;
}

void VulkanBackend::flushPendingUploads(VkCommandBuffer cmd) {
    for (PendingTextureUpload& pending : _pendingUploads) {
        const auto it = _userTextures.find(pending.textureId);
        if (it == _userTextures.end()) {
            retireBuffer(pending.staging);
            continue;
        }
        TextureResource& target = it->second;
        transitionImageLayout(
            cmd,
            target.image,
            target.layout,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = VkExtent3D{
            static_cast<uint32_t>(target.width),
            static_cast<uint32_t>(target.height),
            1
        };
        vkCmdCopyBufferToImage(
            cmd,
            pending.staging.buffer,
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
        target.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        retireBuffer(pending.staging);
    }
    _pendingUploads.clear();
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
    if (!_renderPlan.hasAtlasData) {
        return;
    }
    if (_renderPlan.atlasRevision == _uploadedAtlasRevision && _fontAtlasTexture.image != VK_NULL_HANDLE) {
        return;
    }

    if (uploadTexturePixels(
            cmd,
            _fontAtlasTexture,
            _renderPlan.atlasWidth,
            _renderPlan.atlasHeight,
            VK_FORMAT_R8_UNORM,
            _renderPlan.atlasPixelsR8.data(),
            staging)) {
        _uploadedAtlasRevision = _renderPlan.atlasRevision;
    }
}

bool VulkanBackend::ensureOffscreenTargets() {
    if (_offscreenTargets.size() < _renderPlan.offscreenTargets.size()) {
        _offscreenTargets.resize(_renderPlan.offscreenTargets.size());
    }
    for (size_t i = 0; i < _renderPlan.offscreenTargets.size(); i++) {
        const RenderTargetSpec& spec = _renderPlan.offscreenTargets[i];
        if (!ensureOffscreenTarget(_offscreenTargets[i], spec.width, spec.height)) {
            return false;
        }
    }
    return true;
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
    if (!createOwnedTexture(
            target.color,
            width,
            height,
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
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

bool VulkanBackend::initializeResources() {
    if (_info.physicalDevice == VK_NULL_HANDLE || _info.device == VK_NULL_HANDLE) {
        return false;
    }
    if (!_info.useDynamicRendering && _info.renderPass == VK_NULL_HANDLE) {
        return false;
    }
    if (_info.useDynamicRendering && _info.colorFormat == VK_FORMAT_UNDEFINED) {
        return false;
    }

    _allocator.initialize(_info.physicalDevice, _info.device);

    const size_t ringCount = static_cast<size_t>(_info.framesInFlight);
    _vertexBuffers.resize(ringCount);
    _indexBuffers.resize(ringCount);
    _planVertexBuffers.resize(ringCount);
    _planIndexBuffers.resize(ringCount);
    _vertexBufferHashes.assign(ringCount, 0);
    _effectQuadBuffers.resize(ringCount);
    _stagingBuffers.resize(ringCount);
    _retiredBuffers.resize(ringCount);
    _retiredTextures.resize(ringCount);
    _retiredFramebuffers.resize(ringCount);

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
    effPushRange.size = sizeof(EffectConstants);

    const VkDescriptorSetLayout effSetLayouts[2] = {_textureSetLayout, _textureSetLayout};
    VkPipelineLayoutCreateInfo effLayoutInfo{};
    effLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    effLayoutInfo.setLayoutCount = 2;
    effLayoutInfo.pSetLayouts = effSetLayouts;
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

    VkPipelineRenderingCreateInfo dynamicRenderingInfo{};
    dynamicRenderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    dynamicRenderingInfo.colorAttachmentCount = 1;
    dynamicRenderingInfo.pColorAttachmentFormats = &_info.colorFormat;

    auto createUiGraphicsPipeline = [&](
        VkRenderPass rp,
        uint32_t subpassIdx,
        VkSampleCountFlagBits samples,
        bool useDynamicRendering) -> VkPipeline {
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

        VkVertexInputAttributeDescription attrs[14]{};
        attrs[0] = {
            0, 0, VK_FORMAT_R32G32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, position))
        };
        attrs[1] = {
            1, 0, VK_FORMAT_R32G32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, uv))
        };
        attrs[2] = {
            2, 0, VK_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(offsetof(DrawVertex, primaryColor))
        };
        attrs[3] = {
            3, 0, VK_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(offsetof(DrawVertex, secondaryColor))
        };
        attrs[4] = {
            4, 0, VK_FORMAT_R8G8B8A8_UNORM,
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
        attrs[8] = {
            8, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, borderStyle))
        };
        attrs[9] = {
            9, 0, VK_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(offsetof(DrawVertex, midColor))
        };
        attrs[10] = {
            10, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, gradientMidStop))
        };
        attrs[11] = {
            11, 0, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<uint32_t>(offsetof(DrawVertex, borderTop))
        };
        attrs[12] = {
            12, 0, VK_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(offsetof(DrawVertex, stop3Color))
        };
        attrs[13] = {
            13, 0, VK_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(offsetof(DrawVertex, stop4Color))
        };

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &vBinding;
        vi.vertexAttributeDescriptionCount = 14;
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
        gp.pNext = useDynamicRendering ? &dynamicRenderingInfo : nullptr;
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
        gp.renderPass = useDynamicRendering ? VK_NULL_HANDLE : rp;
        gp.subpass = useDynamicRendering ? 0u : subpassIdx;

        VkPipeline out = VK_NULL_HANDLE;
        vkCreateGraphicsPipelines(_info.device, VK_NULL_HANDLE, 1, &gp, nullptr, &out);
        return out;
    };

    auto createEffectPipeline = [&](
        VkRenderPass rp,
        uint32_t subpassIdx,
        VkSampleCountFlagBits samples,
        bool premulBlend,
        bool useDynamicRendering) -> VkPipeline {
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
        gp.pNext = useDynamicRendering ? &dynamicRenderingInfo : nullptr;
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
        gp.renderPass = useDynamicRendering ? VK_NULL_HANDLE : rp;
        gp.subpass = useDynamicRendering ? 0u : subpassIdx;

        VkPipeline out = VK_NULL_HANDLE;
        vkCreateGraphicsPipelines(_info.device, VK_NULL_HANDLE, 1, &gp, nullptr, &out);
        return out;
    };

    _uiPipeline = createUiGraphicsPipeline(
        _info.renderPass,
        _info.subpass,
        _info.samples,
        _info.useDynamicRendering);
    _offscreenUiPipeline = createUiGraphicsPipeline(
        _offscreenRenderPass,
        0,
        VK_SAMPLE_COUNT_1_BIT,
        false);
    _effectBlurPipeline = createEffectPipeline(
        _offscreenRenderPass,
        0,
        VK_SAMPLE_COUNT_1_BIT,
        false,
        false);
    _effectCompositeMainPipeline = createEffectPipeline(
        _info.renderPass,
        _info.subpass,
        _info.samples,
        true,
        _info.useDynamicRendering);
    _effectBlendMainPipeline = createEffectPipeline(
        _info.renderPass,
        _info.subpass,
        _info.samples,
        false,
        _info.useDynamicRendering);
    _effectCompositeOffscreenPipeline = createEffectPipeline(
        _offscreenRenderPass,
        0,
        VK_SAMPLE_COUNT_1_BIT,
        true,
        false);

    vkDestroyShaderModule(_info.device, uiVert, nullptr);
    vkDestroyShaderModule(_info.device, uiFrag, nullptr);
    vkDestroyShaderModule(_info.device, effVert, nullptr);
    vkDestroyShaderModule(_info.device, effFrag, nullptr);

    if (_uiPipeline == VK_NULL_HANDLE || _offscreenUiPipeline == VK_NULL_HANDLE ||
        _effectBlurPipeline == VK_NULL_HANDLE || _effectCompositeMainPipeline == VK_NULL_HANDLE ||
        _effectBlendMainPipeline == VK_NULL_HANDLE || _effectCompositeOffscreenPipeline == VK_NULL_HANDLE) {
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
    }

    return true;
}

void VulkanBackend::releaseResources() {
    if (_info.device == VK_NULL_HANDLE) {
        return;
    }
    vkDeviceWaitIdle(_info.device);

    for (PendingTextureUpload& pending : _pendingUploads) {
        destroyBuffer(pending.staging);
    }
    _pendingUploads.clear();

    for (size_t i = 0; i < _retiredBuffers.size(); i++) {
        flushRetiredSlot(i);
    }

    for (auto& [_, tex] : _userTextures) {
        destroyTextureResource(tex);
    }
    _userTextures.clear();

    for (OffscreenTarget& target : _offscreenTargets) {
        destroyOffscreenTarget(target);
    }
    _offscreenTargets.clear();

    destroyTextureResource(_fontAtlasTexture);
    destroyTextureResource(_whiteTexture);
    destroyBuffer(_whiteStagingBuffer);

    for (size_t i = 0; i < _vertexBuffers.size(); i++) {
        destroyBuffer(_vertexBuffers[i]);
        destroyBuffer(_indexBuffers[i]);
        destroyBuffer(_planVertexBuffers[i]);
        destroyBuffer(_planIndexBuffers[i]);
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
    if (_effectBlendMainPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_info.device, _effectBlendMainPipeline, nullptr);
        _effectBlendMainPipeline = VK_NULL_HANDLE;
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

    _allocator.destroyAll();
    _isInitialized = false;
}
}
