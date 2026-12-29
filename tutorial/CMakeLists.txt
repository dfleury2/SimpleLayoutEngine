# Tutorial: small applications built with SimpleLayout (README.md).
# Compiled with SIMPLE_LAYOUT_WITH_SDL3 or SIMPLE_LAYOUT_WITH_GLFW, not installed.
#
# Each application reads its layout from the sources (path given by a compile definition): a change of the
# .layout only needs a restart. --check (sle-examples/check.hpp) draws it once to SVG, without a window, for
# the tests check-tutorial-* (sources/tests).

find_package(fmt CONFIG REQUIRED)

# simple_layout_tutorial(<name>): executable tutorial-<name> from <name>/<name>.cpp, whose layout
# <name>/<name>.layout is given by the definition <NAME>_LAYOUT, and the folder of the font Inter by
# TUTORIAL_FONT_DIR.
function(simple_layout_tutorial name)
    set(target tutorial-${name})
    set(layout "${CMAKE_CURRENT_SOURCE_DIR}/${name}/${name}.layout")
    string(TOUPPER "${name}_LAYOUT" definition)
    add_executable(${target} ${name}/${name}.cpp "${layout}")
    target_compile_definitions(${target} PRIVATE ${definition}="${layout}"
                               TUTORIAL_FONT_DIR="${PROJECT_SOURCE_DIR}/sources/tests/data/fonts")
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/sources/binaries/sle-examples)
    # Literals in UTF-8 (×, ÷, ±, ² in the sources).
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_link_libraries(${target} PRIVATE sle::sle fmt::fmt)
endfunction()

simple_layout_tutorial(calculator)
simple_layout_tutorial(flex)
simple_layout_tutorial(minesweeper)
simple_layout_tutorial(palette)
simple_layout_tutorial(tictactoe)
simple_layout_tutorial(todo)
