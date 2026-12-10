#include "OpenGL/OpenGLBackend.h"

#include "OpenGL/OpenGLFunctions.h"
#include "Shader/OpenGL/UIFrag.h"
#include "Shader/OpenGL/UIVert.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace holo {

namespace {

struct SavedGlState {
    GLint lastActiveTexture = 0;
    GLint lastProgram = 0;
    GLint lastTexture = 0;
    GLint lastArrayBuffer = 0;
    GLint lastVertexArray = 0;
    GLint lastViewport[4]{};
    GLint lastScissorBox[4]{};
    GLint lastBlendSrcRgb = 0;
    GLint lastBlendDstRgb = 0;
    GLint lastBlendSrcAlpha = 0;
    GLint lastBlendDstAlpha = 0;
    GLint lastBlendEquationRgb = 0;
    GLint lastBlendEquationAlpha = 0;
    GLboolean enableBlend = GL_FALSE;
    GLboolean enableCullFace = GL_FALSE;
    GLboolean enableDepthTest = GL_FALSE;
    GLboolean enableStencilTest = GL_FALSE;
    GLboolean enableScissorTest = GL_FALSE;
};

SavedGlState captureGlState(const gl::OpenGLFunctions& funcs) {
    SavedGlState state;
    glGetIntegerv(gl::kActiveTexture, &state.lastActiveTexture);
    funcs.activeTexture(gl::kTexture0);
    glGetIntegerv(gl::kCurrentProgram, &state.lastProgram);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &state.lastTexture);
    glGetIntegerv(gl::kArrayBufferBinding, &state.lastArrayBuffer);
    glGetIntegerv(gl::kVertexArrayBinding, &state.lastVertexArray);
    glGetIntegerv(GL_VIEWPORT, state.lastViewport);
    glGetIntegerv(GL_SCISSOR_BOX, state.lastScissorBox);
    glGetIntegerv(gl::kBlendSrcRgb, &state.lastBlendSrcRgb);
    glGetIntegerv(gl::kBlendDstRgb, &state.lastBlendDstRgb);
    glGetIntegerv(gl::kBlendSrcAlpha, &state.lastBlendSrcAlpha);
    glGetIntegerv(gl::kBlendDstAlpha, &state.lastBlendDstAlpha);
    glGetIntegerv(gl::kBlendEquationRgb, &state.lastBlendEquationRgb);
    glGetIntegerv(gl::kBlendEquationAlpha, &state.lastBlendEquationAlpha);
    state.enableBlend = glIsEnabled(GL_BLEND);
    state.enableCullFace = glIsEnabled(GL_CULL_FACE);
    state.enableDepthTest = glIsEnabled(GL_DEPTH_TEST);
    state.enableStencilTest = glIsEnabled(GL_STENCIL_TEST);
    state.enableScissorTest = glIsEnabled(GL_SCISSOR_TEST);
    return state;
}

void restoreGlState(const gl::OpenGLFunctions& funcs, const SavedGlState& state) {
    funcs.useProgram(static_cast<GLuint>(state.lastProgram));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(state.lastTexture));
    funcs.activeTexture(static_cast<GLenum>(state.lastActiveTexture));
    funcs.bindVertexArray(static_cast<GLuint>(state.lastVertexArray));
    funcs.bindBuffer(gl::kArrayBuffer, static_cast<GLuint>(state.lastArrayBuffer));
    funcs.blendEquationSeparate(
        static_cast<GLenum>(state.lastBlendEquationRgb),
        static_cast<GLenum>(state.lastBlendEquationAlpha));
    funcs.blendFuncSeparate(
        static_cast<GLenum>(state.lastBlendSrcRgb),
        static_cast<GLenum>(state.lastBlendDstRgb),
        static_cast<GLenum>(state.lastBlendSrcAlpha),
        static_cast<GLenum>(state.lastBlendDstAlpha));

    if (state.enableBlend == GL_TRUE) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
    if (state.enableCullFace == GL_TRUE) {
        glEnable(GL_CULL_FACE);
    } else {
        glDisable(GL_CULL_FACE);
    }
    if (state.enableDepthTest == GL_TRUE) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    if (state.enableStencilTest == GL_TRUE) {
        glEnable(GL_STENCIL_TEST);
    } else {
        glDisable(GL_STENCIL_TEST);
    }
    if (state.enableScissorTest == GL_TRUE) {
        glEnable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }

    glViewport(
        state.lastViewport[0],
        state.lastViewport[1],
        state.lastViewport[2],
        state.lastViewport[3]);
    glScissor(
        state.lastScissorBox[0],
        state.lastScissorBox[1],
        state.lastScissorBox[2],
        state.lastScissorBox[3]);
}

