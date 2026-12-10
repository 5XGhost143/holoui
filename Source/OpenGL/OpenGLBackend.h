#pragma once

#include "Core/Context.h"
#include "Drawing/DrawCommand.h"

#include <cstdint>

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

    TextureId createTextureRgba8(int width, int height, const uint8_t* pixels);
    void destroyTexture(TextureId textureId);

private:
    bool initializeResources();
    void releaseResources();
    void syncFontAtlasTexture();

    Context& _context;
    gl::OpenGLFunctions* _gl = nullptr;
    uint32_t _shaderProgram = 0;
    uint32_t _vertexArray = 0;
    uint32_t _vertexBuffer = 0;
    uint32_t _indexBuffer = 0;
    uint32_t _whiteTexture = 0;
    uint32_t _fontAtlasTexture = 0;
    uint64_t _uploadedAtlasRevision = 0;
    int _uploadedAtlasWidth = 0;
    int _uploadedAtlasHeight = 0;
    int _viewportUniform = -1;
    int _textureUniform = -1;
    bool _isInitialized = false;
};

}
