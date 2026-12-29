find_package(doctest CONFIG REQUIRED)

# Parsing, checks, flex, components, conditions and repetitions
simple_layout_add_test(test-simple-layout SOURCES test_simple_layout.cpp LIBS sle::sle)
target_compile_definitions(test-simple-layout PRIVATE SIMPLE_LAYOUT_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/fonts")

# Errors only known when drawing, one test per case: what is drawn, warnings
simple_layout_add_test(test-drawing_errors SOURCES test_drawing_errors.cpp LIBS sle::sle)
target_compile_definitions(test-drawing_errors PRIVATE SIMPLE_LAYOUT_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/fonts")

# Diagnostics given to the host (log_reporter.hpp, Engine::log_reporter)
simple_layout_add_test(test-log_reporter SOURCES test_log_reporter.cpp LIBS sle::sle)

# Unit tests of the internal headers (include/sle/internal/), one file per header
foreach (name IN ITEMS ast value properties parser schema stylesheet program loader runtime_log widget call_action color_math markup rich_text utf8 svg_text import_source path_text builder renderer interaction context_menu scroll
        text_edit font_loader widget_type builtin_types image_layout background imgui_images debug_tools file_browser file_dialog file_places)
    simple_layout_add_test(test-${name} SOURCES test_${name}.cpp LIBS sle::sle)
endforeach ()
foreach (name IN ITEMS program loader builder renderer interaction context_menu text_edit font_loader builtin_types imgui_images rich_text)
    target_compile_definitions(test-${name} PRIVATE SIMPLE_LAYOUT_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/fonts")
endforeach ()
target_compile_definitions(test-widget_type PRIVATE SIMPLE_LAYOUT_DOCS_DIR="${PROJECT_SOURCE_DIR}/docs")

# PNG images (image.hpp, Engine::load_image_file, image("file.png") in a layout)
simple_layout_add_test(test-image SOURCES test_image.cpp LIBS sle::sle)

# Colors (color.hpp)
simple_layout_add_test(test-color SOURCES test_color.cpp LIBS sle::sle)

# UTF-8 decoding, file of a character (font_metrics.hpp)
simple_layout_add_test(test-font_metrics SOURCES test_font_metrics.cpp LIBS sle::sle)
target_compile_definitions(test-font_metrics PRIVATE SIMPLE_LAYOUT_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/fonts")

# SVG output (painter_svg.hpp)
simple_layout_add_test(test-painter_svg SOURCES test_painter_svg.cpp LIBS sle::sle)

# Folder of the test images
foreach (name IN ITEMS image imgui_images painter_svg renderer builtin_types)
    target_compile_definitions(test-${name} PRIVATE SIMPLE_LAYOUT_IMAGE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/images")
endforeach ()

# Theme (theme.hpp, Engine::theme)
simple_layout_add_test(test-theme SOURCES test_theme.cpp LIBS sle::sle)
target_compile_definitions(test-theme PRIVATE SIMPLE_LAYOUT_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/fonts")

# Host actions (action.hpp, Engine::on)
simple_layout_add_test(test-action SOURCES test_action.cpp LIBS sle::sle)

# Complete application (Engine::run), with the screenless video driver of SDL
simple_layout_add_test(test-run SOURCES test_run.cpp LIBS sle::sle)
if (SIMPLE_LAYOUT_WITH_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    target_link_libraries(test-run PRIVATE SDL3::SDL3)
    target_compile_definitions(test-run PRIVATE SIMPLE_LAYOUT_TEST_SDL3)
endif ()

# Editor (sources/binaries/sle-editor), without its window
if (TARGET sle-lib-editor)
    foreach (name IN ITEMS editor editor_canvas_drag editor_canvas_edit editor_data_edit editor_data_rename editor_data_template editor_data_usage editor_document editor_file_dialog editor_file_watcher editor_history editor_property_edit editor_source_edit editor_source_text editor_structure_edit editor_style_edit editor_layout_nodes editor_workspace)
        simple_layout_add_test(test-${name} SOURCES test_${name}.cpp LIBS sle-lib-editor)
    endforeach ()
    target_compile_definitions(test-editor_document PRIVATE SIMPLE_LAYOUT_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples")
    target_compile_definitions(test-editor_data_template PRIVATE SIMPLE_LAYOUT_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples")
endif ()

# Host examples (sources/binaries/sle-examples): each one, run with --check, registers its actions, loads its layout
# with its data and draws it once to SVG, without a window, without error or warning (check.hpp).
file(GLOB SIMPLE_LAYOUT_HOST_EXAMPLES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/sources/binaries/sle-examples/sle-example-*.cpp)
foreach (source IN LISTS SIMPLE_LAYOUT_HOST_EXAMPLES)
    get_filename_component(name ${source} NAME_WE)
    if (TARGET ${name})
        add_test(NAME check-${name} COMMAND ${name} --check)
    endif ()
endforeach ()

# Names of font files in UTF-8 on the command line, whatever the code page of the system
if (TARGET sle-example-fonts)
    add_test(NAME example-fonts-utf8 COMMAND ${CMAKE_COMMAND} -DEXAMPLE=$<TARGET_FILE:sle-example-fonts>
            -DFONT=${CMAKE_CURRENT_SOURCE_DIR}/data/fonts/Inter-Regular.ttf
            -DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/fonts-utf8 -P ${CMAKE_CURRENT_SOURCE_DIR}/example-fonts-utf8.cmake)
endif ()

# Applications of the tutorial (tutorial/), checked in the same way.
foreach (name IN ITEMS tutorial-calculator tutorial-flex tutorial-minesweeper tutorial-palette tutorial-tictactoe tutorial-todo)
    if (TARGET ${name})
        add_test(NAME check-${name} COMMAND ${name} --check)
    endif ()
endforeach ()

# Examples (examples/*.layout): each one is loaded and rendered to SVG by the viewer, without error or
# warning. The imported files are in examples/shared/ and are not rendered on their own.
if (TARGET sle-viewer)
    file(GLOB SIMPLE_LAYOUT_EXAMPLES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/examples/*.layout)
    foreach (example IN LISTS SIMPLE_LAYOUT_EXAMPLES)
        get_filename_component(name ${example} NAME_WE)
        add_test(NAME example-${name} COMMAND sle-viewer ${example} --strict
                -o ${CMAKE_CURRENT_BINARY_DIR}/examples/${name}.svg)
    endforeach ()
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/examples)

    # Names in UTF-8 on the command line and in the imports, whatever the code page of the system
    add_test(NAME viewer-utf8 COMMAND ${CMAKE_COMMAND} -DVIEWER=$<TARGET_FILE:sle-viewer>
            -DDIRECTORY=${CMAKE_CURRENT_BINARY_DIR}/utf8 -P ${CMAKE_CURRENT_SOURCE_DIR}/viewer-utf8.cmake)

    # Illustrations of the documentation, in the same way
    file(GLOB SIMPLE_LAYOUT_DOC_IMAGES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/docs/images/*.layout)
    foreach (image IN LISTS SIMPLE_LAYOUT_DOC_IMAGES)
        get_filename_component(name ${image} NAME_WE)
        add_test(NAME doc-image-${name} COMMAND sle-viewer ${image} --strict
                -o ${CMAKE_CURRENT_BINARY_DIR}/doc-images/${name}.svg)
    endforeach ()
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/doc-images)
endif ()

# Code of the illustrations copied in the documentation
add_test(NAME doc-code COMMAND ${CMAKE_COMMAND} -DDOCS=${PROJECT_SOURCE_DIR}/docs
        -P ${PROJECT_SOURCE_DIR}/sources/cmake/doc-images.cmake)
