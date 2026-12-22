// sle-example-stack: what a Stack is for. Its children are drawn on top of one another, in the order of the file,
// and placed by `anchor`, `x` and `y`. With `:hover` and `:pressed`, to check which one reacts.
//
//     sle-example-stack [--sdl | --glfw]     (SDL3 by default)
//
// Layout: layouts/sle-example-stack.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-stack.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout stack ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 1200,
                       .height = 760,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // `place`: number of white keys on the left of the black key.
    nlohmann::json data = {
        {"event", "none"},
        {"count", 0},
        {"messages", 3},
        {"alerts", 12},
        {"whites", {"C", "D", "E", "F", "G", "A", "B"}},
        {"blacks",
         {
             {{"name", "C#"}, {"place", 1}},
             {{"name", "D#"}, {"place", 2}},
             {{"name", "F#"}, {"place", 4}},
             {{"name", "G#"}, {"place", 5}},
             {{"name", "A#"}, {"place", 6}},
         }},
        {"level", 40},
        {"option", true},
        {"busy", true},
    };

    const auto report = [&](const std::string& text) {
        fmt::println("{}", text);
        data["event"] = text;
        data["count"] = data["count"].get<int>() + 1;
    };
    engine.on("report", [&](const std::string& text) { report(text); });
    engine.on("read", [&](const std::string& name) {
        data[name] = 0;
        report("read " + name);
    });
    engine.on("set_level", [&](const int level) {
        data["level"] = std::clamp(level, 0, 100);
        report("level");
    });
    engine.on("set_option", [&](const bool value) {
        data["option"] = value;
        report("option");
    });
    engine.on("set_busy", [&](const bool value) {
        data["busy"] = value;
        report("veil");
    });

    if (!engine.load_text(kLayout, data, "sle-example-stack.layout")) {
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
