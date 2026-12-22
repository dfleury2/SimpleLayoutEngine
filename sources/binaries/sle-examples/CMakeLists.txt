# sle-examples: host examples, one executable per source. Compiled with SIMPLE_LAYOUT_WITH_SDL3 or
# SIMPLE_LAYOUT_WITH_GLFW, not installed.
#
# The layout of each example is in layouts/<name>.layout, embedded in the executable at build time
# (simple_layout_embed): kLayout of "embedded/<name>.layout.hpp".

# simple_layout_embed(<target> <file> <symbol>): embeds the text file <file> (a .layout) in <target>, as the
# std::string <symbol> of the generated header "embedded/<file name>.hpp" (generated/<target>/embedded/ of the build
# folder: one header per target, a file embedded by several targets is generated for each one), rewritten by
# simple-layout-embed.cmake when the file changes. The file is added to the sources of the target, to be seen in the
# IDE.
function(simple_layout_embed target file symbol)
    get_filename_component(input "${file}" ABSOLUTE)
    get_filename_component(name "${file}" NAME)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}/embedded/${name}.hpp")
    add_custom_command(OUTPUT "${output}"
                       COMMAND ${CMAKE_COMMAND} -DINPUT=${input} -DOUTPUT=${output} -DSYMBOL=${symbol}
                               -P ${CMAKE_CURRENT_SOURCE_DIR}/simple-layout-embed.cmake
                       DEPENDS "${input}" "${CMAKE_CURRENT_SOURCE_DIR}/simple-layout-embed.cmake"
                       COMMENT "Embedding ${name}"
                       VERBATIM)
    target_sources(${target} PRIVATE "${output}" "${input}")
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}")
    # Literals in UTF-8 (non-ASCII characters in the layouts).
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endfunction()

# simple_layout_embed_tree(<target> <root> <symbol> <file>...): embeds the text files <file> in <target> as a
# memory tree for Engine::add_source: <symbol>, a std::vector of {path relative to the folder <root>, text}, in the
# generated header "embedded/<target>.sources.hpp". The files are added to the sources of the target.
function(simple_layout_embed_tree target root symbol)
    get_filename_component(root "${root}" ABSOLUTE)
    set(inputs "")
    set(keys "")
    foreach(file IN LISTS ARGN)
        get_filename_component(input "${file}" ABSOLUTE)
        file(RELATIVE_PATH key "${root}" "${input}")
        list(APPEND inputs "${input}")
        list(APPEND keys "${key}")
    endforeach()
    # Lists passed to the script with "|", a ";" would split the argument.
    string(REPLACE ";" "|" inputs_arg "${inputs}")
    string(REPLACE ";" "|" keys_arg "${keys}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded/${target}.sources.hpp")
    add_custom_command(OUTPUT "${output}"
                       COMMAND ${CMAKE_COMMAND} "-DINPUTS=${inputs_arg}" "-DKEYS=${keys_arg}" -DOUTPUT=${output}
                               -DSYMBOL=${symbol} -P ${CMAKE_CURRENT_SOURCE_DIR}/simple-layout-embed.cmake
                       DEPENDS ${inputs} "${CMAKE_CURRENT_SOURCE_DIR}/simple-layout-embed.cmake"
                       COMMENT "Embedding the memory tree of ${target}"
                       VERBATIM)
    target_sources(${target} PRIVATE "${output}" ${inputs})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endfunction()

find_package(fmt CONFIG REQUIRED)

# sle-example-hello: minimal example of Engine::run, a centered button; a click writes "Hello World!" on the
# console. Backend chosen by --sdl or --glfw.
add_executable(sle-example-hello sle-example-hello.cpp)
simple_layout_embed(sle-example-hello layouts/sle-example-hello.layout kLayout)
target_link_libraries(sle-example-hello PRIVATE sle::sle fmt::fmt)

# sle-example-textedit: multiline TextEdit, text kept in the host data, buttons to write it on the console and
# to clear it.
add_executable(sle-example-textedit sle-example-textedit.cpp)
simple_layout_embed(sle-example-textedit layouts/sle-example-textedit.layout kLayout)
target_link_libraries(sle-example-textedit PRIVATE sle::sle fmt::fmt)

# sle-example-state: state in the host data, modified by three generic actions (set_bool, set_number,
# set_text).
add_executable(sle-example-state sle-example-state.cpp)
simple_layout_embed(sle-example-state layouts/sle-example-state.layout kLayout)
target_link_libraries(sle-example-state PRIVATE sle::sle fmt::fmt)

