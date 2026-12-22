// sle-example-image: PNG images. Those of the layout, image("images/logo.png"), are files searched in the folder of
// the layouts (Engine::add_import_dir); the covers of the tracks are loaded by the host under a name
// (Engine::load_image_file), that the layout reads from the data. A click on a track shows its cover in large.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-image.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-image.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout Image ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 640,
                       .height = 440,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Images of the layout: found by their path. Images of the data: loaded under a name.
    const std::filesystem::path layouts = SIMPLE_LAYOUT_EXAMPLE_LAYOUT_DIR;
    engine.add_import_dir(layouts);
    engine.load_image_file("day", layouts / "images/landscape.png");
    engine.load_image_file("night", layouts / "images/night.png");

    nlohmann::json data = {
        {"cover", "day"},
        {"tracks",
         {
             {{"title", "Morning"}, {"cover", "day"}},
             {{"title", "Midnight"}, {"cover", "night"}},
         }},
    };
    engine.on("show_cover", [&](const std::string& cover) { data["cover"] = cover; });
    engine.on("play", [] { fmt::println("play"); });

    if (!engine.load_text(kLayout, "sle-example-image.layout")) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