GLuint compileGlShader(const gl::OpenGLFunctions& funcs, GLenum type, const char* source) {
    const GLuint shader = funcs.createShader(type);
    if (shader == 0) {
        return 0;
    }

    funcs.shaderSource(shader, 1, &source, nullptr);
    funcs.compileShader(shader);

    GLint compiled = GL_FALSE;
    funcs.getShaderiv(shader, gl::kCompileStatus, &compiled);
    if (compiled != GL_TRUE) {
        funcs.deleteShader(shader);
        return 0;
    }
    return shader;
}

}

OpenGLBackend::OpenGLBackend(Context& context)
    : _context(context), _gl(new gl::OpenGLFunctions()) {
    _isInitialized = initializeResources();
}

OpenGLBackend::~OpenGLBackend() {
    releaseResources();
    delete _gl;
    _gl = nullptr;
}

bool OpenGLBackend::isValid() const {
    return _isInitialized;
}

TextureId OpenGLBackend::createTextureRgba8(int width, int height, const uint8_t* pixels) {
    if (!_isInitialized || width <= 0 || height <= 0 || pixels == nullptr) {
        return kNoTexture;
    }

    GLint previousTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(gl::kClampToEdge));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(gl::kClampToEdge));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA,
        width,
        height,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        pixels);

    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    return static_cast<TextureId>(texture);
}

void OpenGLBackend::destroyTexture(TextureId textureId) {
    if (!_isInitialized || textureId == kNoTexture) {
        return;
    }

    const auto glTexture = static_cast<GLuint>(textureId);
    if (glTexture != 0 && glTexture != _whiteTexture && glTexture != _fontAtlasTexture) {
        glDeleteTextures(1, &glTexture);
    }
}