# sle-example-multiple-screens: several screens in one layout, changed by Engine::show from the actions.
add_executable(sle-example-multiple-screens sle-example-multiple-screens.cpp)
simple_layout_embed(sle-example-multiple-screens layouts/sle-example-multiple-screens.layout kLayout)
target_link_libraries(sle-example-multiple-screens PRIVATE sle::sle fmt::fmt)

# sle-example-overlay: two modal Overlay nodes, one of them with a nested Overlay.
add_executable(sle-example-overlay sle-example-overlay.cpp)
simple_layout_embed(sle-example-overlay layouts/sle-example-overlay.layout kLayout)
target_link_libraries(sle-example-overlay PRIVATE sle::sle fmt::fmt)

# sle-example-dialog: two movable Dialog nodes, and a modal one in an Overlay.
add_executable(sle-example-dialog sle-example-dialog.cpp)
simple_layout_embed(sle-example-dialog layouts/sle-example-dialog.layout kLayout)
target_link_libraries(sle-example-dialog PRIVATE sle::sle fmt::fmt)

# sle-example-pseudo-classes: `:hover` and `:pressed`, cases to be checked by hand.
add_executable(sle-example-pseudo-classes sle-example-pseudo-classes.cpp)
simple_layout_embed(sle-example-pseudo-classes layouts/sle-example-pseudo-classes.layout kLayout)
target_link_libraries(sle-example-pseudo-classes PRIVATE sle::sle fmt::fmt)

# sle-example-disabled: nodes disabled by `enabled` (half opacity, clicks without effect, tooltips kept, selectable
# text), a Button with its own :disabled block, a context menu with a disabled item and a disabled submenu.
add_executable(sle-example-disabled sle-example-disabled.cpp)
simple_layout_embed(sle-example-disabled layouts/sle-example-disabled.layout kLayout)
target_link_libraries(sle-example-disabled PRIVATE sle::sle fmt::fmt)

# sle-example-stack: what a Stack is for (badge, piano keys, card, veil), with `:hover` and `:pressed`.
add_executable(sle-example-stack sle-example-stack.cpp)
simple_layout_embed(sle-example-stack layouts/sle-example-stack.layout kLayout)
target_link_libraries(sle-example-stack PRIVATE sle::sle fmt::fmt)

# sle-example-colors: predefined colors of sle::Colors, in grids.
add_executable(sle-example-colors sle-example-colors.cpp)
simple_layout_embed(sle-example-colors layouts/sle-example-colors.layout kLayout)
target_link_libraries(sle-example-colors PRIVATE sle::sle fmt::fmt)

# sle-example-theme: colors of the engine computed by ThemeOptions::CreateTheme, one window dark, one light.
add_executable(sle-example-theme sle-example-theme.cpp)
simple_layout_embed(sle-example-theme layouts/sle-example-theme.layout kLayout)
target_link_libraries(sle-example-theme PRIVATE sle::sle fmt::fmt)

# sle-example-slider: Slider nodes with and without `step` (integer value by default, other gaps on request).
add_executable(sle-example-slider sle-example-slider.cpp)
simple_layout_embed(sle-example-slider layouts/sle-example-slider.layout kLayout)
target_link_libraries(sle-example-slider PRIVATE sle::sle fmt::fmt)

# sle-example-custom: a type of widget of the host (Rating, Engine::add_type), with its properties, its measure, its
# drawing and its `change` event.
add_executable(sle-example-custom sle-example-custom.cpp)
simple_layout_embed(sle-example-custom layouts/sle-example-custom.layout kLayout)
target_link_libraries(sle-example-custom PRIVATE sle::sle fmt::fmt)

# sle-example-multiple-windows: two engines, two layouts and two windows in one loop (sle::run), with shared data.
add_executable(sle-example-multiple-windows sle-example-multiple-windows.cpp)
simple_layout_embed(sle-example-multiple-windows layouts/sle-example-multiple-windows-controls.layout kControlsLayout)
simple_layout_embed(sle-example-multiple-windows layouts/sle-example-multiple-windows-display.layout kDisplayLayout)
target_link_libraries(sle-example-multiple-windows PRIVATE sle::sle fmt::fmt)

# sle-example-combo: open lists of Combo nodes, short and long, at the top, in the middle and at the bottom of the
# window; a list taller than the room scrolls.
add_executable(sle-example-combo sle-example-combo.cpp)
simple_layout_embed(sle-example-combo layouts/sle-example-combo.layout kLayout)
target_link_libraries(sle-example-combo PRIVATE sle::sle fmt::fmt)

# sle-example-tooltip: tooltips of a toolbar, of labels, under a zoom, at the edges of the window, in a Dialog and in an
# Overlay, with the type style Tooltip.
add_executable(sle-example-tooltip sle-example-tooltip.cpp)
simple_layout_embed(sle-example-tooltip layouts/sle-example-tooltip.layout kLayout)
target_link_libraries(sle-example-tooltip PRIVATE sle::sle fmt::fmt)

