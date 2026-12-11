#include "OpenGL/OpenGLBackend.h"

#include "OpenGL/OpenGLFunctions.h"
#include "Shader/OpenGL/EffectFrag.h"
#include "Shader/OpenGL/EffectVert.h"
#include "Shader/OpenGL/UIFrag.h"
#include "Shader/OpenGL/UIVert.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace holo {
namespace {
constexpr float kMinBlurRadius = 0.01f;
constexpr float kBlurHaloFactor = 2.0f;

struct EffectVertex {
    Vec2 position;
    Vec2 uv;
};

struct SavedGlState {
    GLint lastActiveTexture = 0;
    GLint lastProgram = 0;
    GLint lastTexture = 0;
    GLint lastArrayBuffer = 0;
    GLint lastVertexArray = 0;
    GLint lastDrawFramebuffer = 0;
    GLint lastReadFramebuffer = 0;
    GLint lastUnpackAlignment = 4;
    GLint lastViewport[4]{};
    GLint lastScissorBox[4]{};
    GLfloat lastClearColorFloat[4]{};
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
    glGetIntegerv(gl::kDrawFramebufferBinding, &state.lastDrawFramebuffer);
    glGetIntegerv(gl::kReadFramebufferBinding, &state.lastReadFramebuffer);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &state.lastUnpackAlignment);
    glGetIntegerv(GL_VIEWPORT, state.lastViewport);
    glGetIntegerv(GL_SCISSOR_BOX, state.lastScissorBox);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, state.lastClearColorFloat);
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
    funcs.bindFramebuffer(gl::kDrawFramebuffer, static_cast<GLuint>(state.lastDrawFramebuffer));
    funcs.bindFramebuffer(gl::kReadFramebuffer, static_cast<GLuint>(state.lastReadFramebuffer));
    funcs.useProgram(static_cast<GLuint>(state.lastProgram));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(state.lastTexture));
    funcs.activeTexture(static_cast<GLenum>(state.lastActiveTexture));
    funcs.bindVertexArray(static_cast<GLuint>(state.lastVertexArray));
    funcs.bindBuffer(gl::kArrayBuffer, static_cast<GLuint>(state.lastArrayBuffer));
    glPixelStorei(GL_UNPACK_ALIGNMENT, state.lastUnpackAlignment);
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

    glClearColor(
        state.lastClearColorFloat[0],
        state.lastClearColorFloat[1],
        state.lastClearColorFloat[2],
        state.lastClearColorFloat[3]);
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

GLuint linkGlProgram(
    const gl::OpenGLFunctions& funcs,
    const char* vertSource,
    const char* fragSource) {
    const GLuint vs = compileGlShader(funcs, gl::kVertexShader, vertSource);
    const GLuint fs = compileGlShader(funcs, gl::kFragmentShader, fragSource);
    if (vs == 0 || fs == 0) {
        if (vs != 0) {
            funcs.deleteShader(vs);
        }
        if (fs != 0) {
            funcs.deleteShader(fs);
        }
        return 0;
    }

    const GLuint prog = funcs.createProgram();
    funcs.attachShader(prog, vs);
    funcs.attachShader(prog, fs);
    funcs.linkProgram(prog);
    funcs.detachShader(prog, vs);
    funcs.detachShader(prog, fs);
    funcs.deleteShader(vs);
    funcs.deleteShader(fs);

    GLint linked = GL_FALSE;
    funcs.getProgramiv(prog, gl::kLinkStatus, &linked);
    if (linked != GL_TRUE) {
        funcs.deleteProgram(prog);
        return 0;
    }
    return prog;
}

