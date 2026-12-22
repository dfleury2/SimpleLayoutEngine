// sle-example-tooltip: tooltips of a toolbar, of labels, under a zoom, at the edges of the window, in a Dialog and in
// an Overlay; the appearance is given by the type style `Tooltip` of the layout.
//
//     sle-example-tooltip [--sdl | --glfw]     (SDL3 by default)
//
// Layout: layouts/sle-example-tooltip.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-tooltip.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout tooltip ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 720,
                       .height = 480,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"track", 3},    {"path", "songs/blue-bossa.mid"},
        {"long", false}, {"long_text", "A long tooltip, wider than the max-width of the type style Tooltip: it is truncated at the end"},
        {"volume", 50},  {"open", {{"dialog", false}, {"overlay", false}}},
    };

    engine.on("act", [](const std::string& name) { fmt::println("{}", name); });
    engine.on("set_long", [&](const bool value) { data["long"] = value; });
    engine.on("set_volume", [&](const double value) { data["volume"] = value; });
    engine.on("set_open", [&](const std::string& name, const bool open) { data["open"][name] = open; });

    if (!engine.load_text(kLayout, data, "sle-example-tooltip.layout")) {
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
