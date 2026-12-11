# sle-player: .layout drawn in an SDL3 or GLFW window by Dear ImGui (Engine::run_loop), with the interactions
# (click, Toggle, Combo, Slider, TextEdit); the triggered actions are written on the console.
# Optional: SIMPLE_LAYOUT_BUILD_PLAYER (Conan option with_player).
find_package(CLI11 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)

add_executable(sle-player
        interaction.cpp
        interaction.hpp
        main.cpp
)
target_link_libraries(sle-player PRIVATE sle-lib-demo sle::sle CLI11::CLI11 fmt::fmt)

install(TARGETS sle-player RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
simple_layout_install_demo_fonts()