bool applyScissorRect(const Rect& clipRect, int viewportWidth, int viewportHeight) {
    const int clipLeft = std::max(0, static_cast<int>(std::floor(clipRect.x)));
    const int clipTop = std::max(0, static_cast<int>(std::floor(clipRect.y)));
    const int clipRight = std::min(viewportWidth, static_cast<int>(std::ceil(clipRect.right())));
    const int clipBottom = std::min(viewportHeight, static_cast<int>(std::ceil(clipRect.bottom())));

    const int scissorWidth = clipRight - clipLeft;
    const int scissorHeight = clipBottom - clipTop;
    if (scissorWidth <= 0 || scissorHeight <= 0) {
        return false;
    }

    glScissor(clipLeft, viewportHeight - clipBottom, scissorWidth, scissorHeight);
    return true;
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

void OpenGLBackend::setBackdropTexture(TextureId textureId, bool bottomLeftOrigin) {
    _userBackdropTexture = textureId;
    _userBackdropBottomLeftOrigin = bottomLeftOrigin;
}

TextureId OpenGLBackend::createTextureRgba8(int width, int height, const uint8_t* pixels) {
    if (!_isInitialized || width <= 0 || height <= 0 || pixels == nullptr) {
        return kNoTexture;
    }

    GLint previousTexture = 0;
    GLint previousUnpack = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpack);

    GLuint texture = 0;
    glGenTextures(1, &texture);
    if (texture == 0) {
        return kNoTexture;
    }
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

    glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpack);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    _ownedUserTextures.push_back(texture);
    return static_cast<TextureId>(texture);
}