void OpenGLBackend::render() {
    if (!_isInitialized) {
        return;
    }

    const Vec2 viewport = _context.viewportSize();
    const DrawList& drawList = _context.drawList();
    if (viewport.x <= 0.0f || viewport.y <= 0.0f || drawList.isEmpty()) {
        return;
    }

    const SavedGlState savedState = captureGlState(*_gl);
    syncFontAtlasTexture();

    const GLsizei viewportWidth = static_cast<GLsizei>(std::lround(viewport.x));
    const GLsizei viewportHeight = static_cast<GLsizei>(std::lround(viewport.y));
    glViewport(0, 0, viewportWidth, viewportHeight);

    glEnable(GL_BLEND);
    _gl->blendEquation(gl::kFuncAdd);
    _gl->blendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_SCISSOR_TEST);

    _gl->useProgram(_shaderProgram);
    _gl->uniform2f(_viewportUniform, viewport.x, viewport.y);
    _gl->uniform1i(_textureUniform, 0);

    _gl->bindVertexArray(_vertexArray);

    const auto vertices = drawList.vertices();
    const auto indices = drawList.indices();

    _gl->bindBuffer(gl::kArrayBuffer, _vertexBuffer);
    _gl->bufferData(
        gl::kArrayBuffer,
        static_cast<gl::GLsizeiptr>(vertices.size_bytes()),
        vertices.data(),
        gl::kStreamDraw);

    _gl->bindBuffer(gl::kElementArrayBuffer, _indexBuffer);
    _gl->bufferData(
        gl::kElementArrayBuffer,
        static_cast<gl::GLsizeiptr>(indices.size_bytes()),
        indices.data(),
        gl::kStreamDraw);

    for (const DrawCommand& command : drawList.commands()) {
        if (command.indexCount == 0) {
            continue;
        }

        const int clipLeft = std::max(0, static_cast<int>(std::floor(command.clipRect.x)));
        const int clipTop = std::max(0, static_cast<int>(std::floor(command.clipRect.y)));
        const int clipRight = std::min(
            static_cast<int>(viewportWidth),
            static_cast<int>(std::ceil(command.clipRect.right())));
        const int clipBottom = std::min(
            static_cast<int>(viewportHeight),
            static_cast<int>(std::ceil(command.clipRect.bottom())));

        const int scissorWidth = clipRight - clipLeft;
        const int scissorHeight = clipBottom - clipTop;
        if (scissorWidth <= 0 || scissorHeight <= 0) {
            continue;
        }

        const int scissorY = static_cast<int>(viewportHeight) - clipBottom;
        glScissor(clipLeft, scissorY, scissorWidth, scissorHeight);

        GLuint textureHandle = _whiteTexture;
        if (command.textureId == kFontAtlasTexture) {
            textureHandle = _fontAtlasTexture != 0 ? _fontAtlasTexture : _whiteTexture;
        } else if (command.textureId != kNoTexture) {
            textureHandle = static_cast<GLuint>(command.textureId);
        }
        glBindTexture(GL_TEXTURE_2D, textureHandle);

        const auto indexByteOffset = static_cast<std::uintptr_t>(command.indexOffset) * sizeof(uint32_t);
        const void* offsetPtr = reinterpret_cast<const void*>(indexByteOffset);

        if (_gl->drawElementsBaseVertex != nullptr && command.vertexOffset != 0) {
            _gl->drawElementsBaseVertex(
                GL_TRIANGLES,
                static_cast<GLsizei>(command.indexCount),
                GL_UNSIGNED_INT,
                offsetPtr,
                static_cast<GLint>(command.vertexOffset));
        } else {
            glDrawElements(
                GL_TRIANGLES,
                static_cast<GLsizei>(command.indexCount),
                GL_UNSIGNED_INT,
                offsetPtr);
        }
    }

    restoreGlState(*_gl, savedState);
}

