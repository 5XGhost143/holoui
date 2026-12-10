#include "OpenGL/OpenGLFunctions.h"

#if !defined(_WIN32)
#include <GL/glx.h>
#endif

namespace holo::gl {

namespace {

void* resolveGlProcedure(const char* name) {
#if defined(_WIN32)
    PROC proc = wglGetProcAddress(name);
    const auto address = reinterpret_cast<std::uintptr_t>(proc);
    if (proc == nullptr || address == 1 || address == 2 || address == 3 ||
        address == static_cast<std::uintptr_t>(-1)) {
        return nullptr;
    }
    return reinterpret_cast<void*>(proc);
#else
    void (*proc)() = glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name));
    return reinterpret_cast<void*>(proc);
#endif
}

template <typename FnPtr>
bool loadRequired(FnPtr& target, const char* symbolName) {
    target = reinterpret_cast<FnPtr>(resolveGlProcedure(symbolName));
    return target != nullptr;
}

}

bool OpenGLFunctions::load() {
    bool ok = true;
    ok = loadRequired(activeTexture, "glActiveTexture") && ok;
    ok = loadRequired(attachShader, "glAttachShader") && ok;
    ok = loadRequired(bindBuffer, "glBindBuffer") && ok;
    ok = loadRequired(bindFramebuffer, "glBindFramebuffer") && ok;
    ok = loadRequired(bindVertexArray, "glBindVertexArray") && ok;
    ok = loadRequired(blendEquation, "glBlendEquation") && ok;
    ok = loadRequired(blendEquationSeparate, "glBlendEquationSeparate") && ok;
    ok = loadRequired(blendFuncSeparate, "glBlendFuncSeparate") && ok;
    ok = loadRequired(bufferData, "glBufferData") && ok;
    ok = loadRequired(checkFramebufferStatus, "glCheckFramebufferStatus") && ok;
    ok = loadRequired(compileShader, "glCompileShader") && ok;
    ok = loadRequired(createProgram, "glCreateProgram") && ok;
    ok = loadRequired(createShader, "glCreateShader") && ok;
    ok = loadRequired(deleteBuffers, "glDeleteBuffers") && ok;
    ok = loadRequired(deleteFramebuffers, "glDeleteFramebuffers") && ok;
    ok = loadRequired(deleteProgram, "glDeleteProgram") && ok;
    ok = loadRequired(deleteShader, "glDeleteShader") && ok;
    ok = loadRequired(deleteVertexArrays, "glDeleteVertexArrays") && ok;
    ok = loadRequired(detachShader, "glDetachShader") && ok;
    drawElementsBaseVertex = reinterpret_cast<decltype(drawElementsBaseVertex)>(
        resolveGlProcedure("glDrawElementsBaseVertex"));
    ok = loadRequired(enableVertexAttribArray, "glEnableVertexAttribArray") && ok;
    ok = loadRequired(framebufferTexture2D, "glFramebufferTexture2D") && ok;
    ok = loadRequired(genBuffers, "glGenBuffers") && ok;
    ok = loadRequired(genFramebuffers, "glGenFramebuffers") && ok;
    ok = loadRequired(genVertexArrays, "glGenVertexArrays") && ok;
    ok = loadRequired(getAttribLocation, "glGetAttribLocation") && ok;
    ok = loadRequired(getProgramiv, "glGetProgramiv") && ok;
    ok = loadRequired(getShaderiv, "glGetShaderiv") && ok;
    ok = loadRequired(getUniformLocation, "glGetUniformLocation") && ok;
    ok = loadRequired(linkProgram, "glLinkProgram") && ok;
    ok = loadRequired(shaderSource, "glShaderSource") && ok;
    ok = loadRequired(uniform1i, "glUniform1i") && ok;
    ok = loadRequired(uniform2f, "glUniform2f") && ok;
    ok = loadRequired(uniform4f, "glUniform4f") && ok;
    ok = loadRequired(useProgram, "glUseProgram") && ok;
    ok = loadRequired(vertexAttribPointer, "glVertexAttribPointer") && ok;
    return ok;
}

}
