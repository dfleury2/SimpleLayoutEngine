// sle-example-theme: the six colors of the engine computed by ThemeOptions::CreateTheme from eight of them, with the
// rules of Bootstrap. Two engines, one dark and one light, show the same layout in two windows drawn by one loop
// (sle::run). The palette is chosen on the command line; the colors of an engine are fixed once it is created.
//
//     sle-example-theme [--sdl | --glfw] [palette]     (SDL3 by default; palette: Bootstrap, Ocean, Forest, Sunset,
//                                                       Grape, Graphite)
//
// Layout: layouts/sle-example-theme.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/color.hpp>
#include <sle/engine.hpp>
#include <sle/theme.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-theme.layout.hpp"

namespace {

using sle::Color;

// --------------------------------------------------------------------------
// Eight colors, from which the six colors of the engine are computed.
// --------------------------------------------------------------------------
struct NamedColors
{
    const char* name;
    sle::ThemeColor colors;
};

// --------------------------------------------------------------------------
const std::array kPalettes = {
    NamedColors{.name = "Bootstrap", .colors = {}},
    NamedColors{
        .name = "Ocean",
        .colors =
            {
                .primary = Color::rgb(0x0E7490),
                .secondary = Color::rgb(0x64748B),
                .success = Color::rgb(0x0F766E),
                .info = Color::rgb(0x38BDF8),
                .warning = Color::rgb(0xFBBF24),
                .danger = Color::rgb(0xE11D48),
                .light = Color::rgb(0xF0F9FF),
                .dark = Color::rgb(0x0B1F33),
            },
    },
    NamedColors{
        .name = "Forest",
        .colors =
            {
                .primary = Color::rgb(0x3F7D3A),
                .secondary = Color::rgb(0x7A7259),
                .success = Color::rgb(0x84CC16),
                .info = Color::rgb(0x5EAAA8),
                .warning = Color::rgb(0xE0A526),
                .danger = Color::rgb(0xB4432F),
                .light = Color::rgb(0xF7F5EA),
                .dark = Color::rgb(0x1E2A1F),
            },
    },
    NamedColors{
        .name = "Sunset",
        .colors =
            {
                .primary = Color::rgb(0xEA580C),
                .secondary = Color::rgb(0x8D6E63),
                .success = Color::rgb(0x65A30D),
                .info = Color::rgb(0xF472B6),
                .warning = Color::rgb(0xFACC15),
                .danger = Color::rgb(0xBE123C),
                .light = Color::rgb(0xFFF7ED),
                .dark = Color::rgb(0x2D1B2E),
            },
    },
    NamedColors{
        .name = "Grape",
        .colors =
            {
                .primary = Color::rgb(0x7C3AED),
                .secondary = Color::rgb(0x71698A),
                .success = Color::rgb(0x10B981),
                .info = Color::rgb(0x818CF8),
                .warning = Color::rgb(0xF59E0B),
                .danger = Color::rgb(0xDB2777),
                .light = Color::rgb(0xF5F3FF),
                .dark = Color::rgb(0x1E1833),
            },
    },
    NamedColors{
        .name = "Graphite",
        .colors =
            {
                .primary = Color::rgb(0x525252),
                .secondary = Color::rgb(0x737373),
                .success = Color::rgb(0x6B8F71),
                .info = Color::rgb(0x7C93A8),
                .warning = Color::rgb(0xC2A25A),
                .danger = Color::rgb(0xA65D57),
                .light = Color::rgb(0xFAFAFA),
                .dark = Color::rgb(0x171717),
            },
    },
};

// --------------------------------------------------------------------------
// Writes the six colors of an engine on the console.
// --------------------------------------------------------------------------
void dump_colors(const std::string& title, const sle::ThemeOptions& colors)
{
    fmt::println("{}", title);
    for (const sle::EngineColor color : sle::kEngineColors) {
        fmt::println("  {} : {}", sle::engine_color_name(color), colors.get(color).to_string());
    }
    std::fflush(stdout);
}

// --------------------------------------------------------------------------
// Actions of an engine, which write on the console and modify the data of its window.
// --------------------------------------------------------------------------
void register_actions(sle::Engine& engine, nlohmann::json& data, const std::string& title)
{
    engine.on("report", [&data](const std::string& text) {
        fmt::println("{}", text);
        data["event"] = text;
    });
    engine.on("dump_colors", [&engine, title] { dump_colors(title, engine.colors()); });
    engine.on("set_on", [&data](const bool on) { data["on"] = on; });
    engine.on("set_level", [&data](const double value) { data["level"] = value; });
    engine.on("set_choice", [&data](const int index) { data["choice"] = index; });
    engine.on("set_text", [&data](const std::string& text) { data["text"] = text; });
}

// --------------------------------------------------------------------------
bool load(sle::Engine& engine, const nlohmann::json& data)
{
    if (engine.load_text(kLayout, data, "sle-example-theme.layout")) {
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
    bool is_sdl = true;
    const NamedColors* palette = &kPalettes[0];
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--check") {
            continue;
        }
        if (arg == "--glfw" || arg == "--sdl") {
            is_sdl = arg == "--sdl";
            continue;
        }
        palette = nullptr;
        for (const NamedColors& p : kPalettes) {
            if (arg == p.name) {
                palette = &p;
            }
        }
        if (!palette) {
            fmt::println(stderr, "unknown palette: {}", arg);
            return EXIT_FAILURE;
        }
    }
    const sle::Backend backend = is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW;
    const std::string suffix = std::string(" - ") + palette->name + (is_sdl ? " (SDL)" : " (GLFW)");

    const auto make_data = [](const char* mode) {
        return nlohmann::json{
            {"mode", mode},       {"event", "none"}, {"on", true}, {"level", 40}, {"choice", 0}, {"choices", {"First", "Second", "Third"}},
            {"text", "TextEdit"},
        };
    };
    nlohmann::json dark_data = make_data("Dark");
    nlohmann::json light_data = make_data("Light");

    sle::Engine dark(sle::ThemeOptions::CreateTheme(palette->colors, sle::ColorMode::Dark));
    dark.backend(backend, {.title = "Dark" + suffix, .width = 480, .height = 520, .x = 100, .y = 100});
    dark.debug_tools(true);   // F1: ID stack of ImGui
    register_actions(dark, dark_data, "Dark");

    sle::Engine light(sle::ThemeOptions::CreateTheme(palette->colors, sle::ColorMode::Light));
    light.backend(backend, {.title = "Light" + suffix, .width = 480, .height = 520, .x = 600, .y = 100});
    light.debug_tools(true);   // F1: ID stack of ImGui
    register_actions(light, light_data, "Light");

    if (!load(dark, dark_data) || !load(light, light_data)) {
        return EXIT_FAILURE;
    }
    if (sle_example::check_requested(argc, argv)) {
        const bool dark_ok = sle_example::check(dark, dark_data);
        return dark_ok && sle_example::check(light, light_data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    const sle::EngineRun engines[] = {{dark, dark_data}, {light, light_data}};
    return sle::run(engines);
}
