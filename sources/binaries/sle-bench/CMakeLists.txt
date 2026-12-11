# sle-bench: time per frame of .layout files (demo theme), launched by scripts/bench.py. Built with the viewer
# (SIMPLE_LAYOUT_BUILD_VIEWER), not installed.
find_package(CLI11 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)

add_executable(sle-bench main.cpp)
target_link_libraries(sle-bench PRIVATE sle-lib-demo sle::sle CLI11::CLI11 fmt::fmt)