void OpenGLBackend::destroyTexture(TextureId textureId) {
    if (!_isInitialized || textureId == kNoTexture) {
        return;
    }

    const auto glTexture = static_cast<GLuint>(textureId);
    if (glTexture != 0 && glTexture != _whiteTexture && glTexture != _fontAtlasTexture) {
        glDeleteTextures(1, &glTexture);
        _ownedUserTextures.erase(
            std::remove(_ownedUserTextures.begin(), _ownedUserTextures.end(), glTexture),
            _ownedUserTextures.end());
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

    const int viewportWidth = static_cast<int>(std::lround(viewport.x));
    const int viewportHeight = static_cast<int>(std::lround(viewport.y));

    const auto vertices = drawList.vertices();
    const auto indices = drawList.indices();

    _gl->bindVertexArray(_vertexArray);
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

    const uint32_t rootFbo = static_cast<uint32_t>(savedState.lastDrawFramebuffer);
    std::vector<ActiveLayer> layerStack;
    std::fill(_layerInUse.begin(), _layerInUse.end(), false);

    auto currentTargetFbo = [&]() -> uint32_t {
        if (layerStack.empty()) {
            return rootFbo;
        }
        return _layerPool[layerStack.back().targetIndex].fbo;
    };

    restoreUiPipeline(viewport, rootFbo);

    for (const DrawCommand& command : drawList.commands()) {
        if (command.kind == DrawCommandKind::PushLayer) {
            const size_t slot = acquireLayerTarget(viewportWidth, viewportHeight);
            if (slot == kInvalidSlot) {
                continue;
            }
            layerStack.push_back(ActiveLayer{slot, command.effect, command.clipRect});

            _gl->bindFramebuffer(gl::kFramebuffer, _layerPool[slot].fbo);
            glViewport(0, 0, viewportWidth, viewportHeight);
            glDisable(GL_SCISSOR_TEST);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST);
            restoreUiPipeline(viewport, _layerPool[slot].fbo);
            continue;
        }

        if (command.kind == DrawCommandKind::PopLayer) {
            if (layerStack.empty()) {
                continue;
            }
            const ActiveLayer finished = layerStack.back();
            layerStack.pop_back();
            const OffscreenTarget& layerTarget = _layerPool[finished.targetIndex];
            const Rect fullViewport(0.0f, 0.0f, viewport.x, viewport.y);
            const Rect compositeRegion = finished.params.bounds.isEmpty()
                ? fullViewport
                : finished.params.bounds.intersect(fullViewport);

            uint32_t compositeTexture = layerTarget.texture;
            if (finished.params.blurRadius > kMinBlurRadius && !compositeRegion.isEmpty()) {
                compositeTexture = runTwoPassBlur(
                    layerTarget.texture,
                    true,
                    compositeRegion,
                    finished.params.blurRadius,
                    viewportWidth,
                    viewportHeight);
            }

            const uint32_t dstFbo = currentTargetFbo();
            _gl->bindFramebuffer(gl::kFramebuffer, dstFbo);
            glViewport(0, 0, viewportWidth, viewportHeight);
            glEnable(GL_SCISSOR_TEST);

            if (!compositeRegion.isEmpty() &&
                applyScissorRect(finished.clipRect, viewportWidth, viewportHeight)) {
                glEnable(GL_BLEND);
                _gl->blendEquation(gl::kFuncAdd);
                _gl->blendFuncSeparate(
                    GL_ONE,
                    GL_ONE_MINUS_SRC_ALPHA,
                    GL_ONE,
                    GL_ONE_MINUS_SRC_ALPHA);

                _gl->useProgram(_effectProgram);
                _gl->uniform4f(_effectViewportUniform, viewport.x, viewport.y, 0.0f, 0.0f);
                _gl->uniform1i(_effectTextureUniform, 0);
                _gl->uniform4f(_effectModeAndStepUniform, 1.0f, 0.0f, 0.0f, 0.0f);
                _gl->uniform4f(
                    _effectColorAdjustUniform,
                    finished.params.brightness,
                    finished.params.grayscale,
                    finished.params.opacity,
                    0.0f);

                const float invW = 1.0f / viewport.x;
                const float invH = 1.0f / viewport.y;
                glBindTexture(GL_TEXTURE_2D, compositeTexture);
                drawEffectQuad(
                    compositeRegion,
                    Vec2(compositeRegion.x * invW, 1.0f - compositeRegion.y * invH),
                    Vec2(compositeRegion.right() * invW, 1.0f - compositeRegion.bottom() * invH),
                    viewportWidth,
                    viewportHeight);
            }

            _layerInUse[finished.targetIndex] = false;
            restoreUiPipeline(viewport, dstFbo);
            continue;
        }

        if (command.kind == DrawCommandKind::BackdropBlur) {
            const uint32_t dstFbo = currentTargetFbo();
            executeBackdropBlur(command, viewportWidth, viewportHeight, dstFbo, rootFbo);
            restoreUiPipeline(viewport, dstFbo);
            continue;
        }

        if (command.indexCount == 0) {
            continue;
        }

        if (!applyScissorRect(command.clipRect, viewportWidth, viewportHeight)) {
            continue;
        }

        GLuint textureHandle = _whiteTexture;
        if (command.textureId == kFontAtlasTexture) {
            textureHandle = _fontAtlasTexture != 0 ? _fontAtlasTexture : _whiteTexture;
        } else if (command.textureId != kNoTexture) {
            textureHandle = static_cast<GLuint>(command.textureId);
        }
        glBindTexture(GL_TEXTURE_2D, textureHandle);

        const auto indexByteOffset =
            static_cast<std::uintptr_t>(command.indexOffset) * sizeof(uint32_t);
        const void* offsetPtr = reinterpret_cast<const void*>(indexByteOffset);

        if (command.vertexOffset != 0) {
            if (_gl->drawElementsBaseVertex != nullptr) {
                _gl->drawElementsBaseVertex(
                    GL_TRIANGLES,
                    static_cast<GLsizei>(command.indexCount),
                    GL_UNSIGNED_INT,
                    offsetPtr,
                    static_cast<GLint>(command.vertexOffset));
            } else {
                bindUiVertexPointers(static_cast<size_t>(command.vertexOffset));
                glDrawElements(
                    GL_TRIANGLES,
                    static_cast<GLsizei>(command.indexCount),
                    GL_UNSIGNED_INT,
                    offsetPtr);
                bindUiVertexPointers(0);
            }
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

void OpenGLBackend::bindUiVertexPointers(size_t baseVertexOffset) {
    _gl->bindVertexArray(_vertexArray);
    _gl->bindBuffer(gl::kArrayBuffer, _vertexBuffer);
    constexpr GLsizei stride = static_cast<GLsizei>(sizeof(DrawVertex));
    const size_t baseBytes = baseVertexOffset * sizeof(DrawVertex);

    _gl->enableVertexAttribArray(0);
    _gl->vertexAttribPointer(
        0,
        2,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, position)));

    _gl->enableVertexAttribArray(1);
    _gl->vertexAttribPointer(
        1,
        2,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, uv)));

    _gl->enableVertexAttribArray(2);
    _gl->vertexAttribPointer(
        2,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, primaryColor)));

    _gl->enableVertexAttribArray(3);
    _gl->vertexAttribPointer(
        3,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, secondaryColor)));

    _gl->enableVertexAttribArray(4);
    _gl->vertexAttribPointer(
        4,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, borderColor)));

    _gl->enableVertexAttribArray(5);
    _gl->vertexAttribPointer(
        5,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, localPosition)));

    _gl->enableVertexAttribArray(6);
    _gl->vertexAttribPointer(
        6,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, cornerRadii)));

    _gl->enableVertexAttribArray(7);
    _gl->vertexAttribPointer(
        7,
        4,
        GL_FLOAT,
        GL_FALSE,
        stride,
        reinterpret_cast<const void*>(baseBytes + offsetof(DrawVertex, borderWidth)));
}

