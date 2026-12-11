#pragma once

#include <sle/color.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>

// Computations behind Color: sRGB, linear RGB and OKLCH conversions, and reading of `rgb(…)`.
namespace sle {

// --------------------------------------------------------------------------
// OKLCH color, without opacity: lightness from 0 to 1, chroma, hue in radians. Matrices of Björn Ottosson
// (https://bottosson.github.io/posts/oklab/).
// --------------------------------------------------------------------------
struct Oklch
{
    double lightness = 0;
    double chroma = 0;
    double hue = 0;
};

// --------------------------------------------------------------------------
// Linear RGB components, from 0 to 1 for a displayable color.
// --------------------------------------------------------------------------
using LinearRgb = std::array<double, 3>;

// --------------------------------------------------------------------------
// sRGB component (0 to 255) to linear (0 to 1), and back, clamped and rounded.
// --------------------------------------------------------------------------
[[nodiscard]] double srgb_to_linear(std::uint8_t component);
[[nodiscard]] std::uint8_t linear_to_srgb(double component);

// --------------------------------------------------------------------------
// Conversions between a Color (its opacity aside), OKLCH and linear RGB.
// --------------------------------------------------------------------------
[[nodiscard]] Oklch to_oklch(const Color& color);
[[nodiscard]] LinearRgb to_linear_rgb(const Oklch& color);

// --------------------------------------------------------------------------
// Linear RGB within the displayable colors, up to rounding errors.
// --------------------------------------------------------------------------
[[nodiscard]] bool is_displayable(const LinearRgb& rgb);

// --------------------------------------------------------------------------
// Closest displayable color, with the opacity `alpha`: same lightness and same hue, largest possible chroma.
// --------------------------------------------------------------------------
[[nodiscard]] Color oklch_to_color(Oklch color, std::uint8_t alpha);

// --------------------------------------------------------------------------
// `color` with its lightness moved towards `target` (0 to 1), by the part `amount` of the way (0 to 1).
// --------------------------------------------------------------------------
[[nodiscard]] Color move_lightness(const Color& color, double target, float amount);

// --------------------------------------------------------------------------
// Numbers of `rgb(n, n, n)` or `rgb(n, n, n, n)`, spaces allowed around each one, the opacity 1 when it is not
// written; nothing if the text is not one.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::array<double, 4>> rgb_arguments(const std::string& text);

}   // namespace sle
