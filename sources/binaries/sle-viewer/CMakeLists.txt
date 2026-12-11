# sle-viewer: .layout → SVG.
# Optional: SIMPLE_LAYOUT_BUILD_VIEWER (Conan option with_viewer).
find_package(CLI11 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)

add_executable(sle-viewer main.cpp)
target_link_libraries(sle-viewer PRIVATE sle-lib-demo sle::sle CLI11::CLI11 fmt::fmt)

# Illustrations of docs/language.md: target docs-images (not built by default), SVG written next to each
# docs/images/*.layout, whose first line gives the size ("// 640x110: title"), then code of the .layout
# files copied in the documentation.
file(GLOB SIMPLE_LAYOUT_DOC_IMAGES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/docs/images/*.layout)
set(commands)
foreach (image IN LISTS SIMPLE_LAYOUT_DOC_IMAGES)
    file(STRINGS ${image} first LIMIT_COUNT 1)
    if (NOT first MATCHES "^// ([0-9]+x[0-9]+):")
        message(FATAL_ERROR "${image}: size expected on the first line (// 640x110: title)")
    endif ()
    set(size ${CMAKE_MATCH_1})
    cmake_path(REPLACE_EXTENSION image LAST_ONLY svg OUTPUT_VARIABLE output)
    list(APPEND commands COMMAND sle-viewer ${image} --strict --no-embed-fonts --size ${size} -o ${output})
endforeach ()
add_custom_target(docs-images ${commands}
        COMMAND ${CMAKE_COMMAND} -DDOCS=${PROJECT_SOURCE_DIR}/docs -DUPDATE=ON
                -P ${PROJECT_SOURCE_DIR}/sources/cmake/doc-images.cmake
        VERBATIM)

# Renders shown in examples/README.md: target examples-images (not built by default), SVG of each
# examples/*.layout written in examples/images/, at the default size of the viewer, as the test example-<name>.
file(GLOB SIMPLE_LAYOUT_EXAMPLES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/examples/*.layout)
set(commands)
foreach (example IN LISTS SIMPLE_LAYOUT_EXAMPLES)
    get_filename_component(name ${example} NAME_WE)
    list(APPEND commands COMMAND sle-viewer ${example} --strict --no-embed-fonts
            -o ${PROJECT_SOURCE_DIR}/examples/images/${name}.svg)
endforeach ()
add_custom_target(examples-images
        COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_SOURCE_DIR}/examples/images
        ${commands}
        VERBATIM)

install(TARGETS sle-viewer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
simple_layout_install_demo_fonts()
