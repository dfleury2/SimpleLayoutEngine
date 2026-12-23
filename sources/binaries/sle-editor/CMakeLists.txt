# sle-editor: editor of .layout files, in an SDL3 or GLFW window drawn by Dear ImGui: drawing, tree of the
# nodes, source, selection shared by the three, properties and structure of the nodes edited in the text of their files.
# Optional: SIMPLE_LAYOUT_BUILD_EDITOR (Conan option with_editor).
find_package(CLI11 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(portable-file-dialogs CONFIG REQUIRED)

# Everything but the command line, for the tests (test_editor_*.cpp). Internal library, not installed.
add_library(sle-lib-editor STATIC
        canvas_drag.cpp
        canvas_drag.hpp
        canvas_edit.cpp
        canvas_edit.hpp
        data_edit.cpp
        data_edit.hpp
        data_panel.cpp
        data_panel.hpp
        data_rename.cpp
        data_rename.hpp
        data_template.cpp
        data_template.hpp
        data_usage.cpp
        data_usage.hpp
        document.cpp
        document.hpp
        editor.cpp
        editor.hpp
        file_dialog.cpp
        file_dialog.hpp
        file_watcher.cpp
        file_watcher.hpp
        history.cpp
        history.hpp
        layout_nodes.cpp
        layout_nodes.hpp
        property_edit.cpp
        property_edit.hpp
        property_panel.cpp
        property_panel.hpp
        source_edit.cpp
        source_edit.hpp
        source_text.cpp
        source_text.hpp
        structure_edit.cpp
        structure_edit.hpp
        style_edit.cpp
        style_edit.hpp
        text_field.hpp
        workspace.cpp
        workspace.hpp
)
target_include_directories(sle-lib-editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sle-lib-editor PUBLIC sle-lib-demo sle::sle PRIVATE fmt::fmt portable-file-dialogs::portable-file-dialogs)

add_executable(sle-editor main.cpp)
target_link_libraries(sle-editor PRIVATE sle-lib-editor CLI11::CLI11 fmt::fmt)

install(TARGETS sle-editor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
simple_layout_install_demo_fonts()
