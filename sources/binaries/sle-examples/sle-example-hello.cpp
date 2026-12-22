// sle-example-hello: the smallest SimpleLayout host. A layout file, a centered button; a
// click on the button writes "Hello World!" on the console. Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-hello.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-hello.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("Hello SimpleLayout ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    engine.on("hello", [](const std::string& name) {
        // hello function from the layout
        fmt::println("Hello {}", name);
    });

    if (!engine.load_text(kLayout, "sle-example-hello.layout")) {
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
