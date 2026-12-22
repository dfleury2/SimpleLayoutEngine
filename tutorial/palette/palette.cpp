// Tutorial: a color palette.
//
// The host keeps three numbers, the red, green and blue components of a color, and nothing else: the
// shades, the mixes and the color of each caption are computed by palette.layout, with the color
// functions of the language (lighten, darken, mix, contrast). The host also writes the code of the
// color ("#3a7bd5"), the only text the layout cannot build.
//
// The layout is read from the sources (PALETTE_LAYOUT, set by CMake): edit it, start again, no rebuild.
// Backend chosen by --sdl (default) or --glfw.
#include <sle/engine.hpp>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "check.hpp"

// --------------------------------------------------------------------------
// Code of the color of the data, "#rrggbb".
std::string hex_code(const nlohmann::json& data)
{
    return fmt::format("#{:02x}{:02x}{:02x}", data["red"].get<int>(), data["green"].get<int>(), data["blue"].get<int>());
}

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // Light colors of the engine, for the controls (Slider, Button) on the light window of the layout.
    sle::Engine engine(sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light));
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW, {
                                                                         .title = "Palette",
                                                                         .width = 560,
                                                                         .height = 460,
                                                                     });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Font of the layout: Inter, regular and bold faces of the family `ui` (the default family).
    const std::filesystem::path fonts = TUTORIAL_FONT_DIR;
    const bool fonts_loaded = engine.load_font_file(fonts / "Inter-Regular.ttf", {.family = "ui"}) &&
                              engine.load_font_file(fonts / "Inter-Bold.ttf", {.family = "ui", .weight = sle::FontWeight::Bold});
    if (!fonts_loaded) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    // Data drawn by the layout: a blue to start with, and its code.
    nlohmann::json data = {
        {"red", 58},
        {"green", 123},
        {"blue", 213},
    };
    data["hex"] = hex_code(data);

    // Each slider gives the name of its component and its new value.
    engine.on("set_number", [&](const std::string& name, const double value) {
        data[name] = static_cast<int>(std::lround(value));
        data["hex"] = hex_code(data);
    });

    // Loading in strict mode: `data` shows the names that the layout may read.
    if (!engine.load_file(PALETTE_LAYOUT, data)) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    // ctest: one drawing to SVG, without a window (check-tutorial-palette).
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
