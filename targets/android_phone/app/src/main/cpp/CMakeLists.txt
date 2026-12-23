cmake_minimum_required(VERSION 3.22.1)
project(inotia3_android LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(BUILD_NATIVE_CHECK OFF CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../engine_core"
    "${CMAKE_CURRENT_BINARY_DIR}/engine_core_build"
)

add_library(inotia3_android SHARED
    gpu_2d_renderer.cpp
    gpu_ui_assets.cpp
    android_render2d.cpp
    android_hud.cpp
    android_engine.cpp
    jni_bridge.cpp
)

target_include_directories(inotia3_android PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(inotia3_android PRIVATE
    inotia3_native_core
    GLESv2
    EGL
    android
    log
    z
)

target_compile_options(inotia3_android PRIVATE -O3 -fomit-frame-pointer -Wall -Wextra -Wno-unused-parameter)