# sle-example-import: imports from the memory tree, layouts/shared/ embedded with simple_layout_embed_tree and
# given to Engine::add_source; one shared file imports another one next to it.
add_executable(sle-example-import sle-example-import.cpp)
simple_layout_embed(sle-example-import layouts/sle-example-import.layout kLayout)
simple_layout_embed_tree(sle-example-import layouts kSources layouts/shared/styles.layout layouts/shared/widgets.layout)
target_link_libraries(sle-example-import PRIVATE sle::sle fmt::fmt)

# sle-example-fonts: a typed text drawn in several font faces, at a size chosen with a slider; by default the faces of
# the fonts of the sources (Inter and JetBrains Mono), otherwise the font files given on the command line.
add_executable(sle-example-fonts sle-example-fonts.cpp)
simple_layout_embed(sle-example-fonts layouts/sle-example-fonts.layout kLayout)
target_compile_definitions(sle-example-fonts PRIVATE SIMPLE_LAYOUT_EXAMPLE_FONT_DIR="${PROJECT_SOURCE_DIR}/sources/tests/data/fonts")
target_link_libraries(sle-example-fonts PRIVATE sle::sle fmt::fmt)

# sle-example-context-menu: context menus on different nodes (rows of a list, Button, Toggle, TextEdit, zoomed row,
# canvas with submenus and a long menu, Dialog).
add_executable(sle-example-context-menu sle-example-context-menu.cpp)
simple_layout_embed(sle-example-context-menu layouts/sle-example-context-menu.layout kLayout)
target_link_libraries(sle-example-context-menu PRIVATE sle::sle fmt::fmt)

# sle-example-tabs: a Tabs whose tab is kept by the engine (disabled and hidden tabs, tooltip, context menu, nested
# Tabs), and a Tabs whose tab is kept by the host, chosen by its bar or by buttons, its tabs drawn as pills.
add_executable(sle-example-tabs sle-example-tabs.cpp)
simple_layout_embed(sle-example-tabs layouts/sle-example-tabs.layout kLayout)
target_link_libraries(sle-example-tabs PRIVATE sle::sle fmt::fmt)

# sle-example-host-loop-*: a host that has its own window and event loop (a ball on a grid, game in
# host_loop_game.hpp), with SimpleLayout added with as few changes as possible: the window given to the engine
# (Engine::set_window), the layout drawn after the game (Engine::render), a panel that shows the score of the game.
# sle-example-host-loop-sdl3: SDL3 window and SDL_Renderer.
if (SIMPLE_LAYOUT_WITH_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    add_executable(sle-example-host-loop-sdl3 sle-example-host-loop-sdl3.cpp host_loop_game.hpp)
    simple_layout_embed(sle-example-host-loop-sdl3 layouts/sle-example-host-loop.layout kLayout)
    target_link_libraries(sle-example-host-loop-sdl3 PRIVATE sle::sle fmt::fmt SDL3::SDL3)
endif ()
# sle-example-host-loop-glfw: GLFW window, GLFW callbacks and OpenGL drawing.
if (SIMPLE_LAYOUT_WITH_GLFW)
    find_package(glfw3 CONFIG REQUIRED)
    find_package(opengl_system CONFIG REQUIRED)
    add_executable(sle-example-host-loop-glfw sle-example-host-loop-glfw.cpp host_loop_game.hpp)
    simple_layout_embed(sle-example-host-loop-glfw layouts/sle-example-host-loop.layout kLayout)
    target_link_libraries(sle-example-host-loop-glfw PRIVATE sle::sle fmt::fmt glfw opengl::opengl)
endif ()

# sle-example-tree: a Tree whose items are opened by the engine (selection kept by the host, a Toggle and a context
# menu in the rows, a disabled folder), and a Tree of the files of the host, of any depth, drawn by a recursive
# component, its items opened by the host.
add_executable(sle-example-tree sle-example-tree.cpp)
simple_layout_embed(sle-example-tree layouts/sle-example-tree.layout kLayout)
target_link_libraries(sle-example-tree PRIVATE sle::sle fmt::fmt)

# sle-example-image: PNG images, files named by the layout (searched in layouts/, in the sources) or loaded by the host
# under a name read from the data, and backgrounds made of images.
add_executable(sle-example-image sle-example-image.cpp)
simple_layout_embed(sle-example-image layouts/sle-example-image.layout kLayout)
target_compile_definitions(sle-example-image PRIVATE SIMPLE_LAYOUT_EXAMPLE_LAYOUT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/layouts")
target_link_libraries(sle-example-image PRIVATE sle::sle fmt::fmt)