bool OpenGLBackend::ensureTargetSize(OffscreenTarget& target, int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (target.fbo != 0 && target.texture != 0 &&
        target.width == width && target.height == height) {
        return true;
    }

    if (target.texture == 0) {
        glGenTextures(1, &target.texture);
    }
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(gl::kClampToEdge));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(gl::kClampToEdge));
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    if (target.fbo == 0) {
        _gl->genFramebuffers(1, &target.fbo);
    }
    _gl->bindFramebuffer(gl::kFramebuffer, target.fbo);
    _gl->framebufferTexture2D(
        gl::kFramebuffer,
        gl::kColorAttachment0,
        GL_TEXTURE_2D,
        target.texture,
        0);

    if (_gl->checkFramebufferStatus(gl::kFramebuffer) != gl::kFramebufferComplete) {
        releaseOffscreenTarget(target);
        return false;
    }

    target.width = width;
    target.height = height;
    return true;
}

void OpenGLBackend::releaseOffscreenTarget(OffscreenTarget& target) {
    if (target.fbo != 0 && _gl != nullptr) {
        _gl->deleteFramebuffers(1, &target.fbo);
        target.fbo = 0;
    }
    if (target.texture != 0) {
        glDeleteTextures(1, &target.texture);
        target.texture = 0;
    }
    target.width = 0;
    target.height = 0;
}

size_t OpenGLBackend::acquireLayerTarget(int width, int height) {
    for (size_t i = 0; i < _layerPool.size(); i++) {
        if (!_layerInUse[i]) {
            if (!ensureTargetSize(_layerPool[i], width, height)) {
                return kInvalidSlot;
            }
            _layerInUse[i] = true;
            return i;
        }
    }

    OffscreenTarget created;
    if (!ensureTargetSize(created, width, height)) {
        return kInvalidSlot;
    }
    _layerPool.push_back(created);
    _layerInUse.push_back(true);
    return _layerPool.size() - 1;
}

