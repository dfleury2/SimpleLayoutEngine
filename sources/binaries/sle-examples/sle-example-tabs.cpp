// sle-example-tabs: two Tabs. On the left, without `value`: the engine keeps the chosen tab, `change` only tells the
// host; a disabled tab, a tab shown by a Toggle, a tooltip, a context menu on a tab and a nested Tabs. On the right,
// with `value`: the host keeps the tab in its data, chosen by the bar or by two buttons, the tabs drawn as pills by
// :checked. Each change is written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-tabs.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <iostream>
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
#include "embedded/sle-example-tabs.layout.hpp"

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
                       .title = std::string("SimpleLayout tabs ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 760,
                       .height = 360,
                   });

    // Settings of the left Tabs, and the pages of the right one with the chosen page.
    const nlohmann::json pages = {"Mixer", "Editor", "Score", "Notes"};
    nlohmann::json data = {{"show_midi", true}, {"metronome", false},    {"volume", 70},
                           {"pages", pages},    {"count", pages.size()}, {"page", 0}};

    // Tab chosen in a Tabs kept by the engine: written only.
    engine.on("tab_changed", [](const std::string& tabs, const int index) {
        // On tab_changed
        std::cout << tabs << ": tab " << index << std::endl;
    });

    // Data modified by the layout.
    engine.on("set_bool", [&data](const std::string& name, const bool value) {
        // set_bool
        std::cout << name << " = " << std::boolalpha << value << std::endl;
        data[name] = value;
    });

    engine.on("set_number", [&data](const std::string& name, const double value) {
        // set_number
        std::cout << name << " = " << value << std::endl;
        data[name] = value;
    });
    engine.on("log", [](const std::string& text) {
        // log
        std::cout << text << std::endl;
    });

    if (!engine.load_text(kLayout, data, "sle-example-tabs.layout")) {
        for (const auto& diagnostic : engine.diagnostics()) {
            std::cerr << diagnostic.to_string() << std::endl;
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
