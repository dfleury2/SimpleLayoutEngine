// Unit tests of internal/color_math.hpp: sRGB, linear RGB and OKLCH conversions, closest displayable color,
// lightness, reading of rgb(…).
#include <sle/internal/color_math.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <optional>

using namespace sle;

TEST_SUITE("color_math")
{
    // ----------------------------------------------------------------------
    TEST_CASE("srgb_to_linear and linear_to_srgb: bounds, round trip, clamped")
    {
        CHECK_EQ(srgb_to_linear(0), 0);
        CHECK_EQ(srgb_to_linear(255), doctest::Approx(1));
        CHECK_EQ(srgb_to_linear(128), doctest::Approx(0.2158).epsilon(0.001));

        for (const int component : {0, 1, 10, 50, 128, 200, 254, 255}) {
            CHECK_EQ(linear_to_srgb(srgb_to_linear(std::uint8_t(component))), component);
        }

        CHECK_EQ(linear_to_srgb(-1), 0);
        CHECK_EQ(linear_to_srgb(2), 255);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("to_oklch and to_linear_rgb: white, black, gray without chroma, round trip")
    {
        const Oklch white = to_oklch(Colors::White);
        CHECK_EQ(white.lightness, doctest::Approx(1).epsilon(1e-4));
        CHECK_EQ(white.chroma, doctest::Approx(0).epsilon(1e-4));
        CHECK_EQ(to_oklch(Colors::Black).lightness, doctest::Approx(0));
        CHECK_LT(to_oklch(Color::rgb(0x808080)).chroma, 1e-4);

        const Color color = Color::rgb(0x3080C0);
        const LinearRgb rgb = to_linear_rgb(to_oklch(color));
        CHECK_EQ(rgb[0], doctest::Approx(srgb_to_linear(color.r)).epsilon(1e-6));
        CHECK_EQ(rgb[1], doctest::Approx(srgb_to_linear(color.g)).epsilon(1e-6));
        CHECK_EQ(rgb[2], doctest::Approx(srgb_to_linear(color.b)).epsilon(1e-6));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("is_displayable: components from 0 to 1, with a margin for the rounding errors")
    {
        CHECK(is_displayable({0, 0.5, 1}));
        CHECK(is_displayable({-1e-7, 0.5, 1 + 1e-7}));
        CHECK_FALSE(is_displayable({-0.1, 0.5, 1}));
        CHECK_FALSE(is_displayable({0, 0.5, 1.1}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("oklch_to_color: gray with equal components, chroma reduced to the displayable colors")
    {
        const Color gray = oklch_to_color({.lightness = 0.6, .chroma = 0, .hue = 1}, 128);
        CHECK_EQ(gray.r, gray.g);
        CHECK_EQ(gray.g, gray.b);
        CHECK_EQ(gray.a, 128);

        // Chroma far beyond the displayable colors: same lightness, roughly, and a displayable color.
        const Oklch vivid{.lightness = 0.7, .chroma = 1, .hue = 2};
        const Color reduced = oklch_to_color(vivid, 255);
        CHECK_EQ(to_oklch(reduced).lightness, doctest::Approx(0.7).epsilon(0.01));
        CHECK_LT(to_oklch(reduced).chroma, 1);
        CHECK_EQ(reduced.a, 255);

        // Displayable color: unchanged.
        const Color color = Color::rgb(0x3080C0);
        CHECK_EQ(oklch_to_color(to_oklch(color), 255), color);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("move_lightness: no move without amount, to the target with the whole way, opacity kept")
    {
        const Color color = Color::rgb(0x3080C0, 100);
        CHECK_EQ(move_lightness(color, 1, 0), color);
        CHECK_EQ(move_lightness(color, 1, 1), Color::rgb(0xFFFFFF, 100));
        CHECK_EQ(move_lightness(color, 0, 1), Color::rgb(0x000000, 100));

        const double before = to_oklch(color).lightness;
        const double after = to_oklch(move_lightness(color, 1, 0.5f)).lightness;
        CHECK_EQ(after, doctest::Approx((before + 1) / 2).epsilon(0.01));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("rgb_arguments: three or four numbers, spaces around them, opacity 1 by default")
    {
        CHECK_EQ(rgb_arguments("rgb(1, 2, 3)"), std::array<double, 4>{1, 2, 3, 1});
        CHECK_EQ(rgb_arguments("rgb(1,2,3,0.5)"), std::array<double, 4>{1, 2, 3, 0.5});
        CHECK_EQ(rgb_arguments("rgb( 10 ,\t20 , 30 )"), std::array<double, 4>{10, 20, 30, 1});

        CHECK_FALSE(rgb_arguments("rgb(1, 2)"));
        CHECK_FALSE(rgb_arguments("rgb(1, 2, 3, 4, 5)"));
        CHECK_FALSE(rgb_arguments("rgb(1, , 2, 3)"));
        CHECK_FALSE(rgb_arguments("rgb(a, 2, 3)"));
        CHECK_FALSE(rgb_arguments("rgb(1, 2, 3"));
        CHECK_FALSE(rgb_arguments("rgba(1, 2, 3)"));
    }
}