void OpenGLBackend::executeBackdropBlur(
    const DrawCommand& command,
    int viewportWidth,
    int viewportHeight,
    uint32_t currentTargetFbo,
    uint32_t rootFbo) {
    const Rect& box = command.effect.bounds;
    if (box.isEmpty() || command.effect.blurRadius <= kMinBlurRadius) {
        return;
    }

    uint32_t sourceTex = 0;
    bool bottomLeftOrigin = true;

    if (_userBackdropTexture != kNoTexture && currentTargetFbo == rootFbo) {
        sourceTex = static_cast<GLuint>(_userBackdropTexture);
        bottomLeftOrigin = _userBackdropBottomLeftOrigin;
    } else {
        if (_backdropCopyTexture == 0) {
            glGenTextures(1, &_backdropCopyTexture);
        }
        glBindTexture(GL_TEXTURE_2D, _backdropCopyTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(gl::kClampToEdge));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(gl::kClampToEdge));

        if (_backdropCopyWidth != viewportWidth || _backdropCopyHeight != viewportHeight) {
            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                GL_RGBA,
                viewportWidth,
                viewportHeight,
                0,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                nullptr);
            _backdropCopyWidth = viewportWidth;
            _backdropCopyHeight = viewportHeight;
        }

        _gl->bindFramebuffer(gl::kReadFramebuffer, currentTargetFbo);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, viewportWidth, viewportHeight);
        sourceTex = _backdropCopyTexture;
        bottomLeftOrigin = true;
    }

    const float pad = std::ceil(command.effect.blurRadius * kBlurHaloFactor);
    const Rect paddedRegion = Rect(
        box.x - pad,
        box.y - pad,
        box.width + pad * 2.0f,
        box.height + pad * 2.0f).intersect(
            Rect(0.0f, 0.0f, static_cast<float>(viewportWidth), static_cast<float>(viewportHeight)));

    const uint32_t blurredTex = runTwoPassBlur(
        sourceTex,
        bottomLeftOrigin,
        paddedRegion,
        command.effect.blurRadius,
        viewportWidth,
        viewportHeight);

    _gl->bindFramebuffer(gl::kFramebuffer, currentTargetFbo);
    glViewport(0, 0, viewportWidth, viewportHeight);
    glEnable(GL_SCISSOR_TEST);
    if (!applyScissorRect(command.clipRect, viewportWidth, viewportHeight)) {
        return;
    }

    glEnable(GL_BLEND);
    _gl->blendEquation(gl::kFuncAdd);
    _gl->blendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    const float invW = 1.0f / static_cast<float>(viewportWidth);
    const float invH = 1.0f / static_cast<float>(viewportHeight);
    const Vec2 uvTopLeft(box.x * invW, 1.0f - box.y * invH);
    const Vec2 uvBottomRight(box.right() * invW, 1.0f - box.bottom() * invH);

    _gl->useProgram(_effectProgram);
    _gl->uniform4f(
        _effectViewportUniform,
        static_cast<float>(viewportWidth),
        static_cast<float>(viewportHeight),
        0.0f,
        0.0f);
    _gl->uniform1i(_effectTextureUniform, 0);
    _gl->uniform4f(_effectModeAndStepUniform, 1.0f, 0.0f, 0.0f, 0.0f);
    _gl->uniform4f(_effectColorAdjustUniform, 1.0f, 0.0f, 1.0f, 1.0f);
    _gl->uniform4f(
        _effectMaskBoxUniform,
        box.x + box.width * 0.5f,
        box.y + box.height * 0.5f,
        box.width * 0.5f,
        box.height * 0.5f);
    _gl->uniform4f(
        _effectMaskRadiiUniform,
        command.effect.radii.topLeft,
        command.effect.radii.topRight,
        command.effect.radii.bottomRight,
        command.effect.radii.bottomLeft);

    glBindTexture(GL_TEXTURE_2D, blurredTex);
    drawEffectQuad(box, uvTopLeft, uvBottomRight, viewportWidth, viewportHeight);
}

