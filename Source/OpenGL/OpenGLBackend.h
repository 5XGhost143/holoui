#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace holo {
namespace gl {
struct OpenGLFunctions;
}

class OpenGLBackend {
public:
    explicit OpenGLBackend(Context& context);
    ~OpenGLBackend();

    OpenGLBackend(const OpenGLBackend&) = delete;
    OpenGLBackend& operator=(const OpenGLBackend&) = delete;

    bool isValid() const;
    void render();

    void setBackdropTexture(TextureId textureId, bool bottomLeftOrigin = true);

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    void destroyTexture(TextureId textureId);

private:
    static constexpr size_t kInvalidSlot = static_cast<size_t>(-1);

    struct OffscreenTarget {
        uint32_t fbo = 0;
        uint32_t texture = 0;
        int width = 0;
        int height = 0;
    };

    struct ActiveLayer {
        size_t targetIndex = 0;
        LayerEffectParams params;
        Rect clipRect;
    };

    bool initializeResources();
    void releaseResources();
    void syncFontAtlasTexture();
    void bindUiVertexPointers(size_t baseVertexOffset);

    bool ensureTargetSize(OffscreenTarget& target, int width, int height);
    void releaseOffscreenTarget(OffscreenTarget& target);
    size_t acquireLayerTarget(int width, int height);

    void executeBackdropBlur(
        const DrawCommand& command,
        int viewportWidth,
        int viewportHeight,
        uint32_t currentTargetFbo,
        uint32_t rootFbo);
    uint32_t runTwoPassBlur(
        uint32_t sourceTexture,
        bool sourceBottomLeftOrigin,
        const Rect& region,
        float blurRadius,
        int viewportWidth,
        int viewportHeight);
    void drawEffectQuad(
        const Rect& screenRect,
        const Vec2& uvTopLeft,
        const Vec2& uvBottomRight,
        int viewportWidth,
        int viewportHeight);
    void restoreUiPipeline(const Vec2& viewport, uint32_t targetFbo);

    Context& _context;
    gl::OpenGLFunctions* _gl = nullptr;
    uint32_t _shaderProgram = 0;
    uint32_t _effectProgram = 0;
    uint32_t _vertexArray = 0;
    uint32_t _vertexBuffer = 0;
    uint32_t _indexBuffer = 0;
    uint32_t _effectVertexArray = 0;
    uint32_t _effectVertexBuffer = 0;
    uint32_t _whiteTexture = 0;
    uint32_t _fontAtlasTexture = 0;
    uint32_t _backdropCopyTexture = 0;
    int _backdropCopyWidth = 0;
    int _backdropCopyHeight = 0;

    TextureId _userBackdropTexture = kNoTexture;
    bool _userBackdropBottomLeftOrigin = true;
    std::vector<uint32_t> _ownedUserTextures;

    OffscreenTarget _blurPing;
    OffscreenTarget _blurPong;
    std::vector<OffscreenTarget> _layerPool;
    std::vector<bool> _layerInUse;

    uint64_t _uploadedAtlasRevision = 0;
    int _uploadedAtlasWidth = 0;
    int _uploadedAtlasHeight = 0;

    int _viewportUniform = -1;
    int _textureUniform = -1;
    int _effectViewportUniform = -1;
    int _effectTextureUniform = -1;
    int _effectModeAndStepUniform = -1;
    int _effectColorAdjustUniform = -1;
    int _effectMaskBoxUniform = -1;
    int _effectMaskRadiiUniform = -1;

    bool _isInitialized = false;
};
}
