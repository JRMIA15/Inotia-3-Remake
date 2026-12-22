cmake_minimum_required(VERSION 3.16)
project(inotia3_rgds LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(BUILD_NATIVE_CHECK OFF CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_CURRENT_SOURCE_DIR}/../../engine_core"
    "${CMAKE_CURRENT_BINARY_DIR}/engine_core_build"
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
pkg_check_modules(SDL2_MIXER REQUIRED SDL2_mixer)

add_executable(inotia3_rgds
    src/main_rgds.cpp
    src/hud_bottom.cpp
    src/native_hud_adapter.cpp
    src/rgds_render2d.cpp
    src/dual_screen.cpp
    src/audio_manager.cpp
    src/input_rgds.cpp
    src/bitmap_text.cpp
    src/tile_renderer.cpp
    src/ui_assets.cpp
)

target_include_directories(inotia3_rgds PRIVATE
    src
    ${SDL2_INCLUDE_DIRS}
    ${SDL2_MIXER_INCLUDE_DIRS}
)

target_link_libraries(inotia3_rgds PRIVATE
    inotia3_native_core
    ${SDL2_LIBRARIES}
    ${SDL2_MIXER_LIBRARIES}
)

target_link_options(inotia3_rgds PRIVATE -static-libstdc++ -static-libgcc)
target_compile_options(inotia3_rgds PRIVATE -O3 -fomit-frame-pointer -Wall -Wextra -Wno-unused-parameter)

if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|ARM64")
    target_compile_options(inotia3_rgds PRIVATE -mcpu=cortex-a55 -flto=auto)
    target_link_options(inotia3_rgds PRIVATE -mcpu=cortex-a55 -flto=auto)
endif()
