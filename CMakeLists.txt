cmake_minimum_required(VERSION 3.21)
project(HoloUI VERSION 0.1.0 LANGUAGES CXX)

set(HOLO_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/Generated")
file(MAKE_DIRECTORY "${HOLO_GENERATED_INCLUDE_DIR}")

function(holo_embed_shader SHADER_REL_PATH CONSTANT_NAME HEADER_REL_PATH)
    set(SHADER_SOURCE_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL_PATH}")
    set(GENERATED_HEADER_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SHADER_SOURCE_FILE}")

    file(READ "${SHADER_SOURCE_FILE}" SHADER_HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " SHADER_BYTE_LIST "${SHADER_HEX}")

    get_filename_component(GENERATED_HEADER_DIR "${GENERATED_HEADER_FILE}" DIRECTORY)
    file(MAKE_DIRECTORY "${GENERATED_HEADER_DIR}")

    string(CONCAT HEADER_CONTENT
        "#pragma once\n\n"
        "namespace holo::shader {\n\n"
        "inline constexpr char ${CONSTANT_NAME}[] = {\n"
        "    ${SHADER_BYTE_LIST}0x00\n"
        "};\n\n"
        "}\n"
    )
    file(WRITE "${GENERATED_HEADER_FILE}" "${HEADER_CONTENT}")
endfunction()

set(HOLO_CORE_SOURCES
    Source/Core/Context.cpp
    Source/Drawing/Brush.cpp
    Source/Drawing/Color.cpp
    Source/Drawing/DrawList.cpp
    Source/Input/InputState.cpp
    Source/Layout/LayoutEngine.cpp
    Source/Motion/Easing.cpp
    Source/Motion/MotionEngine.cpp
    Source/Style/ComputedStyle.cpp
    Source/Style/LayoutTypes.cpp
    Source/Style/Length.cpp
    Source/Style/Style.cpp
    Source/Style/StyleStore.cpp
    Source/Style/StyleToken.cpp
    Source/Text/EmbeddedFont.cpp
    Source/Text/FontAtlas.cpp
    Source/Text/TextLayout.cpp
    Source/Text/TrueTypeFont.cpp
    Source/Text/Utf8.cpp
    Source/Widgets/Widgets.cpp
)

set(HOLO_BACKEND_SOURCES "")
set(HOLO_BACKEND_LIBS "")
set(HOLO_BACKEND_DEFS "")

if(WIN32)
    list(APPEND HOLO_BACKEND_DEFS
        HOLO_PLATFORM_WINDOWS
        HOLO_HAS_OPENGL
        HOLO_HAS_VULKAN
        HOLO_HAS_D3D11
        HOLO_HAS_D3D12
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/OpenGL/OpenGLBackend.cpp")
        find_package(OpenGL REQUIRED)
        holo_embed_shader(
            "Source/Shader/OpenGL/UI.vert"
            "kOpenGLUIVertexShader"
            "Shader/OpenGL/UIVert.h"
        )
        holo_embed_shader(
            "Source/Shader/OpenGL/UI.frag"
            "kOpenGLUIFragmentShader"
            "Shader/OpenGL/UIFrag.h"
        )
        holo_embed_shader(
            "Source/Shader/OpenGL/Effect.vert"
            "kOpenGLEffectVertexShader"
            "Shader/OpenGL/EffectVert.h"
        )
        holo_embed_shader(
            "Source/Shader/OpenGL/Effect.frag"
            "kOpenGLEffectFragmentShader"
            "Shader/OpenGL/EffectFrag.h"
        )
        list(APPEND HOLO_BACKEND_SOURCES
            Source/OpenGL/OpenGLBackend.cpp
            Source/OpenGL/OpenGLFunctions.cpp
        )
        list(APPEND HOLO_BACKEND_LIBS OpenGL::GL)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Vulkan/VulkanBackend.cpp")
        find_package(Vulkan REQUIRED)
        list(APPEND HOLO_BACKEND_SOURCES Source/Vulkan/VulkanBackend.cpp)
        list(APPEND HOLO_BACKEND_LIBS Vulkan::Vulkan)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/D3D11/D3D11Backend.cpp")
        list(APPEND HOLO_BACKEND_SOURCES Source/D3D11/D3D11Backend.cpp)
        list(APPEND HOLO_BACKEND_LIBS d3d11 dxgi d3dcompiler)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/D3D12/D3D12Backend.cpp")
        list(APPEND HOLO_BACKEND_SOURCES Source/D3D12/D3D12Backend.cpp)
        list(APPEND HOLO_BACKEND_LIBS d3d12 dxgi d3dcompiler)
    endif()
elseif(UNIX AND NOT APPLE)
    list(APPEND HOLO_BACKEND_DEFS HOLO_PLATFORM_LINUX HOLO_HAS_OPENGL HOLO_HAS_VULKAN)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/OpenGL/OpenGLBackend.cpp")
        find_package(OpenGL REQUIRED)
        holo_embed_shader(
            "Source/Shader/OpenGL/UI.vert"
            "kOpenGLUIVertexShader"
            "Shader/OpenGL/UIVert.h"
        )
        holo_embed_shader(
            "Source/Shader/OpenGL/UI.frag"
            "kOpenGLUIFragmentShader"
            "Shader/OpenGL/UIFrag.h"
        )
        holo_embed_shader(
            "Source/Shader/OpenGL/Effect.vert"
            "kOpenGLEffectVertexShader"
            "Shader/OpenGL/EffectVert.h"
        )
        holo_embed_shader(
            "Source/Shader/OpenGL/Effect.frag"
            "kOpenGLEffectFragmentShader"
            "Shader/OpenGL/EffectFrag.h"
        )
        list(APPEND HOLO_BACKEND_SOURCES
            Source/OpenGL/OpenGLBackend.cpp
            Source/OpenGL/OpenGLFunctions.cpp
        )
        list(APPEND HOLO_BACKEND_LIBS OpenGL::GL)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Vulkan/VulkanBackend.cpp")
        find_package(Vulkan REQUIRED)
        list(APPEND HOLO_BACKEND_SOURCES Source/Vulkan/VulkanBackend.cpp)
        list(APPEND HOLO_BACKEND_LIBS Vulkan::Vulkan)
    endif()
endif()

add_library(HoloUI STATIC
    ${HOLO_CORE_SOURCES}
    ${HOLO_BACKEND_SOURCES}
)

add_library(holo::HoloUI ALIAS HoloUI)

target_compile_features(HoloUI PUBLIC cxx_std_20)
set_target_properties(HoloUI PROPERTIES CXX_EXTENSIONS OFF)

target_include_directories(HoloUI
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source
    PRIVATE ${HOLO_GENERATED_INCLUDE_DIR}
)

if(HOLO_BACKEND_DEFS)
    target_compile_definitions(HoloUI PUBLIC ${HOLO_BACKEND_DEFS})
endif()

if(HOLO_BACKEND_LIBS)
    target_link_libraries(HoloUI PUBLIC ${HOLO_BACKEND_LIBS})
endif()

if(MSVC)
    target_compile_options(HoloUI PRIVATE /W4 /WX /permissive- /EHsc)
else()
    target_compile_options(HoloUI PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(PROJECT_IS_TOP_LEVEL)
    add_executable(HoloDemo main.cpp)
    target_link_libraries(HoloDemo PRIVATE HoloUI)
    if(WIN32)
        target_link_libraries(HoloDemo PRIVATE user32 gdi32)
    elseif(UNIX AND NOT APPLE)
        find_package(X11 REQUIRED)
        target_link_libraries(HoloDemo PRIVATE ${X11_LIBRARIES})
        target_include_directories(HoloDemo PRIVATE ${X11_INCLUDE_DIR})
    endif()
    set_target_properties(HoloDemo PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(HoloDemo PRIVATE /W4 /WX /permissive- /EHsc)
    else()
        target_compile_options(HoloDemo PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()

    enable_testing()

    file(GLOB_RECURSE HOLO_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*Tests.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/Tests/TestMain.cpp"
    )

    if(HOLO_TEST_SOURCES)
        add_executable(HoloTests ${HOLO_TEST_SOURCES})
        target_link_libraries(HoloTests PRIVATE HoloUI)
        if(WIN32)
            target_link_libraries(HoloTests PRIVATE user32 gdi32)
        elseif(UNIX AND NOT APPLE)
            target_link_libraries(HoloTests PRIVATE ${X11_LIBRARIES})
            target_include_directories(HoloTests PRIVATE ${X11_INCLUDE_DIR})
        endif()
        target_include_directories(HoloTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Tests)
        set_target_properties(HoloTests PROPERTIES CXX_EXTENSIONS OFF)
        if(MSVC)
            target_compile_options(HoloTests PRIVATE /W4 /WX /permissive- /EHsc)
        else()
            target_compile_options(HoloTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
        endif()
        add_test(NAME HoloTests COMMAND HoloTests)
    endif()
endif()
