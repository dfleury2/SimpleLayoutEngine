// sle-example-dialog: two non-modal Dialog nodes (mixer, notes) that are moved by their title bar, and a modal
// one, in an Overlay. The actions change the booleans read by `visible`.
//
//     sle-example-dialog [--sdl | --glfw]     (SDL3 by default)
//
// Layout: layouts/sle-example-dialog.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-dialog.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout dialog ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 640,
                       .height = 400,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    const nlohmann::json defaults = {{"volume", 50}, {"pan", 0}, {"notes", "some text"}};
    nlohmann::json data = defaults;
    data["open"] = {{"mixer", true}, {"notes", true}, {"confirm", false}};
    data["lines"] = nlohmann::json::array();
    for (int i = 1; i <= 40; ++i) {
        data["lines"].push_back(i);
    }

    engine.on("set_open", [&](const std::string& name, const bool open) {
        const char* state = open ? "opened" : "closed";
        fmt::println("{} {}", name, state);
        data["open"][name] = open;
    });
    engine.on("choose", [](const int line) { fmt::println("line {}", line); });
    engine.on("set_volume", [&](const double value) { data["volume"] = value; });
    engine.on("set_pan", [&](const double value) { data["pan"] = value; });
    engine.on("set_notes", [&](const std::string& value) { data["notes"] = value; });
    engine.on("reset", [&] {
        fmt::println("reset");
        data.update(defaults);
        data["open"]["confirm"] = false;
    });

    if (!engine.load_text(kLayout, data, "sle-example-dialog.layout")) {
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
