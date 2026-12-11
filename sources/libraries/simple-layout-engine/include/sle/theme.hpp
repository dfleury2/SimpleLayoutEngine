#pragma once

#include <sle/color.hpp>
#include <sle/font_metrics.hpp>
#include <sle/geometry.hpp>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Appearance given by the host: the six colors of the engine (ThemeOptions), font families and icons.
namespace sle {

// --------------------------------------------------------------------------
// Icon: shapes drawn on a 24 × 24 grid, filled or stroked.
// --------------------------------------------------------------------------
struct IconShape
{
    std::vector<PathCmd> path;
    bool fill = false;
};

// --------------------------------------------------------------------------
using IconDef = std::vector<IconShape>;

// --------------------------------------------------------------------------
// Colors of the engine (language § 11.2), named by their role: the only color names of the language, used by the
// fallbacks of the properties and by the parts that the engine draws without a property.
// --------------------------------------------------------------------------
enum class EngineColor {
    Background,
    Foreground,
    Control,
    Border,
    Primary,
    Muted,
};

// --------------------------------------------------------------------------
// The six colors, in the order of the language.
// --------------------------------------------------------------------------
inline constexpr std::array kEngineColors = {EngineColor::Background, EngineColor::Foreground, EngineColor::Control,
                                             EngineColor::Border,     EngineColor::Primary,    EngineColor::Muted};

// --------------------------------------------------------------------------
// Name of a color of the engine in the language ("background"…), and the color of a name, if it is one.
// --------------------------------------------------------------------------
[[nodiscard]] const std::string& engine_color_name(EngineColor color);
[[nodiscard]] std::optional<EngineColor> find_engine_color(std::string_view name);

// --------------------------------------------------------------------------
// Colors from which ThemeOptions::CreateTheme() computes the six colors of the engine; by default, those of
// Bootstrap 5.3.
// --------------------------------------------------------------------------
struct ThemeColor
{
    Color primary = Colors::Blue;
    Color secondary = Colors::Gray600;
    Color success = Colors::Green;
    Color info = Colors::Cyan;
    Color warning = Colors::Yellow;
    Color danger = Colors::Red;
    Color light = Colors::Gray100;   // lightest background, and text of the dark mode
    Color dark = Colors::Gray900;    // background of the dark mode, and text of the light mode
};

// --------------------------------------------------------------------------
// Dark background and light text, or the opposite.
// --------------------------------------------------------------------------
enum class ColorMode {
    Dark,
    Light,
};

// --------------------------------------------------------------------------
// The six colors of the engine, given to its constructor and fixed afterwards. By default, the dark colors of
// Dear ImGui (ImGui::StyleColorsDark()), those with an alpha blended over its window background (WindowBg, 0F0F0F):
// Button (4296FA at 40%) → 23456D, Border (6E6E80 at 50%) → 3F3F48.
// --------------------------------------------------------------------------
struct ThemeOptions
{
    Color background = Color::rgb(0x0F0F0F);   // WindowBg
    Color foreground = Colors::White;          // Text
    Color control = Color::rgb(0x23456D);      // Button
    Color border = Color::rgb(0x3F3F48);       // Border
    Color primary = Color::rgb(0x4296FA);      // CheckMark
    Color muted = Color::rgb(0x808080);        // TextDisabled

    [[nodiscard]] Color get(EngineColor color) const;

    // The six colors computed from eight of them with the rules of Bootstrap 5.3 (language § 11.4): `background`
    // is the body background, `foreground` the body text, `control` the secondary background, `border` the border
    // color, `muted` the secondary text; `primary` is that of `colors`.
    [[nodiscard]] static ThemeOptions CreateTheme(const ThemeColor& colors, ColorMode mode);

    bool operator==(const ThemeOptions&) const = default;
};

}   // namespace sle
