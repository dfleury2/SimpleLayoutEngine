# SimpleLayout: engine of the .layout language (docs/language.md): parsing, checking, flex, drawing through an
# abstract Painter, interactive Dear ImGui output (Engine::frame, ImGuiPainter), SVG output (SvgPainter) and
# SDL3 / GLFW windows of Engine::run (SIMPLE_LAYOUT_WITH_SDL3, SIMPLE_LAYOUT_WITH_GLFW).
find_package(peglib CONFIG REQUIRED)
find_package(stb CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(freetype CONFIG REQUIRED)

add_library(simple-layout-engine STATIC
        include/sle/action.hpp
        include/sle/backend.hpp
        include/sle/color.hpp
        include/sle/engine.hpp
        include/sle/file_dialog.hpp
        include/sle/font_metrics.hpp
        include/sle/geometry.hpp
        include/sle/image.hpp
        include/sle/internal/ast.hpp
        include/sle/internal/background.hpp
        include/sle/internal/backend.hpp
        include/sle/internal/builder.hpp
        include/sle/internal/call_action.hpp
        include/sle/internal/color_math.hpp
        include/sle/internal/context_menu.hpp
        include/sle/internal/debug_tools.hpp
        include/sle/internal/file_browser.hpp
        include/sle/internal/file_dialog.hpp
        include/sle/internal/file_places.hpp
        include/sle/internal/font_loader.hpp
        include/sle/internal/image_layout.hpp
        include/sle/internal/imgui_images.hpp
        include/sle/internal/import_source.hpp
        include/sle/internal/interaction.hpp
        include/sle/internal/loader.hpp
        include/sle/internal/markup.hpp
        include/sle/internal/parser.hpp
        include/sle/internal/path_text.hpp
        include/sle/internal/program.hpp
        include/sle/internal/renderer.hpp
        include/sle/internal/rich_text.hpp
        include/sle/internal/runtime_log.hpp
        include/sle/internal/schema.hpp
        include/sle/internal/scroll.hpp
        include/sle/internal/stylesheet.hpp
        include/sle/internal/svg_text.hpp
        include/sle/internal/text_edit.hpp
        include/sle/internal/utf8.hpp
        include/sle/internal/value.hpp
        include/sle/internal/widget.hpp
        include/sle/internal/widget_type.hpp
        include/sle/internal/builtin_types.hpp
        include/sle/layout_box.hpp
        include/sle/log_reporter.hpp
        include/sle/node_state.hpp
        include/sle/painter.hpp
        include/sle/painter_imgui.hpp
        include/sle/painter_svg.hpp
        include/sle/theme.hpp
        src/action.cpp
        src/background.cpp
        src/backend.cpp
        src/build.cpp
        src/check_data.cpp
        src/color.cpp
        src/context_menu.cpp
        src/debug_tools.cpp
        src/engine.cpp
        src/file_browser.cpp
        src/file_dialog.cpp
        src/file_places.cpp
        src/font_loader.cpp
        src/font_metrics.cpp
        src/image.cpp
        src/image_layout.cpp
        src/imgui_images.cpp
        src/interaction.cpp
        src/painter_imgui.cpp
        src/painter_svg.cpp
        src/log_reporter.cpp
        src/markup.cpp
        src/parser.cpp
        src/path_text.cpp
        src/render.cpp
        src/resolve.cpp
        src/rich_text.cpp
        src/schema.cpp
        src/scroll.cpp
        src/stylesheet.cpp
        src/text_edit.cpp
        src/theme.cpp
        src/value.cpp
        src/widget_type.cpp
        src/types/button.cpp
        src/types/combo.cpp
        src/types/dialog.cpp
        src/types/icon.cpp
        src/types/image.cpp
        src/types/label.cpp
        src/types/separator.cpp
        src/types/slider.cpp
        src/types/splitter.cpp
        src/types/tab.cpp
        src/types/text_edit.cpp
        src/types/toggle.cpp
        src/types/tree_item.cpp
)
add_library(sle::sle ALIAS simple-layout-engine)

target_include_directories(simple-layout-engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# imgui.h appears in painter_imgui.hpp: dependency visible to consumers.
target_link_libraries(simple-layout-engine PUBLIC nlohmann_json::nlohmann_json imgui::imgui PRIVATE peglib stb::stb fmt::fmt Freetype::Freetype)
target_compile_options(simple-layout-engine PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

# Layout of the file dialog (Engine::ask_open, Engine::ask_save).
simple_layout_embed(simple-layout-engine layouts/file-dialog.layout kFileDialogLayout)
if (WIN32)
    # Shares of the network drives, folders of the user; also in package_info() of conanfile.py.
    target_link_libraries(simple-layout-engine PRIVATE mpr shell32 ole32)
endif ()

# Windows of Engine::run(). The ImGui backends missing from its library are compiled here from the sources of
# the imgui package (res/bindings), whose path is given by conanfile.py; imgui_impl_sdl3 is already in
# imgui::imgui (with_sdl3_binding).
if (SIMPLE_LAYOUT_WITH_SDL3 OR SIMPLE_LAYOUT_WITH_GLFW)
    if (NOT SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR OR NOT EXISTS "${SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR}/imgui_impl_sdlrenderer3.cpp")
        message(FATAL_ERROR "SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR: res/bindings folder of the imgui package not found")
    endif ()
    target_include_directories(simple-layout-engine PRIVATE ${SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR})
endif ()
if (SIMPLE_LAYOUT_WITH_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    target_sources(simple-layout-engine PRIVATE
            src/backend_sdl3.cpp
            ${SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR}/imgui_impl_sdlrenderer3.cpp)
    target_link_libraries(simple-layout-engine PRIVATE SDL3::SDL3)
    target_compile_definitions(simple-layout-engine PRIVATE SIMPLE_LAYOUT_WITH_SDL3)
endif ()
if (SIMPLE_LAYOUT_WITH_GLFW)
    find_package(glfw3 CONFIG REQUIRED)
    find_package(opengl_system CONFIG REQUIRED)
    target_sources(simple-layout-engine PRIVATE
            src/backend_glfw.cpp
            ${SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR}/imgui_impl_glfw.cpp
            ${SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR}/imgui_impl_opengl3.cpp)
    target_link_libraries(simple-layout-engine PRIVATE glfw opengl::opengl)
    target_compile_definitions(simple-layout-engine PRIVATE SIMPLE_LAYOUT_WITH_GLFW)
endif ()

simple_layout_install(simple-layout-engine)