uint32_t OpenGLBackend::runTwoPassBlur(
    uint32_t sourceTexture,
    bool sourceBottomLeftOrigin,
    const Rect& region,
    float blurRadius,
    int viewportWidth,
    int viewportHeight) {
    if (!ensureTargetSize(_blurPing, viewportWidth, viewportHeight) ||
        !ensureTargetSize(_blurPong, viewportWidth, viewportHeight)) {
        return sourceTexture;
    }

    const float invW = 1.0f / static_cast<float>(viewportWidth);
    const float invH = 1.0f / static_cast<float>(viewportHeight);

    const Vec2 srcUvTopLeft = sourceBottomLeftOrigin
        ? Vec2(region.x * invW, 1.0f - region.y * invH)
        : Vec2(region.x * invW, region.y * invH);
    const Vec2 srcUvBottomRight = sourceBottomLeftOrigin
        ? Vec2(region.right() * invW, 1.0f - region.bottom() * invH)
        : Vec2(region.right() * invW, region.bottom() * invH);

    glDisable(GL_BLEND);
    _gl->useProgram(_effectProgram);
    _gl->uniform4f(
        _effectViewportUniform,
        static_cast<float>(viewportWidth),
        static_cast<float>(viewportHeight),
        0.0f,
        0.0f);
    _gl->uniform1i(_effectTextureUniform, 0);

    _gl->bindFramebuffer(gl::kFramebuffer, _blurPing.fbo);
    glViewport(0, 0, viewportWidth, viewportHeight);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    if (applyScissorRect(region, viewportWidth, viewportHeight)) {
        _gl->uniform4f(_effectModeAndStepUniform, 0.0f, invW, 0.0f, blurRadius);
        glBindTexture(GL_TEXTURE_2D, sourceTexture);
        drawEffectQuad(region, srcUvTopLeft, srcUvBottomRight, viewportWidth, viewportHeight);
    }

    const Vec2 fboUvTopLeft(region.x * invW, 1.0f - region.y * invH);
    const Vec2 fboUvBottomRight(region.right() * invW, 1.0f - region.bottom() * invH);

    _gl->bindFramebuffer(gl::kFramebuffer, _blurPong.fbo);
    glViewport(0, 0, viewportWidth, viewportHeight);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    if (applyScissorRect(region, viewportWidth, viewportHeight)) {
        _gl->uniform4f(_effectModeAndStepUniform, 0.0f, 0.0f, invH, blurRadius);
        glBindTexture(GL_TEXTURE_2D, _blurPing.texture);
        drawEffectQuad(region, fboUvTopLeft, fboUvBottomRight, viewportWidth, viewportHeight);
    }

    return _blurPong.texture;
}

