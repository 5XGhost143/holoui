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
    if (proc != nullptr && address != 1 && address != 2 && address != 3 &&
        address != static_cast<std::uintptr_t>(-1)) {
        return reinterpret_cast<void*>(proc);
    }
    HMODULE glModule = GetModuleHandleW(L"opengl32.dll");
    if (glModule != nullptr) {
        return reinterpret_cast<void*>(GetProcAddress(glModule, name));
    }
    return nullptr;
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
    bool isLoaded = true;
    isLoaded = loadRequired(activeTexture, "glActiveTexture") && isLoaded;
    isLoaded = loadRequired(attachShader, "glAttachShader") && isLoaded;
    isLoaded = loadRequired(bindBuffer, "glBindBuffer") && isLoaded;
    isLoaded = loadRequired(bindFramebuffer, "glBindFramebuffer") && isLoaded;
    isLoaded = loadRequired(bindVertexArray, "glBindVertexArray") && isLoaded;
    isLoaded = loadRequired(blendEquation, "glBlendEquation") && isLoaded;
    isLoaded = loadRequired(blendEquationSeparate, "glBlendEquationSeparate") && isLoaded;
    isLoaded = loadRequired(blendFuncSeparate, "glBlendFuncSeparate") && isLoaded;
    isLoaded = loadRequired(bufferData, "glBufferData") && isLoaded;
    isLoaded = loadRequired(checkFramebufferStatus, "glCheckFramebufferStatus") && isLoaded;
    isLoaded = loadRequired(compileShader, "glCompileShader") && isLoaded;
    isLoaded = loadRequired(createProgram, "glCreateProgram") && isLoaded;
    isLoaded = loadRequired(createShader, "glCreateShader") && isLoaded;
    isLoaded = loadRequired(deleteBuffers, "glDeleteBuffers") && isLoaded;
    isLoaded = loadRequired(deleteFramebuffers, "glDeleteFramebuffers") && isLoaded;
    isLoaded = loadRequired(deleteProgram, "glDeleteProgram") && isLoaded;
    isLoaded = loadRequired(deleteShader, "glDeleteShader") && isLoaded;
    isLoaded = loadRequired(deleteVertexArrays, "glDeleteVertexArrays") && isLoaded;
    isLoaded = loadRequired(detachShader, "glDetachShader") && isLoaded;
    drawElementsBaseVertex = reinterpret_cast<decltype(drawElementsBaseVertex)>(
        resolveGlProcedure("glDrawElementsBaseVertex"));
    isLoaded = loadRequired(enableVertexAttribArray, "glEnableVertexAttribArray") && isLoaded;
    isLoaded = loadRequired(framebufferTexture2D, "glFramebufferTexture2D") && isLoaded;
    isLoaded = loadRequired(genBuffers, "glGenBuffers") && isLoaded;
    isLoaded = loadRequired(genFramebuffers, "glGenFramebuffers") && isLoaded;
    isLoaded = loadRequired(genVertexArrays, "glGenVertexArrays") && isLoaded;
    isLoaded = loadRequired(getAttribLocation, "glGetAttribLocation") && isLoaded;
    isLoaded = loadRequired(getProgramiv, "glGetProgramiv") && isLoaded;
    isLoaded = loadRequired(getShaderiv, "glGetShaderiv") && isLoaded;
    isLoaded = loadRequired(getUniformLocation, "glGetUniformLocation") && isLoaded;
    isLoaded = loadRequired(linkProgram, "glLinkProgram") && isLoaded;
    isLoaded = loadRequired(shaderSource, "glShaderSource") && isLoaded;
    isLoaded = loadRequired(uniform1i, "glUniform1i") && isLoaded;
    isLoaded = loadRequired(uniform2f, "glUniform2f") && isLoaded;
    isLoaded = loadRequired(uniform4f, "glUniform4f") && isLoaded;
    isLoaded = loadRequired(useProgram, "glUseProgram") && isLoaded;
    isLoaded = loadRequired(vertexAttribPointer, "glVertexAttribPointer") && isLoaded;
    return isLoaded;
}
}
