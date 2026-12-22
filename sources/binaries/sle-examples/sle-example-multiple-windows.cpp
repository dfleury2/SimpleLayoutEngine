// sle-example-multiple-windows: two engines, each with its own layout and its own colors, in two windows drawn by
// one loop (sle::run). The data is shared: the "Controls" window changes a counter and a message, the "Display"
// window shows them, and can change the counter too. Each window can be closed alone, by the user or by quit(),
// and the "Display" window opened again from the "Controls" one (reopen()); the program ends when both are
// closed. Backend chosen by --sdl (default) or --glfw, the same for both windows.
//
// Layouts: layouts/sle-example-multiple-windows-controls.layout and
// layouts/sle-example-multiple-windows-display.layout, embedded at build time (simple_layout_embed).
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
#include "embedded/sle-example-multiple-windows-controls.layout.hpp"
#include "embedded/sle-example-multiple-windows-display.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Loads `layout` in `engine`, diagnostics on the standard error on failure.
// --------------------------------------------------------------------------
bool load(sle::Engine& engine, const std::string& layout, const nlohmann::json& data, const std::string& name)
{
    if (engine.load_text(layout, data, name)) {
        return true;
    }
    for (const auto& d : engine.diagnostics()) {
        fmt::println(stderr, "{}", d.to_string());
    }
    return false;
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));
    const sle::Backend backend = is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW;
    const std::string suffix = is_sdl ? " (SDL)" : " (GLFW)";

    // Data shared by the two windows.
    nlohmann::json data = {
        {"count", 0},
        {"message", "Hello from the controls"},
    };

    // Two engines: one window each, side by side.
    sle::Engine controls;
    controls.backend(backend, {.title = "Controls" + suffix, .width = 460, .height = 260, .x = 100, .y = 100});
    controls.debug_tools(true);   // F1: ID stack of ImGui

    sle::Engine display(sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light));
    display.backend(backend, {.title = "Display" + suffix, .width = 320, .height = 260, .x = 600, .y = 100});
    display.debug_tools(true);   // F1: ID stack of ImGui

    // Actions: those of an engine can modify the data drawn by the other one, or close it.
    const auto add = [&data](const int n) {
        data["count"] = data["count"].get<int>() + n;
        fmt::println("count = {}", data["count"].dump());
    };
    controls.on("add", add);
    controls.on("reset", [&data] { data["count"] = 0; });
    controls.on("set_message", [&data](const std::string& text) { data["message"] = text; });
    controls.on("open_display", [&display] { display.reopen(); });   // no effect if it is open
    controls.on("close_display", [&display] { display.quit(); });
    controls.on("close_all", [&] {
        display.quit();
        controls.quit();
    });
    display.on("add", add);
    display.on("close", [&display] { display.quit(); });

    if (!load(controls, kControlsLayout, data, "sle-example-multiple-windows-controls.layout") ||
        !load(display, kDisplayLayout, data, "sle-example-multiple-windows-display.layout")) {
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        const bool controls_ok = sle_example::check(controls, data);
        return controls_ok && sle_example::check(display, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    const sle::EngineRun engines[] = {{controls, data}, {display, data}};
    return sle::run(engines);
}
