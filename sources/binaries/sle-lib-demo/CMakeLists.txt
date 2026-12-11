# sle-lib-demo: demo host shared by the viewer and the player (theme, fonts, data document). Internal library,
# neither installed nor exported by the Conan package.
find_package(fmt CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(sle-lib-demo STATIC
        demo_host.cpp
        demo_host.hpp
        demo_theme.cpp
        demo_theme.hpp
)
target_include_directories(sle-lib-demo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sle-lib-demo PUBLIC sle::sle nlohmann_json::nlohmann_json PRIVATE fmt::fmt)

# Fonts of the demo (families "ui" = Inter and "mono" = JetBrains Mono, four faces each): those of the tests in the
# source tree, or bin/fonts once installed (see simple_layout_install_demo_fonts).
set(SIMPLE_LAYOUT_DEMO_FONT_SOURCE_DIR "${PROJECT_SOURCE_DIR}/sources/tests/data/fonts" CACHE INTERNAL "")
target_compile_definitions(sle-lib-demo PRIVATE SIMPLE_LAYOUT_DEMO_FONT_DIR="${SIMPLE_LAYOUT_DEMO_FONT_SOURCE_DIR}")

# simple_layout_install_demo_fonts(): installs the fonts of the demo and their licenses in bin/fonts, next to the demo
# executables.
function(simple_layout_install_demo_fonts)
    set(files)
    foreach(family Inter JetBrainsMono)
        foreach(face Regular Bold Italic BoldItalic)
            list(APPEND files ${SIMPLE_LAYOUT_DEMO_FONT_SOURCE_DIR}/${family}-${face}.ttf)
        endforeach()
        list(APPEND files ${SIMPLE_LAYOUT_DEMO_FONT_SOURCE_DIR}/OFL-${family}.txt)
    endforeach()
    install(FILES ${files} DESTINATION ${CMAKE_INSTALL_BINDIR}/fonts)
endfunction()
