cmake_minimum_required(VERSION 3.21)
project(HoloUI VERSION 0.1.0 LANGUAGES CXX)

set(HOLO_CORE_SOURCES
    Source/Core/Context.cpp
    Source/Drawing/Color.cpp
    Source/Drawing/DrawList.cpp
    Source/Input/InputState.cpp
)

set(HOLO_BACKEND_SOURCES "")
set(HOLO_BACKEND_LIBS "")
set(HOLO_BACKEND_DEFS "")

if(WIN32)
    list(APPEND HOLO_BACKEND_DEFS HOLO_PLATFORM_WINDOWS HOLO_HAS_OPENGL HOLO_HAS_VULKAN HOLO_HAS_D3D11 HOLO_HAS_D3D12)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/OpenGL/OpenGLBackend.cpp")
        list(APPEND HOLO_BACKEND_SOURCES Source/OpenGL/OpenGLBackend.cpp)
        list(APPEND HOLO_BACKEND_LIBS opengl32)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Vulkan/VulkanBackend.cpp")
        list(APPEND HOLO_BACKEND_SOURCES Source/Vulkan/VulkanBackend.cpp)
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
        list(APPEND HOLO_BACKEND_SOURCES Source/OpenGL/OpenGLBackend.cpp)
        list(APPEND HOLO_BACKEND_LIBS OpenGL::GL ${CMAKE_DL_LIBS})
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/Vulkan/VulkanBackend.cpp")
        list(APPEND HOLO_BACKEND_SOURCES Source/Vulkan/VulkanBackend.cpp)
        list(APPEND HOLO_BACKEND_LIBS ${CMAKE_DL_LIBS})
    endif()
endif()

add_library(HoloUI STATIC
    ${HOLO_CORE_SOURCES}
    ${HOLO_BACKEND_SOURCES}
)

add_library(holo::HoloUI ALIAS HoloUI)

target_compile_features(HoloUI PUBLIC cxx_std_20)
set_target_properties(HoloUI PROPERTIES CXX_EXTENSIONS OFF)

target_include_directories(HoloUI PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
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