bool OpenGLBackend::initializeResources() {
    if (_gl == nullptr || !_gl->load()) {
        return false;
    }

    const SavedGlState savedState = captureGlState(*_gl);

    const GLuint vertexShader = compileGlShader(
        *_gl,
        gl::kVertexShader,
        shader::kOpenGLUIVertexShader);
    const GLuint fragmentShader = compileGlShader(
        *_gl,
        gl::kFragmentShader,
        shader::kOpenGLUIFragmentShader);
    if (vertexShader == 0 || fragmentShader == 0) {
        if (vertexShader != 0) {
            _gl->deleteShader(vertexShader);
        }
        if (fragmentShader != 0) {
            _gl->deleteShader(fragmentShader);
        }
        restoreGlState(*_gl, savedState);
        return false;
    }

    _shaderProgram = _gl->createProgram();
    _gl->attachShader(_shaderProgram, vertexShader);
    _gl->attachShader(_shaderProgram, fragmentShader);
    _gl->linkProgram(_shaderProgram);
    _gl->detachShader(_shaderProgram, vertexShader);
    _gl->detachShader(_shaderProgram, fragmentShader);
    _gl->deleteShader(vertexShader);
    _gl->deleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    _gl->getProgramiv(_shaderProgram, gl::kLinkStatus, &linked);
    if (linked != GL_TRUE) {
        _gl->deleteProgram(_shaderProgram);
        _shaderProgram = 0;
        restoreGlState(*_gl, savedState);
        return false;
    }

    _viewportUniform = _gl->getUniformLocation(_shaderProgram, "uViewportSize");
    _textureUniform = _gl->getUniformLocation(_shaderProgram, "uTexture");

    _gl->genVertexArrays(1, &_vertexArray);
    _gl->genBuffers(1, &_vertexBuffer);
    _gl->genBuffers(1, &_indexBuffer);

    _gl->bindVertexArray(_vertexArray);
    _gl->bindBuffer(gl::kArrayBuffer, _vertexBuffer);
    _gl->bindBuffer(gl::kElementArrayBuffer, _indexBuffer);

    constexpr GLsizei stride = static_cast<GLsizei>(sizeof(DrawVertex));
    _gl->enableVertexAttribArray(0);
    _gl->vertexAttribPointer(
        0,
        2,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, position)));

    _gl->enableVertexAttribArray(1);
    _gl->vertexAttribPointer(
        1,
        2,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, uv)));

    _gl->enableVertexAttribArray(2);
    _gl->vertexAttribPointer(
        2,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, primaryColor)));

    _gl->enableVertexAttribArray(3);
    _gl->vertexAttribPointer(
        3,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, secondaryColor)));

    _gl->enableVertexAttribArray(4);
    _gl->vertexAttribPointer(
        4,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, borderColor)));

    _gl->enableVertexAttribArray(5);
    _gl->vertexAttribPointer(
        5,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, localPosition)));

    _gl->enableVertexAttribArray(6);
    _gl->vertexAttribPointer(
        6,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, cornerRadii)));

    _gl->enableVertexAttribArray(7);
    _gl->vertexAttribPointer(
        7,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(offsetof(DrawVertex, borderWidth)));

    const uint8_t whitePixel[4] = {255, 255, 255, 255};
    glGenTextures(1, &_whiteTexture);
    glBindTexture(GL_TEXTURE_2D, _whiteTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(gl::kClampToEdge));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(gl::kClampToEdge));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);

    restoreGlState(*_gl, savedState);
    return true;
}

void OpenGLBackend::releaseResources() {
    if (!_isInitialized || _gl == nullptr) {
        return;
    }

    if (_fontAtlasTexture != 0) {
        glDeleteTextures(1, &_fontAtlasTexture);
        _fontAtlasTexture = 0;
    }
    if (_whiteTexture != 0) {
        glDeleteTextures(1, &_whiteTexture);
        _whiteTexture = 0;
    }
    if (_indexBuffer != 0) {
        _gl->deleteBuffers(1, &_indexBuffer);
        _indexBuffer = 0;
    }
    if (_vertexBuffer != 0) {
        _gl->deleteBuffers(1, &_vertexBuffer);
        _vertexBuffer = 0;
    }
    if (_vertexArray != 0) {
        _gl->deleteVertexArrays(1, &_vertexArray);
        _vertexArray = 0;
    }
    if (_shaderProgram != 0) {
        _gl->deleteProgram(_shaderProgram);
        _shaderProgram = 0;
    }

    _isInitialized = false;
}

void OpenGLBackend::syncFontAtlasTexture() {
    const FontAtlas& atlas = _context.fontAtlas();
    if (atlas.revision() == _uploadedAtlasRevision && _fontAtlasTexture != 0) {
        return;
    }

    if (_fontAtlasTexture == 0) {
        glGenTextures(1, &_fontAtlasTexture);
    }

    glBindTexture(GL_TEXTURE_2D, _fontAtlasTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(gl::kClampToEdge));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(gl::kClampToEdge));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    const int width = atlas.atlasWidth();
    const int height = atlas.atlasHeight();
    const auto pixels = atlas.pixelsRgba8();

    if (width != _uploadedAtlasWidth || height != _uploadedAtlasHeight) {
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RGBA,
            width,
            height,
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixels.data());
        _uploadedAtlasWidth = width;
        _uploadedAtlasHeight = height;
    } else {
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            width,
            height,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixels.data());
    }

    _uploadedAtlasRevision = atlas.revision();
}

}
