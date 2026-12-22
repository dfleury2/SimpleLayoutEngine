// sle-example-slider: Slider nodes with and without `step`: integer value by default, other gaps on request;
// `max - min` is a multiple of `step`. Each row shows the properties, the Slider, and the value kept in the host
// data; each change is written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-slider.layout, embedded at build time (simple_layout_embed, kLayout).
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
#include "embedded/sle-example-slider.layout.hpp"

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
                       .title = std::string("SimpleLayout slider ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 640,
                       .height = 480,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"percent", 50}, {"pan", 0},   {"frequency", 440}, {"offset", 0.5},  {"steps", 2.5},
        {"gain", 0.5},   {"speed", 1}, {"semitones", 0.5}, {"depth", 0.125},
    };

    engine.on("set_number", [&data](const std::string& name, const double value) {
        fmt::println("{} = {}", name, value);
        data[name] = value;
    });

    if (!engine.load_text(kLayout, data, "sle-example-slider.layout")) {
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
