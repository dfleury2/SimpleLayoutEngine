// sle-example-import: imports from the memory tree. The files of layouts/shared/ are embedded at build time
// (simple_layout_embed_tree, kSources) and given to Engine::add_source; the layout imports one of them, which
// imports the other one, next to it. The button writes the paths of the memory tree on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-import.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-import.layout.hpp"
#include "embedded/sle-example-import.sources.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout Import ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 520,
                       .height = 300,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Memory tree, before loading: "shared/styles.layout", "shared/widgets.layout".
    for (const auto& [path, text] : kSources) {
        engine.add_source(path, text);
    }

    engine.on("list_sources", [] {
        for (const auto& [path, text] : kSources) {
            fmt::println("{} ({} bytes)", path, text.size());
        }
    });

    if (!engine.load_text(kLayout, "sle-example-import.layout")) {
        for (const auto& d : engine.diagnostics()) {
            fmt::println(stderr, "{}", d.to_string());
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run();
}
