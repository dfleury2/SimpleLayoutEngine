// sle-example-multiple-screens: three screens in a single layout (home, song, settings), changed by
// Engine::show from the actions. The list of the home screen keeps its scroll position on return.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-multiple-screens.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-multiple-screens.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout screens ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 480,
                       .height = 320,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"metronome", true},
        {"songs", nlohmann::json::array()},
    };
    for (int i = 1; i <= 20; ++i) {
        data["songs"].push_back({{"title", "Song " + std::to_string(i)}, {"tempo", 80 + 5 * i}});
    }
    data["song"] = data["songs"][0];   // song displayed by the screen #song

    engine.on("open_song", [&](const std::size_t index) {
        fmt::println("open_song({})", index);
        data["song"] = data["songs"].at(index);
        engine.show("song");
    });
    engine.on("open_settings", [&] {
        fmt::println("open_settings()");
        engine.show("settings");
    });
    engine.on("back", [&] {
        fmt::println("back()");
        engine.show("home");
    });
    engine.on("set_metronome", [&](const bool value) {
        fmt::println("set_metronome({})", value);
        data["metronome"] = value;
    });

    if (!engine.load_text(kLayout, data, "sle-example-multiple-screens.layout") || !engine.show("home")) {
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
