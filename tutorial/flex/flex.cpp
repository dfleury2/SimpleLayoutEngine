// Tutorial: a playground for Row, Column and flex.
//
// flex.layout shows three items in a real Row or Column, whose properties (gap, justify, align,
// flex-grow, flex-shrink, flex-basis, padding, margin) come from the data, and the controls that change
// them. This file only keeps these values: the positions are computed by the engine, the explanations
// are in the layout.
//
// The layout is read from the sources (FLEX_LAYOUT, set by CMake): edit it, start again, no rebuild.
// Backend chosen by --sdl (default) or --glfw.
#include <sle/engine.hpp>

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "check.hpp"

// --------------------------------------------------------------------------
// Item of the container, with the default values of the language: `flex: 0 0 auto`. The basis in px is
// only used once "auto" is unchecked.
nlohmann::json make_item(const std::string& name, const int padding)
{
    return {
        {"name", name}, {"padding", padding}, {"grow", 0}, {"shrink", 0}, {"basis", 100}, {"basis_auto", true}, {"margin", 0},
    };
}

// --------------------------------------------------------------------------
// Values at start: a Row wider than its three items, of different sizes.
nlohmann::json initial_data()
{
    return {
        {"direction", "row"},
        {"size", 100},
        {"gap", 8},
        {"padding", 0},
        {"justify", "start"},
        {"align", "center"},
        {"items", nlohmann::json::array({make_item("A", 8), make_item("B", 16), make_item("C", 24)})},
    };
}

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // Light colors of the engine, for the controls (Slider, Toggle) on the light window of the layout.
    sle::Engine engine(sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light));
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW, {
                                                                         .title = "Row, Column and flex",
                                                                         .width = 1000,
                                                                         .height = 640,
                                                                     });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Fonts of the layout: Inter (family `ui`, the default one), JetBrains Mono for the code.
    const std::filesystem::path fonts = TUTORIAL_FONT_DIR;
    const bool fonts_loaded = engine.load_font_file(fonts / "Inter-Regular.ttf", {.family = "ui"}) &&
                              engine.load_font_file(fonts / "Inter-Bold.ttf", {.family = "ui", .weight = sle::FontWeight::Bold}) &&
                              engine.load_font_file(fonts / "JetBrainsMono-Regular.ttf", {.family = "mono"});
    if (!fonts_loaded) {
        return EXIT_FAILURE;
    }

    // Properties of the container: each control gives the name of the property and its new value.
    nlohmann::json data = initial_data();
    engine.on("set_text", [&](const std::string& name, const std::string& value) { data[name] = value; });
    engine.on("set_number", [&](const std::string& name, const double value) { data[name] = std::lround(value); });

    // Properties of the item `index`.
    engine.on("set_item",
              [&](const int index, const std::string& name, const double value) { data["items"][index][name] = std::lround(value); });
    engine.on("set_basis_auto", [&](const int index, const bool value) { data["items"][index]["basis_auto"] = value; });

    engine.on("reset", [&] { data = initial_data(); });

    // Loading in strict mode: `data` shows the names that the layout may read.
    if (!engine.load_file(FLEX_LAYOUT, data)) {
        return EXIT_FAILURE;
    }

    // ctest: one drawing to SVG, without a window (check-tutorial-flex).
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
