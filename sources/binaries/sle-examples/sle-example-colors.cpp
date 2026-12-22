// sle-example-colors: the predefined colors of sle::Colors, in grids: a row per hue and one for the grays, from 100 to
// 900, then white and black. The colors are passed to the layout in the host data. A Slider lightens or darkens those of
// the middle column, with Color::lighten and Color::darken.
//
//     sle-example-colors [--sdl | --glfw]     (SDL3 by default)
//
// Layout: layouts/sle-example-colors.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/color.hpp>
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

#include "check.hpp"
#include "embedded/sle-example-colors.layout.hpp"

namespace {

using sle::Color;
using sle::Colors;

// --------------------------------------------------------------------------
// Color of the data: name and `#RRGGBB` text; the layout chooses the color of the text over it (contrast()).
// --------------------------------------------------------------------------
nlohmann::json swatch(const std::string& name, const Color& color)
{
    return {{"name", name}, {"value", color.to_string()}};
}

// --------------------------------------------------------------------------
// Shades 100 to 900.
// --------------------------------------------------------------------------
nlohmann::json shades(const std::array<Color, 9>& colors)
{
    nlohmann::json result = nlohmann::json::array();
    for (std::size_t i = 0; i < colors.size(); ++i) {
        result.push_back(swatch(std::to_string((i + 1) * 100), colors[i]));
    }
    return result;
}

// --------------------------------------------------------------------------
nlohmann::json hue(const std::string& name, const std::array<Color, 9>& colors)
{
    return {{"name", name}, {"colors", shades(colors)}};
}

// --------------------------------------------------------------------------
// Effect of the level of the Slider: from 0 (white) to 49 (no change), lighten; 50, no change; from 51 (no change) to
// 100 (black), darken.
// --------------------------------------------------------------------------
constexpr int kMiddle = 50;

// --------------------------------------------------------------------------
float lighten_amount(const int level)
{
    return static_cast<float>(49 - level) / 49;
}

// --------------------------------------------------------------------------
float darken_amount(const int level)
{
    return static_cast<float>(level - 51) / 49;
}

// --------------------------------------------------------------------------
Color adjust(const Color& color, const int level)
{
    if (level < kMiddle) {
        return color.lighten(lighten_amount(level));
    }
    if (level > kMiddle) {
        return color.darken(darken_amount(level));
    }
    return color;
}

// --------------------------------------------------------------------------
std::string effect(const int level)
{
    std::array<char, 32> text{};
    if (level < kMiddle) {
        std::snprintf(text.data(), text.size(), "lighten(%.2f)", lighten_amount(level));
    }
    else if (level > kMiddle) {
        std::snprintf(text.data(), text.size(), "darken(%.2f)", darken_amount(level));
    }
    return text.data();
}

// --------------------------------------------------------------------------
// Colors of the middle column, in the order of the rows; that of the grays is apart.
// --------------------------------------------------------------------------
constexpr std::array kHues500 = {Colors::Blue500,   Colors::Indigo500, Colors::Purple500, Colors::Pink500, Colors::Red500,
                                 Colors::Orange500, Colors::Yellow500, Colors::Green500,  Colors::Teal500, Colors::Cyan500};
constexpr std::size_t kColumn500 = 4;

// --------------------------------------------------------------------------
void set_level(nlohmann::json& data, const int level)
{
    data["level"] = level;
    data["effect"] = effect(level);
    for (std::size_t i = 0; i < kHues500.size(); ++i) {
        data["hues"][i]["colors"][kColumn500] = swatch("500", adjust(kHues500[i], level));
    }
    data["grays"][kColumn500] = swatch("500", adjust(Colors::Gray500, level));
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout colors ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 1000,
                       .height = 680,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json hues = nlohmann::json::array({
        hue("Blue", {Colors::Blue100, Colors::Blue200, Colors::Blue300, Colors::Blue400, Colors::Blue500, Colors::Blue600, Colors::Blue700,
                     Colors::Blue800, Colors::Blue900}),
        hue("Indigo", {Colors::Indigo100, Colors::Indigo200, Colors::Indigo300, Colors::Indigo400, Colors::Indigo500, Colors::Indigo600,
                       Colors::Indigo700, Colors::Indigo800, Colors::Indigo900}),
        hue("Purple", {Colors::Purple100, Colors::Purple200, Colors::Purple300, Colors::Purple400, Colors::Purple500, Colors::Purple600,
                       Colors::Purple700, Colors::Purple800, Colors::Purple900}),
        hue("Pink", {Colors::Pink100, Colors::Pink200, Colors::Pink300, Colors::Pink400, Colors::Pink500, Colors::Pink600, Colors::Pink700,
                     Colors::Pink800, Colors::Pink900}),
        hue("Red", {Colors::Red100, Colors::Red200, Colors::Red300, Colors::Red400, Colors::Red500, Colors::Red600, Colors::Red700,
                    Colors::Red800, Colors::Red900}),
        hue("Orange", {Colors::Orange100, Colors::Orange200, Colors::Orange300, Colors::Orange400, Colors::Orange500, Colors::Orange600,
                       Colors::Orange700, Colors::Orange800, Colors::Orange900}),
        hue("Yellow", {Colors::Yellow100, Colors::Yellow200, Colors::Yellow300, Colors::Yellow400, Colors::Yellow500, Colors::Yellow600,
                       Colors::Yellow700, Colors::Yellow800, Colors::Yellow900}),
        hue("Green", {Colors::Green100, Colors::Green200, Colors::Green300, Colors::Green400, Colors::Green500, Colors::Green600,
                      Colors::Green700, Colors::Green800, Colors::Green900}),
        hue("Teal", {Colors::Teal100, Colors::Teal200, Colors::Teal300, Colors::Teal400, Colors::Teal500, Colors::Teal600, Colors::Teal700,
                     Colors::Teal800, Colors::Teal900}),
        hue("Cyan", {Colors::Cyan100, Colors::Cyan200, Colors::Cyan300, Colors::Cyan400, Colors::Cyan500, Colors::Cyan600, Colors::Cyan700,
                     Colors::Cyan800, Colors::Cyan900}),
    });
    nlohmann::json data = {
        {"hues", std::move(hues)},
        {"grays", shades({Colors::Gray100, Colors::Gray200, Colors::Gray300, Colors::Gray400, Colors::Gray500, Colors::Gray600,
                          Colors::Gray700, Colors::Gray800, Colors::Gray900})},
        {"extremes", nlohmann::json::array({swatch("White", Colors::White), swatch("Black", Colors::Black)})},
    };
    set_level(data, kMiddle);
    engine.on("set_level", [&](const double value) { set_level(data, static_cast<int>(std::lround(value))); });

    if (!engine.load_text(kLayout, data, "sle-example-colors.layout")) {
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
