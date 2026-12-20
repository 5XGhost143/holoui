cmake_minimum_required(VERSION 3.21)
project(HoloUI VERSION 0.1.0 LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(HOLO_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/Generated")
file(MAKE_DIRECTORY "${HOLO_GENERATED_INCLUDE_DIR}")

set(HOLO_GENERATED_SHADER_HEADERS "")

function(holo_embed_hlsl_source SHADER_REL_PATH ARRAY_NAME HEADER_REL_PATH OUT_LIST_VAR)
    set(SRC_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL_PATH}")
    set(HDR_FILE "${HOLO_GENERATED_INCLUDE_DIR}/${HEADER_REL_PATH}")
    get_filename_component(HDR_DIR "${HDR_FILE}" DIRECTORY)
    file(MAKE_DIRECTORY "${HDR_DIR}")

    add_custom_command(
        OUTPUT "${HDR_FILE}"
        COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=${SRC_FILE}"
            "-DOUTPUT_FILE=${HDR_FILE}"
            "-DARRAY_NAME=${ARRAY_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_text.cmake"
        DEPENDS "${SRC_FILE}" "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/embed_text.cmake"
        VERBATIM
    )

    set(UPDATED_LIST "${${OUT_LIST_VAR}}")
    list(APPEND UPDATED_LIST "${HDR_FILE}")
    set(${OUT_LIST_VAR} "${UPDATED_LIST}" PARENT_SCOPE)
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
    Source/Core/Accessibility.cpp
    Source/Core/Context.cpp
    Source/DevTools/DevTools.cpp
    Source/DevTools/LiveDebugBridge.cpp
    Source/DevTools/UiDebugJson.cpp
    Source/Drawing/Brush.cpp
    Source/Drawing/Color.cpp
    Source/Drawing/DrawList.cpp
    Source/Drawing/ImageLoader.cpp
    Source/Icons/Icon.cpp
    Source/Icons/SvgDocument.cpp
    Source/Icons/SvgPath.cpp
    Source/Input/InputState.cpp
    Source/Layout/LayoutEngine.cpp
    Source/Linux/LinuxPlatform.cpp
    Source/MacOS/MacOSPlatform.cpp
    Source/Memory/FrameArena.cpp
    Source/Motion/Easing.cpp
    Source/Motion/MotionEngine.cpp
    Source/Rendering/RenderPlanner.cpp
    Source/Style/ComputedStyle.cpp
    Source/Style/LayoutTypes.cpp
    Source/Style/Length.cpp
    Source/Style/Style.cpp
    Source/Style/StyleStore.cpp
    Source/Style/StyleToken.cpp
    Source/Text/EmbeddedFont.cpp
    Source/Text/FontAtlas.cpp
    Source/Text/OpenTypeLayout.cpp
    Source/Text/TextLayout.cpp
    Source/Text/TextShaper.cpp
    Source/Text/TrueTypeFont.cpp
    Source/Text/Utf8.cpp
    Source/Widgets/CompoundWidgets.cpp
    Source/Widgets/Dockspace.cpp
    Source/Widgets/Widgets.cpp
    Source/Win32/Win32Accessibility.cpp
    Source/Win32/Win32Platform.cpp
)

if(PROJECT_IS_TOP_LEVEL)
    set(HOLO_ADAPTERS_DEFAULT ON)
else()
    set(HOLO_ADAPTERS_DEFAULT OFF)
endif()

option(HOLO_BUILD_ADAPTERS "Build optional Graphics API adapters under Adapters/" ${HOLO_ADAPTERS_DEFAULT})
option(HOLO_BUILD_VULKAN "Build the optional Vulkan adapter target (HoloVulkan)" ${HOLO_BUILD_ADAPTERS})
if(WIN32)
    option(HOLO_BUILD_D3D11 "Build the optional Direct3D 11 adapter target (HoloD3D11)" ${HOLO_BUILD_ADAPTERS})
else()
    set(HOLO_BUILD_D3D11 OFF CACHE BOOL "Build the optional Direct3D 11 adapter target" FORCE)
endif()

set(HOLO_CORE_SHADER_HEADERS "")
holo_embed_hlsl_source("Source/Shader/UI.hlsl" "kUIHlslSource" "Shader/UIHlsl.h" HOLO_CORE_SHADER_HEADERS)
holo_embed_hlsl_source(
    "Source/Shader/Effect.hlsl" "kEffectHlslSource" "Shader/EffectHlsl.h" HOLO_CORE_SHADER_HEADERS)

add_library(HoloUI STATIC
    ${HOLO_CORE_SOURCES}
    ${HOLO_CORE_SHADER_HEADERS}
)
add_library(holo::HoloUI ALIAS HoloUI)

target_compile_features(HoloUI PUBLIC cxx_std_20)
set_target_properties(HoloUI PROPERTIES CXX_EXTENSIONS OFF)

target_include_directories(HoloUI PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${HOLO_GENERATED_INCLUDE_DIR}
)

if(WIN32)
    target_compile_definitions(HoloUI PUBLIC HOLO_PLATFORM_WINDOWS)
elseif(UNIX AND NOT APPLE)
    target_compile_definitions(HoloUI PUBLIC HOLO_PLATFORM_LINUX)
endif()

if(MSVC)
    set(HOLO_WARNING_FLAGS /W4 /WX /permissive- /EHsc)
elseif(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(HOLO_WARNING_FLAGS -Wall -Wextra -Wpedantic -Werror -Wno-language-extension-token)
else()
    set(HOLO_WARNING_FLAGS -Wall -Wextra -Wpedantic -Werror)
endif()

target_compile_options(HoloUI PRIVATE ${HOLO_WARNING_FLAGS})

set(HOLO_ENABLED_ADAPTERS "")

if(HOLO_BUILD_VULKAN)
    find_package(Vulkan REQUIRED)
    if(Vulkan_INCLUDE_DIR)
        get_filename_component(HOLO_VULKAN_BIN_DIR "${Vulkan_INCLUDE_DIR}/../Bin" ABSOLUTE)
    else()
        set(HOLO_VULKAN_BIN_DIR "")
    endif()
    find_program(HOLO_DXC_EXECUTABLE NAMES dxc HINTS "${HOLO_VULKAN_BIN_DIR}")
    if(NOT HOLO_DXC_EXECUTABLE)
        file(GLOB HOLO_WINSDK_DXC_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/dxc.exe")
        list(SORT HOLO_WINSDK_DXC_CANDIDATES ORDER DESCENDING)
        if(HOLO_WINSDK_DXC_CANDIDATES)
            list(GET HOLO_WINSDK_DXC_CANDIDATES 0 HOLO_DXC_EXECUTABLE)
        endif()
    endif()
    if(NOT HOLO_DXC_EXECUTABLE)
        message(FATAL_ERROR "dxc executable not found (needed by HoloVulkan)")
    endif()

    set(HOLO_GENERATED_SHADER_HEADERS "")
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

    add_library(HoloVulkan STATIC
        Adapters/Vulkan/VulkanBackend.cpp
        Adapters/Vulkan/VulkanBlockAllocator.cpp
        ${HOLO_GENERATED_SHADER_HEADERS}
    )
    add_library(holo::HoloVulkan ALIAS HoloVulkan)
    target_compile_features(HoloVulkan PUBLIC cxx_std_20)
    set_target_properties(HoloVulkan PROPERTIES CXX_EXTENSIONS OFF)
    target_include_directories(HoloVulkan
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Adapters
        PRIVATE ${HOLO_GENERATED_INCLUDE_DIR}
    )
    target_compile_definitions(HoloVulkan PUBLIC HOLO_HAS_VULKAN)
    target_link_libraries(HoloVulkan PUBLIC HoloUI Vulkan::Vulkan)
    target_compile_options(HoloVulkan PRIVATE ${HOLO_WARNING_FLAGS})
    list(APPEND HOLO_ENABLED_ADAPTERS HoloVulkan)
endif()

if(WIN32 AND HOLO_BUILD_D3D11)
    file(GLOB HOLO_WINSDK_FXC_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/fxc.exe")
    list(SORT HOLO_WINSDK_FXC_CANDIDATES ORDER DESCENDING)
    find_program(HOLO_FXC_EXECUTABLE NAMES fxc HINTS ${HOLO_WINSDK_FXC_CANDIDATES})
    if(NOT HOLO_FXC_EXECUTABLE AND HOLO_WINSDK_FXC_CANDIDATES)
        list(GET HOLO_WINSDK_FXC_CANDIDATES 0 HOLO_FXC_EXECUTABLE)
    endif()
    if(NOT HOLO_FXC_EXECUTABLE)
        message(FATAL_ERROR "Windows SDK fxc.exe not found (needed by HoloD3D11)")
    endif()

    set(HOLO_GENERATED_SHADER_HEADERS "")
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

    add_library(HoloD3D11 STATIC
        Adapters/D3D11/D3D11Backend.cpp
        ${HOLO_GENERATED_SHADER_HEADERS}
    )
    add_library(holo::HoloD3D11 ALIAS HoloD3D11)
    target_compile_features(HoloD3D11 PUBLIC cxx_std_20)
    set_target_properties(HoloD3D11 PROPERTIES CXX_EXTENSIONS OFF)
    target_include_directories(HoloD3D11
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Adapters
        PRIVATE ${HOLO_GENERATED_INCLUDE_DIR}
    )
    target_compile_definitions(HoloD3D11 PUBLIC HOLO_HAS_D3D11)
    target_link_libraries(HoloD3D11 PUBLIC HoloUI d3d11 dxgi user32)
    target_compile_options(HoloD3D11 PRIVATE ${HOLO_WARNING_FLAGS})
    list(APPEND HOLO_ENABLED_ADAPTERS HoloD3D11)
endif()

add_library(HoloBackends INTERFACE)
add_library(holo::HoloBackends ALIAS HoloBackends)
target_link_libraries(HoloBackends INTERFACE HoloUI ${HOLO_ENABLED_ADAPTERS})

if(PROJECT_IS_TOP_LEVEL)
    set(HOLO_LINUX_WAYLAND_ENABLED OFF)
    set(HOLO_WAYLAND_PROTO_SOURCES "")
    if(UNIX AND NOT APPLE)
        find_package(X11 REQUIRED)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(WAYLAND_CLIENT QUIET wayland-client)
            pkg_check_modules(WAYLAND_PROTOCOLS QUIET wayland-protocols)
            find_program(HOLO_WAYLAND_SCANNER NAMES wayland-scanner)
            if(WAYLAND_CLIENT_FOUND AND WAYLAND_PROTOCOLS_FOUND AND HOLO_WAYLAND_SCANNER)
                pkg_get_variable(HOLO_WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
                set(HOLO_XDG_SHELL_XML "${HOLO_WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
                if(EXISTS "${HOLO_XDG_SHELL_XML}")
                    enable_language(C)
                    set(HOLO_WAYLAND_GEN_DIR "${HOLO_GENERATED_INCLUDE_DIR}/Wayland")
                    file(MAKE_DIRECTORY "${HOLO_WAYLAND_GEN_DIR}")
                    set(HOLO_XDG_SHELL_HDR "${HOLO_WAYLAND_GEN_DIR}/xdg-shell-client-protocol.h")
                    set(HOLO_XDG_SHELL_SRC "${HOLO_WAYLAND_GEN_DIR}/xdg-shell-client-protocol.c")
                    add_custom_command(
                        OUTPUT "${HOLO_XDG_SHELL_HDR}"
                        COMMAND "${HOLO_WAYLAND_SCANNER}" client-header
                            "${HOLO_XDG_SHELL_XML}" "${HOLO_XDG_SHELL_HDR}"
                        DEPENDS "${HOLO_XDG_SHELL_XML}"
                        VERBATIM
                    )
                    add_custom_command(
                        OUTPUT "${HOLO_XDG_SHELL_SRC}"
                        COMMAND "${HOLO_WAYLAND_SCANNER}" private-code
                            "${HOLO_XDG_SHELL_XML}" "${HOLO_XDG_SHELL_SRC}"
                        DEPENDS "${HOLO_XDG_SHELL_XML}" "${HOLO_XDG_SHELL_HDR}"
                        VERBATIM
                    )
                    set_source_files_properties("${HOLO_XDG_SHELL_SRC}" PROPERTIES COMPILE_OPTIONS "-w")
                    set(HOLO_WAYLAND_PROTO_SOURCES "${HOLO_XDG_SHELL_SRC}" "${HOLO_XDG_SHELL_HDR}")
                    set(HOLO_LINUX_WAYLAND_ENABLED ON)
                endif()
            endif()
        endif()
    endif()

    function(holo_add_example TARGET_NAME SOURCE_REL_PATH LINK_TARGET)
        add_executable(${TARGET_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_REL_PATH}" ${ARGN})
        target_link_libraries(${TARGET_NAME} PRIVATE ${LINK_TARGET})
        if(WIN32)
            target_link_libraries(${TARGET_NAME} PRIVATE user32 gdi32)
        elseif(UNIX AND NOT APPLE)
            target_link_libraries(${TARGET_NAME} PRIVATE ${X11_LIBRARIES})
            target_include_directories(${TARGET_NAME} PRIVATE ${X11_INCLUDE_DIR})
        endif()
        set_target_properties(${TARGET_NAME} PROPERTIES CXX_EXTENSIONS OFF)
        target_compile_options(${TARGET_NAME} PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:${HOLO_WARNING_FLAGS}>)
    endfunction()

    if(WIN32 AND HOLO_BUILD_D3D11)
        holo_add_example(HoloShopDemoD3D11 "examples/ShopDemoD3D11.cpp" HoloD3D11)
    endif()
    if(HOLO_BUILD_VULKAN)
        if(UNIX AND NOT APPLE AND HOLO_LINUX_WAYLAND_ENABLED)
            holo_add_example(
                HoloShopDemoVulkan
                "examples/ShopDemoVulkan.cpp"
                HoloVulkan
                ${HOLO_WAYLAND_PROTO_SOURCES})
            target_compile_definitions(HoloShopDemoVulkan PRIVATE HOLO_HAS_WAYLAND)
            target_include_directories(HoloShopDemoVulkan PRIVATE
                ${WAYLAND_CLIENT_INCLUDE_DIRS}
                "${HOLO_GENERATED_INCLUDE_DIR}/Wayland")
            target_link_libraries(HoloShopDemoVulkan PRIVATE ${WAYLAND_CLIENT_LIBRARIES})
        else()
            holo_add_example(HoloShopDemoVulkan "examples/ShopDemoVulkan.cpp" HoloVulkan)
        endif()
    endif()

    enable_testing()

    if(WIN32 AND HOLO_BUILD_D3D11)
        add_test(NAME HoloShopDemoD3D11Smoke COMMAND HoloShopDemoD3D11 --smoke-test)
    endif()
    if(HOLO_BUILD_VULKAN)
        add_test(NAME HoloShopDemoVulkanSmoke COMMAND HoloShopDemoVulkan --smoke-test)
    endif()

    file(GLOB_RECURSE HOLO_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Tests/*Tests.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/Tests/TestMain.cpp"
    )

    if(HOLO_TEST_SOURCES)
        add_executable(HoloTests ${HOLO_TEST_SOURCES})
        target_link_libraries(HoloTests PRIVATE HoloBackends)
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
