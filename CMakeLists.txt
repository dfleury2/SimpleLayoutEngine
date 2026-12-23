cmake_minimum_required(VERSION 4.0)

project(SimpleLayoutEngine VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(SIMPLE_LAYOUT_BUILD_TESTS "Tests" ON)
option(SIMPLE_LAYOUT_BUILD_VIEWER "sle-viewer viewer (and tests of the examples)" ON)
option(SIMPLE_LAYOUT_WITH_SDL3 "Backend SDL3 de Engine::run" OFF)
option(SIMPLE_LAYOUT_WITH_GLFW "Backend GLFW de Engine::run" OFF)
option(SIMPLE_LAYOUT_BUILD_PLAYER "Interactive sle-player player (SDL3 or GLFW + Dear ImGui)" OFF)
option(SIMPLE_LAYOUT_BUILD_EDITOR "sle-editor editor (SDL3 or GLFW + Dear ImGui)" OFF)

# Target required by the Conan package xorg-proto (dependency of SDL3), but that the files generated for xorg-macros do
# not declare: without it, the generation of CMake fails.
if (LINUX AND NOT TARGET xorg-macros::xorg-macros)
    add_library(xorg-macros::xorg-macros INTERFACE IMPORTED GLOBAL)
endif ()

include(${PROJECT_SOURCE_DIR}/sources/cmake/simple-layout.cmake)

add_subdirectory(sources/libraries/simple-layout-engine)

# Demo host (theme, fonts, data) shared by the viewer, the player and the editor
if (SIMPLE_LAYOUT_BUILD_VIEWER OR SIMPLE_LAYOUT_BUILD_PLAYER OR SIMPLE_LAYOUT_BUILD_EDITOR)
    add_subdirectory(sources/binaries/sle-lib-demo)
endif ()

if (SIMPLE_LAYOUT_BUILD_VIEWER)
    add_subdirectory(sources/binaries/sle-viewer)
    add_subdirectory(sources/binaries/sle-bench)   # time per frame, scripts/bench.py
endif ()

if (SIMPLE_LAYOUT_BUILD_PLAYER)
    if (NOT SIMPLE_LAYOUT_WITH_SDL3 AND NOT SIMPLE_LAYOUT_WITH_GLFW)
        message(FATAL_ERROR "SIMPLE_LAYOUT_BUILD_PLAYER requires SIMPLE_LAYOUT_WITH_SDL3 or SIMPLE_LAYOUT_WITH_GLFW")
    endif ()
    add_subdirectory(sources/binaries/sle-player)
endif ()

if (SIMPLE_LAYOUT_BUILD_EDITOR)
    if (NOT SIMPLE_LAYOUT_WITH_SDL3 AND NOT SIMPLE_LAYOUT_WITH_GLFW)
        message(FATAL_ERROR "SIMPLE_LAYOUT_BUILD_EDITOR requires SIMPLE_LAYOUT_WITH_SDL3 or SIMPLE_LAYOUT_WITH_GLFW")
    endif ()
    add_subdirectory(sources/binaries/sle-editor)
endif ()

# Examples of Engine::run hosts, backend chosen on the command line
if (SIMPLE_LAYOUT_WITH_SDL3 OR SIMPLE_LAYOUT_WITH_GLFW)
    add_subdirectory(sources/binaries/sle-examples)
    add_subdirectory(tutorial)   # calculator and minesweeper, tutorial/README.md
endif ()

if (SIMPLE_LAYOUT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(sources/tests)
endif ()
