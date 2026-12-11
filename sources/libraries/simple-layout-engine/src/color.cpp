#include <sle/color.hpp>
#include <sle/internal/color_math.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string_view>
#include <system_error>

namespace sle {

namespace {

// Chroma below which a color is a gray.
constexpr double kGrayChroma = 1e-6;

// Steps of the search of the largest displayable chroma, each one halving the interval.
constexpr int kChromaSearchSteps = 24;

// Margin of the displayable components, for the rounding errors.
constexpr double kDisplayMargin = 1e-6;

// Contrast ratio with white from which a text in white is readable (WCAG AA).
constexpr double kMinContrastRatio = 4.5;

}   // namespace

// --------------------------------------------------------------------------
double srgb_to_linear(const std::uint8_t component)
{
    const double value = component / 255.0;
    if (value <= 0.04045) {
        return value / 12.92;
    }

    return std::pow((value + 0.055) / 1.055, 2.4);
}

// --------------------------------------------------------------------------
std::uint8_t linear_to_srgb(const double component)
{
    const double value = std::clamp(component, 0.0, 1.0);
    const double encoded = value <= 0.0031308 ? value * 12.92 : 1.055 * std::pow(value, 1 / 2.4) - 0.055;

    return static_cast<std::uint8_t>(std::lround(encoded * 255));
}

// --------------------------------------------------------------------------
Oklch to_oklch(const Color& color)
{
    // Linear RGB to the cone responses LMS, compressed by a cube root.
    const double red = srgb_to_linear(color.r);
    const double green = srgb_to_linear(color.g);
    const double blue = srgb_to_linear(color.b);
    const double l = std::cbrt(0.4122214708 * red + 0.5363325363 * green + 0.0514459929 * blue);
    const double m = std::cbrt(0.2119034982 * red + 0.6806995451 * green + 0.1073969566 * blue);
    const double s = std::cbrt(0.0883024619 * red + 0.2817188376 * green + 0.6299787005 * blue);

    // LMS to Oklab, then its polar form: chroma and hue.
    const double lab_a = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
    const double lab_b = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;

    return {
        .lightness = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        .chroma = std::hypot(lab_a, lab_b),
        .hue = std::atan2(lab_b, lab_a),
    };
}

// --------------------------------------------------------------------------
LinearRgb to_linear_rgb(const Oklch& color)
{
    // Polar form to Oklab, then to the cone responses LMS, uncompressed by a cube.
    const double lab_a = color.chroma * std::cos(color.hue);
    const double lab_b = color.chroma * std::sin(color.hue);
    const auto cube = [](const double value) { return value * value * value; };
    const double l = cube(color.lightness + 0.3963377774 * lab_a + 0.2158037573 * lab_b);
    const double m = cube(color.lightness - 0.1055613458 * lab_a - 0.0638541728 * lab_b);
    const double s = cube(color.lightness - 0.0894841775 * lab_a - 1.2914855480 * lab_b);

    // LMS to linear RGB.
    return {
        4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
        -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
        -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s,
    };
}

// --------------------------------------------------------------------------
bool is_displayable(const LinearRgb& rgb)
{
    const auto in_range = [](const double value) { return value >= -kDisplayMargin && value <= 1 + kDisplayMargin; };

    return std::ranges::all_of(rgb, in_range);
}

// --------------------------------------------------------------------------
Color oklch_to_color(Oklch color, const std::uint8_t alpha)
{
    // Gray: the same value for the three components, whatever the rounding errors.
    if (color.chroma < kGrayChroma) {
        const std::uint8_t gray = linear_to_srgb(color.lightness * color.lightness * color.lightness);
        return Color::rgb(gray, gray, gray, alpha);
    }

    // Outside the displayable colors: largest displayable chroma, by halving the interval.
    if (!is_displayable(to_linear_rgb(color))) {
        double low = 0;
        double high = color.chroma;
        for (int step = 0; step < kChromaSearchSteps; ++step) {
            color.chroma = (low + high) / 2;
            if (is_displayable(to_linear_rgb(color))) {
                low = color.chroma;
            }
            else {
                high = color.chroma;
            }
        }
        color.chroma = low;
    }

    const LinearRgb rgb = to_linear_rgb(color);

    return Color::rgb(linear_to_srgb(rgb[0]), linear_to_srgb(rgb[1]), linear_to_srgb(rgb[2]), alpha);
}

// --------------------------------------------------------------------------
Color move_lightness(const Color& color, const double target, const float amount)
{
    // No move: the color as it is, without the rounding of the conversions.
    const double part = std::clamp(static_cast<double>(amount), 0.0, 1.0);
    if (part == 0) {
        return color;
    }

    Oklch result = to_oklch(color);
    result.lightness += (target - result.lightness) * part;

    return oklch_to_color(result, color.a);
}

// --------------------------------------------------------------------------
std::optional<std::array<double, 4>> rgb_arguments(const std::string& text)
{
    // Between `rgb(` and the final `)`.
    constexpr std::string_view prefix = "rgb(";
    if (!text.starts_with(prefix) || !text.ends_with(')')) {
        return std::nullopt;
    }
    const char* cursor = text.data() + prefix.size();
    const char* const end = text.data() + text.size() - 1;
    const auto skip_spaces = [&cursor, end] {
        while (cursor != end && (*cursor == ' ' || *cursor == '\t')) {
            ++cursor;
        }
    };

    // Numbers separated by commas, four at most; the opacity 1 when it is not written.
    std::array<double, 4> values{0, 0, 0, 1};
    std::size_t count = 0;
    while (true) {
        if (count == values.size()) {
            return std::nullopt;
        }

        // A finite number, spaces around it.
        skip_spaces();
        const auto [next, error] = std::from_chars(cursor, end, values[count], std::chars_format::fixed);
        if (error != std::errc{} || !std::isfinite(values[count])) {
            return std::nullopt;
        }
        ++count;
        cursor = next;
        skip_spaces();

        // Then the end, or a comma before the next number.
        if (cursor == end) {
            break;
        }
        if (*cursor != ',') {
            return std::nullopt;
        }
        ++cursor;
    }

    // Three numbers at least: red, green, blue.
    if (count < 3) {
        return std::nullopt;
    }

    return values;
}

// --------------------------------------------------------------------------
std::optional<Color> Color::FromString(const std::string& text)
{
    bool clamped = false;

    return FromString(text, clamped);
}

// --------------------------------------------------------------------------
std::optional<Color> Color::FromString(const std::string& text, bool& clamped)
{
    clamped = false;

    // `rgb(…)`, its components kept within their bounds.
    if (const auto values = rgb_arguments(text)) {
        return FromRgb((*values)[0], (*values)[1], (*values)[2], (*values)[3], clamped);
    }

    // `#RRGGBB` or `#RRGGBBAA`.
    constexpr std::size_t kRgbLength = 7, kRgbaLength = 9;
    if ((text.size() != kRgbLength && text.size() != kRgbaLength) || text.front() != '#') {
        return std::nullopt;
    }
    const char* const end = text.data() + text.size();
    std::uint32_t value = 0;
    if (const auto [last, error] = std::from_chars(text.data() + 1, end, value, 16); error != std::errc{} || last != end) {
        return std::nullopt;
    }
    if (text.size() == kRgbLength) {
        return rgb(value);
    }

    return rgb(value >> 8, static_cast<std::uint8_t>(value & 0xFF));
}

// --------------------------------------------------------------------------
Color Color::FromRgb(const double red, const double green, const double blue, const double opacity, bool& clamped)
{
    // Each component kept within its bounds; `clamped` tells if one was not.
    clamped = false;
    const auto bounded = [&clamped](const double value, const double max) {
        const double result = std::clamp(value, 0.0, max);
        clamped = clamped || result != value;
        return result;
    };

    return {
        .r = static_cast<std::uint8_t>(std::lround(bounded(red, 255))),
        .g = static_cast<std::uint8_t>(std::lround(bounded(green, 255))),
        .b = static_cast<std::uint8_t>(std::lround(bounded(blue, 255))),
        .a = static_cast<std::uint8_t>(std::lround(bounded(opacity, 1) * 255)),
    };
}

// --------------------------------------------------------------------------
std::string Color::to_string() const
{
    if (a == 255) {
        return fmt::format("#{:02X}{:02X}{:02X}", r, g, b);
    }

    return fmt::format("#{:02X}{:02X}{:02X}{:02X}", r, g, b, a);
}

// --------------------------------------------------------------------------
Color Color::with_opacity(const float opacity) const
{
    const long alpha = std::lround(static_cast<float>(a) * opacity);

    return {
        .r = r,
        .g = g,
        .b = b,
        .a = static_cast<std::uint8_t>(std::clamp(alpha, 0L, 255L)),
    };
}

// --------------------------------------------------------------------------
Color Color::lighten(const float amount) const
{
    return move_lightness(*this, 1, amount);
}

// --------------------------------------------------------------------------
Color Color::darken(const float amount) const
{
    return move_lightness(*this, 0, amount);
}

// --------------------------------------------------------------------------
Color Color::mix(const Color& other, const int percent) const
{
    // Each component from this color to `other`, rounded to the nearest.
    const int part = std::clamp(percent, 0, 100);
    const auto component = [part](const int from, const int to) {
        return static_cast<std::uint8_t>((from * (100 - part) + to * part + 50) / 100);
    };

    return rgb(component(r, other.r), component(g, other.g), component(b, other.b), component(a, other.a));
}

// --------------------------------------------------------------------------
Color Color::contrast() const
{
    // Relative luminance, then contrast ratio of a white text on this color.
    const double luminance = 0.2126 * srgb_to_linear(r) + 0.7152 * srgb_to_linear(g) + 0.0722 * srgb_to_linear(b);
    const double ratio_with_white = 1.05 / (luminance + 0.05);
    if (ratio_with_white > kMinContrastRatio) {
        return Colors::White;
    }

    return Colors::Black;
}

}   // namespace sle
