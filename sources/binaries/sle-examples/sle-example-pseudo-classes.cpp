// sle-example-pseudo-classes: `:hover`, `:pressed`, `:checked` and `:focus`, cases to be checked by hand. Each row gives the number of
// the case and what must happen. The last event is displayed at the top, and on the console.
//
//     sle-example-pseudo-classes [--sdl | --glfw]     (SDL3 by default)
//
// Layout: layouts/sle-example-pseudo-classes.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-pseudo-classes.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout pseudo-classes ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 1160,
                       .height = 900,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"event", "none"},
        {"count", 0},
        {"alternate", true},
        {"toggle", true},
        {"slider", 50},
        {"combo", 0},
        {"items", {"one", "two", "three"}},
        {"text", "edit me"},
        {"dialog", false},
        {"overlay", false},
        {"lines", {1, 2, 3, 4, 5, 6}},
    };

    const auto show = [&](const std::string& text) {
        fmt::println("{}", text);
        data["event"] = text;
        data["count"] = data["count"].get<int>() + 1;
    };
    engine.on("report", [&](const std::string& text) { show(text); });
    engine.on("toggle", [&](const std::string& name) {
        data[name] = !data[name].get<bool>();
        show("toggle " + name);
    });
    engine.on("set_bool", [&](const std::string& name, const bool value) {
        data[name] = value;
        show("set " + name);
    });
    engine.on("set_number", [&](const std::string& name, const double value) {
        data[name] = value;
        show("set " + name);
    });
    engine.on("set_text", [&](const std::string& name, const std::string& value) {
        data[name] = value;
        show("set " + name);
    });

    if (!engine.load_text(kLayout, data, "sle-example-pseudo-classes.layout")) {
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
