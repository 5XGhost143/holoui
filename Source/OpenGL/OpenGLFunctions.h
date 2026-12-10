#pragma once

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <GL/gl.h>
#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
#define HOLO_GL_APIENTRY APIENTRY
#else
#define HOLO_GL_APIENTRY
#endif

namespace holo::gl {

using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
using GLintptr = std::ptrdiff_t;

inline constexpr GLenum kArrayBuffer = 0x8892;
inline constexpr GLenum kElementArrayBuffer = 0x8893;
inline constexpr GLenum kStreamDraw = 0x88E0;
inline constexpr GLenum kFragmentShader = 0x8B30;
inline constexpr GLenum kVertexShader = 0x8B31;
inline constexpr GLenum kCompileStatus = 0x8B81;
inline constexpr GLenum kLinkStatus = 0x8B82;
inline constexpr GLenum kActiveTexture = 0x84E0;
inline constexpr GLenum kTexture0 = 0x84C0;
inline constexpr GLenum kCurrentProgram = 0x8B8D;
inline constexpr GLenum kVertexArrayBinding = 0x85B5;
inline constexpr GLenum kArrayBufferBinding = 0x8894;
inline constexpr GLenum kClampToEdge = 0x812F;
inline constexpr GLenum kFuncAdd = 0x8006;
inline constexpr GLenum kBlendDstRgb = 0x80C8;
inline constexpr GLenum kBlendSrcRgb = 0x80C9;
inline constexpr GLenum kBlendDstAlpha = 0x80CA;
inline constexpr GLenum kBlendSrcAlpha = 0x80CB;
inline constexpr GLenum kBlendEquationRgb = 0x8009;
inline constexpr GLenum kBlendEquationAlpha = 0x883D;
inline constexpr GLenum kFramebuffer = 0x8D40;
inline constexpr GLenum kReadFramebuffer = 0x8CA8;
inline constexpr GLenum kDrawFramebuffer = 0x8CA9;
inline constexpr GLenum kDrawFramebufferBinding = 0x8CA6;
inline constexpr GLenum kReadFramebufferBinding = 0x8CAA;
inline constexpr GLenum kColorAttachment0 = 0x8CE0;
inline constexpr GLenum kFramebufferComplete = 0x8CD5;

struct OpenGLFunctions {
    void (HOLO_GL_APIENTRY* activeTexture)(GLenum texture) = nullptr;
    void (HOLO_GL_APIENTRY* attachShader)(GLuint program, GLuint shader) = nullptr;
    void (HOLO_GL_APIENTRY* bindBuffer)(GLenum target, GLuint buffer) = nullptr;
    void (HOLO_GL_APIENTRY* bindFramebuffer)(GLenum target, GLuint framebuffer) = nullptr;
    void (HOLO_GL_APIENTRY* bindVertexArray)(GLuint array) = nullptr;
    void (HOLO_GL_APIENTRY* blendEquation)(GLenum mode) = nullptr;
    void (HOLO_GL_APIENTRY* blendEquationSeparate)(GLenum modeRGB, GLenum modeAlpha) = nullptr;
    void (HOLO_GL_APIENTRY* blendFuncSeparate)(
        GLenum sfactorRGB,
        GLenum dfactorRGB,
        GLenum sfactorAlpha,
        GLenum dfactorAlpha) = nullptr;
    void (HOLO_GL_APIENTRY* bufferData)(
        GLenum target,
        GLsizeiptr size,
        const void* data,
        GLenum usage) = nullptr;
    GLenum (HOLO_GL_APIENTRY* checkFramebufferStatus)(GLenum target) = nullptr;
    void (HOLO_GL_APIENTRY* compileShader)(GLuint shader) = nullptr;
    GLuint (HOLO_GL_APIENTRY* createProgram)() = nullptr;
    GLuint (HOLO_GL_APIENTRY* createShader)(GLenum type) = nullptr;
    void (HOLO_GL_APIENTRY* deleteBuffers)(GLsizei n, const GLuint* buffers) = nullptr;
    void (HOLO_GL_APIENTRY* deleteFramebuffers)(GLsizei n, const GLuint* framebuffers) = nullptr;
    void (HOLO_GL_APIENTRY* deleteProgram)(GLuint program) = nullptr;
    void (HOLO_GL_APIENTRY* deleteShader)(GLuint shader) = nullptr;
    void (HOLO_GL_APIENTRY* deleteVertexArrays)(GLsizei n, const GLuint* arrays) = nullptr;
    void (HOLO_GL_APIENTRY* detachShader)(GLuint program, GLuint shader) = nullptr;
    void (HOLO_GL_APIENTRY* drawElementsBaseVertex)(
        GLenum mode,
        GLsizei count,
        GLenum type,
        const void* indices,
        GLint basevertex) = nullptr;
    void (HOLO_GL_APIENTRY* enableVertexAttribArray)(GLuint index) = nullptr;
    void (HOLO_GL_APIENTRY* framebufferTexture2D)(
        GLenum target,
        GLenum attachment,
        GLenum textarget,
        GLuint texture,
        GLint level) = nullptr;
    void (HOLO_GL_APIENTRY* genBuffers)(GLsizei n, GLuint* buffers) = nullptr;
    void (HOLO_GL_APIENTRY* genFramebuffers)(GLsizei n, GLuint* framebuffers) = nullptr;
    void (HOLO_GL_APIENTRY* genVertexArrays)(GLsizei n, GLuint* arrays) = nullptr;
    GLint (HOLO_GL_APIENTRY* getAttribLocation)(GLuint program, const GLchar* name) = nullptr;
    void (HOLO_GL_APIENTRY* getProgramiv)(GLuint program, GLenum pname, GLint* params) = nullptr;
    void (HOLO_GL_APIENTRY* getShaderiv)(GLuint shader, GLenum pname, GLint* params) = nullptr;
    GLint (HOLO_GL_APIENTRY* getUniformLocation)(GLuint program, const GLchar* name) = nullptr;
    void (HOLO_GL_APIENTRY* linkProgram)(GLuint program) = nullptr;
    void (HOLO_GL_APIENTRY* shaderSource)(
        GLuint shader,
        GLsizei count,
        const GLchar* const* string,
        const GLint* length) = nullptr;
    void (HOLO_GL_APIENTRY* uniform1i)(GLint location, GLint v0) = nullptr;
    void (HOLO_GL_APIENTRY* uniform2f)(GLint location, GLfloat v0, GLfloat v1) = nullptr;
    void (HOLO_GL_APIENTRY* uniform4f)(
        GLint location,
        GLfloat v0,
        GLfloat v1,
        GLfloat v2,
        GLfloat v3) = nullptr;
    void (HOLO_GL_APIENTRY* useProgram)(GLuint program) = nullptr;
    void (HOLO_GL_APIENTRY* vertexAttribPointer)(
        GLuint index,
        GLint size,
        GLenum type,
        GLboolean normalized,
        GLsizei stride,
        const void* pointer) = nullptr;

    bool load();
};

}
