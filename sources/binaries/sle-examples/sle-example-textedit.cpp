// sle-example-textedit: multiline TextEdit. The typed text is kept in the host data; Enter inserts a line
// break, the "Write to console" button writes the text on the console, "Clear" empties it.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-textedit.layout, embedded at build time (simple_layout_embed, kLayout).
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
#include "embedded/sle-example-textedit.layout.hpp"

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
                       .title = std::string("SimpleLayout TextEdit ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 480,
                       .height = 320,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"notes", "First line\nSecond line\nThird line"},
    };

    engine.on("edit", [&data](const std::string& text) {
        // Add text
        fmt::println("{}", text);
        data["notes"] = text;
    });

    engine.on("show", [](const std::string& text) {
        // Display text on terminal
        fmt::println("{}", text);
    });

    engine.on("clear", [&data] { data["notes"] = ""; });

    if (!engine.load_text(kLayout, data, "sle-example-textedit.layout")) {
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
