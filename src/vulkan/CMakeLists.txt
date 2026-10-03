cmake_minimum_required(VERSION 3.22)

if(NOT WIN32)
    message(FATAL_ERROR "The initial native Vulkan platform backend requires Windows")
endif()

include(FetchContent)
# Header-only dependency; the loader is resolved from the graphics driver at runtime.
FetchContent_Declare(zan_vulkan_headers
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG 6802bb4733b63ed5efd3adb308a6c885ef180ea1
    GIT_SHALLOW FALSE)
FetchContent_MakeAvailable(zan_vulkan_headers)

find_package(glslang 16.6 CONFIG QUIET)
if(NOT glslang_FOUND)
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(zan_glslang
        GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
        GIT_TAG e1b562a8bed273a02f30b59b66a5d499793cede5
        GIT_SHALLOW FALSE)
    FetchContent_MakeAvailable(zan_glslang)
endif()

add_library(zan_vulkan STATIC vk_device.cpp vk_shader.cpp vk_swapchain.cpp vk_drawlist.cpp vk_pipeline.cpp)
target_include_directories(zan_vulkan PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(zan_vulkan PUBLIC Vulkan::Headers)
target_link_libraries(zan_vulkan PRIVATE glslang::glslang glslang::glslang-default-resource-limits)
target_compile_features(zan_vulkan PUBLIC cxx_std_26)
target_compile_definitions(zan_vulkan PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
