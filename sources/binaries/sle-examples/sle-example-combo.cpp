// sle-example-combo: open lists of Combo nodes, short and long, at the top, in the middle and at the bottom of the
// window. A list taller than the room keeps the rows that fit and scrolls (wheel, bar); it opens on the chosen item.
// Each choice is written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-combo.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   // SetConsoleOutputCP
#endif

#include "check.hpp"
#include "embedded/sle-example-combo.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Items "Item 1" to "Item <count>".
// --------------------------------------------------------------------------
nlohmann::json items(const int count)
{
    nlohmann::json out = nlohmann::json::array();
    for (int i = 1; i <= count; ++i) {
        out.push_back("Item " + std::to_string(i));
    }
    return out;
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout combo ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 640,
                       .height = 480,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"short", items(5)}, {"medium", items(15)}, {"long", items(40)}, {"short_index", 0}, {"medium_index", 0}, {"long_index", 0},
    };

    engine.on("choose", [&data](const std::string& name, const int index) {
        fmt::println("{} = {}", name, index);
        data[name] = index;
    });

    if (!engine.load_text(kLayout, data, "sle-example-combo.layout")) {
        for (const auto& d : engine.diagnostics()) {
            fmt::println(stderr, "{}", d.to_string());
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
