cmake_minimum_required(VERSION 3.21)
project(HoloUI VERSION 0.1.0 LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(HOLO_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/Generated")
file(MAKE_DIRECTORY "${HOLO_GENERATED_INCLUDE_DIR}")

set(HOLO_GENERATED_SHADER_HEADERS "")

function(holo_compile_hlsl_to_glsl
    DXC_EXE SPIRV_CROSS_EXE SHADER_REL_PATH ENTRY_POINT PROFILE CONSTANT_NAME HEADER_REL_PATH)
    set(SRC_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL_PATH}")
    set(SPV_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}.spv")
    set(GLSL_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}.glsl")
    set(HDR_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}")
    get_filename_component(SPV_DIR "${SPV_FILE}" DIRECTORY)
    file(MAKE_DIRECTORY "${SPV_DIR}")

    if("${PROFILE}" MATCHES "^vs_")
        set(IO_DIR "out")
    else()
        set(IO_DIR "in")
    endif()

    add_custom_command(
        OUTPUT "${SPV_FILE}" "${GLSL_FILE}" "${HDR_FILE}"
        COMMAND "${DXC_EXE}" -spirv "-fspv-target-env=vulkan1.1" -O3 -T "${PROFILE}" -E "${ENTRY_POINT}"
            -DHOLO_TARGET_OPENGL -Fo "${SPV_FILE}" "${SRC_FILE}"
        COMMAND "${SPIRV_CROSS_EXE}" "${SPV_FILE}" --version 330 --no-es --no-420pack-extension
            --glsl-emit-ubo-as-plain-uniforms
            --rename-interface-variable "${IO_DIR}" 0 holo_v0
            --rename-interface-variable "${IO_DIR}" 1 holo_v1
            --rename-interface-variable "${IO_DIR}" 2 holo_v2
            --rename-interface-variable "${IO_DIR}" 3 holo_v3
            --rename-interface-variable "${IO_DIR}" 4 holo_v4
            --rename-interface-variable "${IO_DIR}" 5 holo_v5
            --rename-interface-variable "${IO_DIR}" 6 holo_v6
            --output "${GLSL_FILE}"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=${GLSL_FILE}"
            "-DOUTPUT_FILE=${HDR_FILE}"
            "-DARRAY_NAME=${CONSTANT_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_text.cmake"
        DEPENDS "${SRC_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_text.cmake"
        VERBATIM
    )

    set(UPDATED_LIST "${HOLO_GENERATED_SHADER_HEADERS}")
    list(APPEND UPDATED_LIST "${HDR_FILE}")
    set(HOLO_GENERATED_SHADER_HEADERS "${UPDATED_LIST}" PARENT_SCOPE)
endfunction()

function(holo_compile_hlsl_to_spirv DXC_EXE SHADER_REL_PATH ENTRY_POINT PROFILE ARRAY_NAME HEADER_REL_PATH)
    set(SRC_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL_PATH}")
    set(SPV_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}.spv")
    set(HDR_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}")
    get_filename_component(SPV_DIR "${SPV_FILE}" DIRECTORY)
    file(MAKE_DIRECTORY "${SPV_DIR}")

    add_custom_command(
        OUTPUT "${SPV_FILE}" "${HDR_FILE}"
        COMMAND "${DXC_EXE}" -spirv "-fspv-target-env=vulkan1.1" -O3 -T "${PROFILE}" -E "${ENTRY_POINT}"
            -DHOLO_TARGET_VULKAN -Fo "${SPV_FILE}" "${SRC_FILE}"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=${SPV_FILE}"
            "-DOUTPUT_FILE=${HDR_FILE}"
            "-DARRAY_NAME=${ARRAY_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_binary.cmake"
        DEPENDS "${SRC_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_binary.cmake"
        VERBATIM
    )

    set(UPDATED_LIST "${HOLO_GENERATED_SHADER_HEADERS}")
    list(APPEND UPDATED_LIST "${HDR_FILE}")
    set(HOLO_GENERATED_SHADER_HEADERS "${UPDATED_LIST}" PARENT_SCOPE)
endfunction()

function(holo_compile_hlsl_to_dxil DXC_EXE SHADER_REL_PATH ENTRY_POINT PROFILE ARRAY_NAME HEADER_REL_PATH)
    set(SRC_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL_PATH}")
    set(DXIL_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}.dxil")
    set(HDR_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}")
    get_filename_component(DXIL_DIR "${DXIL_FILE}" DIRECTORY)
    file(MAKE_DIRECTORY "${DXIL_DIR}")

    add_custom_command(
        OUTPUT "${DXIL_FILE}" "${HDR_FILE}"
        COMMAND "${DXC_EXE}" -O3 -T "${PROFILE}" -E "${ENTRY_POINT}"
            -DHOLO_TARGET_D3D12 -Fo "${DXIL_FILE}" "${SRC_FILE}"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=${DXIL_FILE}"
            "-DOUTPUT_FILE=${HDR_FILE}"
            "-DARRAY_NAME=${ARRAY_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_binary.cmake"
        DEPENDS "${SRC_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_binary.cmake"
        VERBATIM
    )

    set(UPDATED_LIST "${HOLO_GENERATED_SHADER_HEADERS}")
    list(APPEND UPDATED_LIST "${HDR_FILE}")
    set(HOLO_GENERATED_SHADER_HEADERS "${UPDATED_LIST}" PARENT_SCOPE)
endfunction()

function(holo_compile_hlsl_to_dxbc FXC_EXE SHADER_REL_PATH ENTRY_POINT PROFILE ARRAY_NAME HEADER_REL_PATH)
    set(SRC_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL_PATH}")
    set(DXBC_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}.dxbc")
    set(HDR_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}")
    get_filename_component(DXBC_DIR "${DXBC_FILE}" DIRECTORY)
    file(MAKE_DIRECTORY "${DXBC_DIR}")

    add_custom_command(
        OUTPUT "${DXBC_FILE}" "${HDR_FILE}"
        COMMAND "${FXC_EXE}" /nologo /O3 /T "${PROFILE}" /E "${ENTRY_POINT}" /D HOLO_TARGET_D3D11
            /Fo "${DXBC_FILE}" "${SRC_FILE}"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=${DXBC_FILE}"
            "-DOUTPUT_FILE=${HDR_FILE}"
            "-DARRAY_NAME=${ARRAY_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_binary.cmake"
        DEPENDS "${SRC_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_binary.cmake"
        VERBATIM
    )

    set(UPDATED_LIST "${HOLO_GENERATED_SHADER_HEADERS}")
    list(APPEND UPDATED_LIST "${HDR_FILE}")
    set(HOLO_GENERATED_SHADER_HEADERS "${UPDATED_LIST}" PARENT_SCOPE)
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

find_package(Vulkan REQUIRED)
get_filename_component(HOLO_VULKAN_BIN_DIR "${Vulkan_INCLUDE_DIR}/../Bin" ABSOLUTE)

find_program(HOLO_DXC_EXECUTABLE NAMES dxc HINTS "${HOLO_VULKAN_BIN_DIR}")
if(NOT HOLO_DXC_EXECUTABLE)
    message(FATAL_ERROR "dxc executable not found (install Vulkan SDK with dxc)")
endif()

find_program(HOLO_SPIRV_CROSS_EXECUTABLE NAMES spirv-cross HINTS "${HOLO_VULKAN_BIN_DIR}")
if(NOT HOLO_SPIRV_CROSS_EXECUTABLE)
    message(FATAL_ERROR "spirv-cross executable not found (install Vulkan SDK with spirv-cross)")
endif()

if(WIN32)
    list(APPEND HOLO_BACKEND_DEFS
        HOLO_PLATFORM_WINDOWS
        HOLO_HAS_OPENGL
        HOLO_HAS_VULKAN
        HOLO_HAS_D3D11
        HOLO_HAS_D3D12
    )

    find_package(OpenGL REQUIRED)
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/UI.hlsl" "vsMain" "vs_6_0" "kOpenGLUIVertexShader" "Shader/OpenGL/UIVert.h")
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/UI.hlsl" "psMain" "ps_6_0" "kOpenGLUIFragmentShader" "Shader/OpenGL/UIFrag.h")
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/Effect.hlsl" "vsMain" "vs_6_0" "kOpenGLEffectVertexShader" "Shader/OpenGL/EffectVert.h")
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/Effect.hlsl" "psMain" "ps_6_0" "kOpenGLEffectFragmentShader" "Shader/OpenGL/EffectFrag.h")
    list(APPEND HOLO_BACKEND_SOURCES
        Source/OpenGL/OpenGLBackend.cpp
        Source/OpenGL/OpenGLFunctions.cpp
    )
    list(APPEND HOLO_BACKEND_LIBS OpenGL::GL)

    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "vsMain" "vs_6_0" "kVulkanUIVertSpv" "Shader/Vulkan/UIVertSpv.h")
    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "psMain" "ps_6_0" "kVulkanUIFragSpv" "Shader/Vulkan/UIFragSpv.h")
    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "vsMain" "vs_6_0" "kVulkanEffectVertSpv" "Shader/Vulkan/EffectVertSpv.h")
    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "psMain" "ps_6_0" "kVulkanEffectFragSpv" "Shader/Vulkan/EffectFragSpv.h")
    list(APPEND HOLO_BACKEND_SOURCES Source/Vulkan/VulkanBackend.cpp)
    list(APPEND HOLO_BACKEND_LIBS Vulkan::Vulkan)

    file(GLOB HOLO_WINSDK_FXC_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/fxc.exe")
    list(SORT HOLO_WINSDK_FXC_CANDIDATES ORDER DESCENDING)
    find_program(HOLO_FXC_EXECUTABLE NAMES fxc HINTS ${HOLO_WINSDK_FXC_CANDIDATES})
    if(NOT HOLO_FXC_EXECUTABLE AND HOLO_WINSDK_FXC_CANDIDATES)
        list(GET HOLO_WINSDK_FXC_CANDIDATES 0 HOLO_FXC_EXECUTABLE)
    endif()
    if(NOT HOLO_FXC_EXECUTABLE)
        message(FATAL_ERROR "Windows SDK fxc.exe not found")
    endif()

    file(GLOB HOLO_WINSDK_DXC_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/dxc.exe")
    list(SORT HOLO_WINSDK_DXC_CANDIDATES ORDER DESCENDING)
    if(HOLO_WINSDK_DXC_CANDIDATES)
        list(GET HOLO_WINSDK_DXC_CANDIDATES 0 HOLO_D3D12_DXC_EXECUTABLE)
    else()
        set(HOLO_D3D12_DXC_EXECUTABLE "${HOLO_DXC_EXECUTABLE}")
    endif()

    holo_compile_hlsl_to_dxbc(
        "${HOLO_FXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "vsMain" "vs_5_0" "kD3D11UIVsDxbc" "Shader/D3D11/UIVsDxbc.h")
    holo_compile_hlsl_to_dxbc(
        "${HOLO_FXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "psMain" "ps_5_0" "kD3D11UIPsDxbc" "Shader/D3D11/UIPsDxbc.h")
    holo_compile_hlsl_to_dxbc(
        "${HOLO_FXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "vsMain" "vs_5_0" "kD3D11EffectVsDxbc" "Shader/D3D11/EffectVsDxbc.h")
    holo_compile_hlsl_to_dxbc(
        "${HOLO_FXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "psMain" "ps_5_0" "kD3D11EffectPsDxbc" "Shader/D3D11/EffectPsDxbc.h")
    list(APPEND HOLO_BACKEND_SOURCES Source/D3D11/D3D11Backend.cpp)
    list(APPEND HOLO_BACKEND_LIBS d3d11 dxgi)

    holo_compile_hlsl_to_dxil(
        "${HOLO_D3D12_DXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "vsMain" "vs_6_0" "kD3D12UIVsDxbc" "Shader/D3D12/UIVsDxbc.h")
    holo_compile_hlsl_to_dxil(
        "${HOLO_D3D12_DXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "psMain" "ps_6_0" "kD3D12UIPsDxbc" "Shader/D3D12/UIPsDxbc.h")
    holo_compile_hlsl_to_dxil(
        "${HOLO_D3D12_DXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "vsMain" "vs_6_0" "kD3D12EffectVsDxbc" "Shader/D3D12/EffectVsDxbc.h")
    holo_compile_hlsl_to_dxil(
        "${HOLO_D3D12_DXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "psMain" "ps_6_0" "kD3D12EffectPsDxbc" "Shader/D3D12/EffectPsDxbc.h")
    list(APPEND HOLO_BACKEND_SOURCES Source/D3D12/D3D12Backend.cpp)
    list(APPEND HOLO_BACKEND_LIBS d3d12 dxgi)
elseif(UNIX AND NOT APPLE)
    list(APPEND HOLO_BACKEND_DEFS HOLO_PLATFORM_LINUX HOLO_HAS_OPENGL HOLO_HAS_VULKAN)

    find_package(OpenGL REQUIRED)
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/UI.hlsl" "vsMain" "vs_6_0" "kOpenGLUIVertexShader" "Shader/OpenGL/UIVert.h")
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/UI.hlsl" "psMain" "ps_6_0" "kOpenGLUIFragmentShader" "Shader/OpenGL/UIFrag.h")
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/Effect.hlsl" "vsMain" "vs_6_0" "kOpenGLEffectVertexShader" "Shader/OpenGL/EffectVert.h")
    holo_compile_hlsl_to_glsl(
        "${HOLO_DXC_EXECUTABLE}" "${HOLO_SPIRV_CROSS_EXECUTABLE}"
        "Source/Shader/Effect.hlsl" "psMain" "ps_6_0" "kOpenGLEffectFragmentShader" "Shader/OpenGL/EffectFrag.h")
    list(APPEND HOLO_BACKEND_SOURCES
        Source/OpenGL/OpenGLBackend.cpp
        Source/OpenGL/OpenGLFunctions.cpp
    )
    list(APPEND HOLO_BACKEND_LIBS OpenGL::GL)

    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "vsMain" "vs_6_0" "kVulkanUIVertSpv" "Shader/Vulkan/UIVertSpv.h")
    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/UI.hlsl"
        "psMain" "ps_6_0" "kVulkanUIFragSpv" "Shader/Vulkan/UIFragSpv.h")
    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "vsMain" "vs_6_0" "kVulkanEffectVertSpv" "Shader/Vulkan/EffectVertSpv.h")
    holo_compile_hlsl_to_spirv(
        "${HOLO_DXC_EXECUTABLE}" "Source/Shader/Effect.hlsl"
        "psMain" "ps_6_0" "kVulkanEffectFragSpv" "Shader/Vulkan/EffectFragSpv.h")
    list(APPEND HOLO_BACKEND_SOURCES Source/Vulkan/VulkanBackend.cpp)
    list(APPEND HOLO_BACKEND_LIBS Vulkan::Vulkan)
endif()

add_library(HoloUI STATIC
    ${HOLO_CORE_SOURCES}
    ${HOLO_BACKEND_SOURCES}
    ${HOLO_GENERATED_SHADER_HEADERS}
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
    set(HOLO_WARNING_FLAGS /W4 /WX /permissive- /EHsc)
elseif(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(HOLO_WARNING_FLAGS -Wall -Wextra -Wpedantic -Werror -Wno-language-extension-token)
else()
    set(HOLO_WARNING_FLAGS -Wall -Wextra -Wpedantic -Werror)
endif()

target_compile_options(HoloUI PRIVATE ${HOLO_WARNING_FLAGS})

if(PROJECT_IS_TOP_LEVEL)
    if(UNIX AND NOT APPLE)
        find_package(X11 REQUIRED)
    endif()

    function(holo_add_example TARGET_NAME SOURCE_REL_PATH)
        add_executable(${TARGET_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_REL_PATH}")
        target_link_libraries(${TARGET_NAME} PRIVATE HoloUI)
        if(WIN32)
            target_link_libraries(${TARGET_NAME} PRIVATE user32 gdi32)
        elseif(UNIX AND NOT APPLE)
            target_link_libraries(${TARGET_NAME} PRIVATE ${X11_LIBRARIES})
            target_include_directories(${TARGET_NAME} PRIVATE ${X11_INCLUDE_DIR})
        endif()
        set_target_properties(${TARGET_NAME} PROPERTIES CXX_EXTENSIONS OFF)
        target_compile_options(${TARGET_NAME} PRIVATE ${HOLO_WARNING_FLAGS})
    endfunction()

    holo_add_example(HoloShowcase "examples/Showcase.cpp")
    holo_add_example(HoloExampleOpenGL "examples/OpenGLMinimal.cpp")
    holo_add_example(HoloExampleVulkan "examples/VulkanMinimal.cpp")
    if(WIN32)
        holo_add_example(HoloExampleD3D11 "examples/D3D11Minimal.cpp")
        holo_add_example(HoloExampleD3D12 "examples/D3D12Minimal.cpp")
    endif()

    enable_testing()

    add_test(NAME HoloExampleOpenGLSmoke COMMAND HoloExampleOpenGL --smoke-test)
    add_test(NAME HoloExampleVulkanSmoke COMMAND HoloExampleVulkan --smoke-test)
    add_test(NAME HoloShowcaseOpenGLSmoke COMMAND HoloShowcase --backend=opengl --smoke-test)
    add_test(NAME HoloShowcaseVulkanSmoke COMMAND HoloShowcase --backend=vulkan --smoke-test)
    if(WIN32)
        add_test(NAME HoloExampleD3D11Smoke COMMAND HoloExampleD3D11 --smoke-test)
        add_test(NAME HoloExampleD3D12Smoke COMMAND HoloExampleD3D12 --smoke-test)
        add_test(NAME HoloShowcaseD3D11Smoke COMMAND HoloShowcase --backend=d3d11 --smoke-test)
        add_test(NAME HoloShowcaseD3D12Smoke COMMAND HoloShowcase --backend=d3d12 --smoke-test)
    endif()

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
        target_compile_options(HoloTests PRIVATE ${HOLO_WARNING_FLAGS})
        add_test(NAME HoloTests COMMAND HoloTests)
    endif()
endif()