void OpenGLBackend::drawEffectQuad(
    const Rect& screenRect,
    const Vec2& uvTopLeft,
    const Vec2& uvBottomRight,
    int viewportWidth,
    int viewportHeight) {
    if (viewportWidth <= 0 || viewportHeight <= 0 || screenRect.isEmpty()) {
        return;
    }

    const float x0 = screenRect.x;
    const float y0 = screenRect.y;
    const float x1 = screenRect.right();
    const float y1 = screenRect.bottom();

    const EffectVertex quad[6] = {
        {Vec2(x0, y0), Vec2(uvTopLeft.x, uvTopLeft.y)},
        {Vec2(x1, y0), Vec2(uvBottomRight.x, uvTopLeft.y)},
        {Vec2(x1, y1), Vec2(uvBottomRight.x, uvBottomRight.y)},
        {Vec2(x0, y0), Vec2(uvTopLeft.x, uvTopLeft.y)},
        {Vec2(x1, y1), Vec2(uvBottomRight.x, uvBottomRight.y)},
        {Vec2(x0, y1), Vec2(uvTopLeft.x, uvBottomRight.y)}
    };

    _gl->bindVertexArray(_effectVertexArray);
    _gl->bindBuffer(gl::kArrayBuffer, _effectVertexBuffer);
    _gl->bufferData(
        gl::kArrayBuffer,
        static_cast<gl::GLsizeiptr>(sizeof(quad)),
        quad,
        gl::kStreamDraw);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void OpenGLBackend::restoreUiPipeline(const Vec2& viewport, uint32_t targetFbo) {
    const GLsizei viewportWidth = static_cast<GLsizei>(std::lround(viewport.x));
    const GLsizei viewportHeight = static_cast<GLsizei>(std::lround(viewport.y));

    _gl->bindFramebuffer(gl::kFramebuffer, targetFbo);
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
}

bool OpenGLBackend::initializeResources() {
    if (_gl == nullptr || !_gl->load()) {
        return false;
    }

    const SavedGlState savedState = captureGlState(*_gl);

    _shaderProgram = linkGlProgram(
        *_gl,
        shader::kOpenGLUIVertexShader,
        shader::kOpenGLUIFragmentShader);
    _effectProgram = linkGlProgram(
        *_gl,
        shader::kOpenGLEffectVertexShader,
        shader::kOpenGLEffectFragmentShader);

    if (_shaderProgram == 0 || _effectProgram == 0) {
        if (_shaderProgram != 0) {
            _gl->deleteProgram(_shaderProgram);
            _shaderProgram = 0;
        }
        if (_effectProgram != 0) {
            _gl->deleteProgram(_effectProgram);
            _effectProgram = 0;
        }
        restoreGlState(*_gl, savedState);
        return false;
    }

    _viewportUniform = _gl->getUniformLocation(_shaderProgram, "UiRootConstants.uViewportSize");
    _textureUniform = _gl->getUniformLocation(_shaderProgram, "uTexture");

    _effectViewportUniform = _gl->getUniformLocation(_effectProgram, "EffectRootConstants.uViewportAndPad");
    _effectTextureUniform = _gl->getUniformLocation(_effectProgram, "uTexture");
    _effectModeAndStepUniform = _gl->getUniformLocation(_effectProgram, "EffectRootConstants.uEffectModeAndStep");
    _effectColorAdjustUniform = _gl->getUniformLocation(_effectProgram, "EffectRootConstants.uColorAdjust");
    _effectMaskBoxUniform = _gl->getUniformLocation(_effectProgram, "EffectRootConstants.uMaskBox");
    _effectMaskRadiiUniform = _gl->getUniformLocation(_effectProgram, "EffectRootConstants.uMaskRadii");

    _gl->genVertexArrays(1, &_vertexArray);
    _gl->genBuffers(1, &_vertexBuffer);
    _gl->genBuffers(1, &_indexBuffer);

    _gl->bindVertexArray(_vertexArray);
    _gl->bindBuffer(gl::kArrayBuffer, _vertexBuffer);
    _gl->bindBuffer(gl::kElementArrayBuffer, _indexBuffer);
    bindUiVertexPointers(0);

    _gl->genVertexArrays(1, &_effectVertexArray);
    _gl->genBuffers(1, &_effectVertexBuffer);
    _gl->bindVertexArray(_effectVertexArray);
    _gl->bindBuffer(gl::kArrayBuffer, _effectVertexBuffer);
    constexpr GLsizei effectStride = static_cast<GLsizei>(sizeof(EffectVertex));
    _gl->enableVertexAttribArray(0);
    _gl->vertexAttribPointer(
        0,
        2,
        GL_FLOAT,
        GL_FALSE,
        effectStride,
        reinterpret_cast<const void*>(offsetof(EffectVertex, position)));
    _gl->enableVertexAttribArray(1);
    _gl->vertexAttribPointer(
        1,
        2,
        GL_FLOAT,
        GL_FALSE,
        effectStride,
        reinterpret_cast<const void*>(offsetof(EffectVertex, uv)));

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

    if (!_ownedUserTextures.empty()) {
        glDeleteTextures(static_cast<GLsizei>(_ownedUserTextures.size()), _ownedUserTextures.data());
        _ownedUserTextures.clear();
    }

    for (OffscreenTarget& target : _layerPool) {
        releaseOffscreenTarget(target);
    }
    _layerPool.clear();
    _layerInUse.clear();
    releaseOffscreenTarget(_blurPing);
    releaseOffscreenTarget(_blurPong);

    if (_backdropCopyTexture != 0) {
        glDeleteTextures(1, &_backdropCopyTexture);
        _backdropCopyTexture = 0;
    }
    if (_fontAtlasTexture != 0) {
        glDeleteTextures(1, &_fontAtlasTexture);
        _fontAtlasTexture = 0;
    }
    if (_whiteTexture != 0) {
        glDeleteTextures(1, &_whiteTexture);
        _whiteTexture = 0;
    }
    if (_effectVertexBuffer != 0) {
        _gl->deleteBuffers(1, &_effectVertexBuffer);
        _effectVertexBuffer = 0;
    }
    if (_effectVertexArray != 0) {
        _gl->deleteVertexArrays(1, &_effectVertexArray);
        _effectVertexArray = 0;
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
    if (_effectProgram != 0) {
        _gl->deleteProgram(_effectProgram);
        _effectProgram = 0;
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
