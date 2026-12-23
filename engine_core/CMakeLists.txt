cmake_minimum_required(VERSION 3.16)
project(inotia3_engine_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_NATIVE_CHECK "Build headless cleanroom native engine verification tool" OFF)

add_library(inotia3_native_core STATIC
    src/shared_assets/lzma_com2us.cpp
    src/shared_assets/asset_formats.cpp
    src/shared_assets/game_database.cpp
    src/shared_assets/png_decoder.cpp
    src/shared_assets/bitmap_font_data.cpp
    src/assets/sprite_pack.cpp
    src/assets/font_loader.cpp
    src/world/collision.cpp
    src/world/world_map.cpp
    src/combat/stats_formula.cpp
    src/combat/boss_ai.cpp
    src/rpg/inventory.cpp
    src/rpg/ground_loot.cpp
    src/rpg/shop_mixture.cpp
    src/rpg/mercenary_manager.cpp
    src/rpg/native_save.cpp
    src/story/quest_manager.cpp
    src/story/event_vm.cpp
    src/core/game_app.cpp
)

target_include_directories(inotia3_native_core PUBLIC
    src/shared_assets
    src/core
    src/assets
    src/world
    src/combat
    src/rpg
    src/story
)

if(ANDROID)
    set(INOTIA_ZLIB_LIB z)
elseif(CMAKE_CROSSCOMPILING AND EXISTS "/usr/lib/aarch64-linux-gnu/libz.a")
    set(INOTIA_ZLIB_LIB "/usr/lib/aarch64-linux-gnu/libz.a")
elseif(EXISTS "/usr/lib/x86_64-linux-gnu/libz.so.1")
    set(INOTIA_ZLIB_LIB "/usr/lib/x86_64-linux-gnu/libz.so.1")
else()
    find_package(ZLIB REQUIRED)
    set(INOTIA_ZLIB_LIB ZLIB::ZLIB)
endif()

target_link_libraries(inotia3_native_core PUBLIC ${INOTIA_ZLIB_LIB})
target_compile_options(inotia3_native_core PRIVATE -O3 -fomit-frame-pointer -Wall -Wextra -Wno-unused-parameter)

if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|ARM64")
    target_compile_options(inotia3_native_core PRIVATE -mcpu=cortex-a55 -flto=auto)
endif()

if(BUILD_NATIVE_CHECK)
    add_executable(inotia3_native_check tests/native_check.cpp)
    target_link_libraries(inotia3_native_check PRIVATE inotia3_native_core)
    target_compile_options(inotia3_native_check PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
endif()
