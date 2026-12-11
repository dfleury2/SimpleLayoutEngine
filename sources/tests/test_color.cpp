// Unit tests of color.hpp: construction, text, opacity, lightness, mix, contrast.
#include <sle/color.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// ----------------------------------------------------------------------
template <>
struct doctest::StringMaker<sle::Color>
{
    static String convert(const sle::Color& color) { return color.to_string(); }
};

using namespace sle;

TEST_SUITE("color")
{
    // ----------------------------------------------------------------------
    TEST_CASE("Color::with_opacity multiplies the alpha")
    {
        CHECK_EQ(Color::rgb(0, 200).with_opacity(0.5f).a, 100);
        CHECK_EQ(Color::rgb(0).with_opacity(2.0f).a, 255);
        CHECK_EQ(Color::rgb(0).with_opacity(-1.0f).a, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::rgb from components: opaque by default")
    {
        const Color c = Color::rgb(0x12, 0x34, 0x56);
        CHECK_EQ(c.r, 0x12);
        CHECK_EQ(c.g, 0x34);
        CHECK_EQ(c.b, 0x56);
        CHECK_EQ(c.a, 255);
        CHECK(c.visible());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::rgb from components: explicit alpha")
    {
        const Color c = Color::rgb(10, 20, 30, 40);
        CHECK_EQ(c, (Color{.r = 10, .g = 20, .b = 30, .a = 40}));
        CHECK_FALSE(Color::rgb(10, 20, 30, 0).visible());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::rgb from components: bounds")
    {
        CHECK_EQ(Color::rgb(0, 0, 0, 0), (Color{.r = 0, .g = 0, .b = 0, .a = 0}));
        CHECK_EQ(Color::rgb(255, 255, 255, 255), (Color{.r = 255, .g = 255, .b = 255, .a = 255}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::rgb from components matches the hexadecimal form")
    {
        CHECK_EQ(Color::rgb(0xA0, 0xB0, 0xC0), Color::rgb(0xA0B0C0));
        CHECK_EQ(Color::rgb(0xFF, 0x00, 0x80, 0x40), Color::rgb(0xFF0080, 0x40));
        // Two arguments: hexadecimal form + alpha, not components.
        CHECK_EQ(Color::rgb(0x0000FF, 0x80), Color::rgb(0, 0, 255, 0x80));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: #rrggbb is opaque")
    {
        CHECK_EQ(Color::FromString("#123456"), (Color{.r = 0x12, .g = 0x34, .b = 0x56, .a = 255}));
        CHECK_EQ(Color::FromString("#000000"), (Color{.r = 0, .g = 0, .b = 0, .a = 255}));
        CHECK_EQ(Color::FromString("#ffffff"), (Color{.r = 255, .g = 255, .b = 255, .a = 255}));
        // Each component is in its place.
        CHECK_EQ(Color::FromString("#ff0000"), Color::rgb(255, 0, 0));
        CHECK_EQ(Color::FromString("#00ff00"), Color::rgb(0, 255, 0));
        CHECK_EQ(Color::FromString("#0000ff"), Color::rgb(0, 0, 255));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: #rrggbbaa gives the opacity")
    {
        CHECK_EQ(Color::FromString("#12345678"), (Color{.r = 0x12, .g = 0x34, .b = 0x56, .a = 0x78}));
        CHECK_EQ(Color::FromString("#12345600"), (Color{.r = 0x12, .g = 0x34, .b = 0x56, .a = 0}));
        CHECK_EQ(Color::FromString("#123456ff"), Color::FromString("#123456"));
        CHECK_EQ(Color::FromString("#ffffffff"), (Color{.r = 255, .g = 255, .b = 255, .a = 255}));
        CHECK_EQ(Color::FromString("#00000000"), (Color{.r = 0, .g = 0, .b = 0, .a = 0}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: lower and upper case")
    {
        CHECK_EQ(Color::FromString("#abcdef"), Color::rgb(0xABCDEF));
        CHECK_EQ(Color::FromString("#ABCDEF"), Color::rgb(0xABCDEF));
        CHECK_EQ(Color::FromString("#aBcDeF9A"), Color::rgb(0xABCDEF, 0x9A));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: wrong length")
    {
        for (const char* text : {"", "#", "#1", "#12", "#123", "#1234", "#12345", "#1234567", "#123456789", "#1234567890"}) {
            {
                INFO(text);
                CHECK_EQ(Color::FromString(text), std::nullopt);
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: wrong characters")
    {
        // Not hexadecimal digits, wherever they are.
        for (const char* text : {"#zzzzzz", "#g00000", "#00000g", "#123g56", "#123456g0", "#1234560g"}) {
            {
                INFO(text);
                CHECK_EQ(Color::FromString(text), std::nullopt);
            }
        }
        // No sign, prefix or space.
        for (const char* text : {"#+12345", "#-12345", "#0x1234", "##12345", "# 12345", "#12345 ", " #12345", " #123456", "#123456 "}) {
            {
                INFO(text);
                CHECK_EQ(Color::FromString(text), std::nullopt);
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: without #")
    {
        for (const char* text : {"123456", "1234567", "12345678", "123456789", "amber", "magenta", "turquoise"}) {
            {
                INFO(text);
                CHECK_EQ(Color::FromString(text), std::nullopt);
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: view without a final zero")
    {
        const std::string text = "#1234567890";
        CHECK_EQ(Color::FromString(text.substr(0, 7)), Color::rgb(0x123456));
        CHECK_EQ(Color::FromString(text.substr(0, 9)), Color::rgb(0x123456, 0x78));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: rgb(r, g, b) and rgb(r, g, b, opacity)")
    {
        bool clamped = true;
        CHECK_EQ(Color::FromString("rgb(242, 165, 65)", clamped), Color::rgb(242, 165, 65));
        CHECK_FALSE(clamped);
        CHECK_EQ(Color::FromString("rgb(242,165,65,0.5)"), Color::rgb(242, 165, 65, 128));
        CHECK_EQ(Color::FromString("rgb( 1.4 , 2 , 3 , 0 )"), Color::rgb(1, 2, 3, 0));
        CHECK_EQ(Color::FromString("rgb(0, 0, 0, 1)"), Color::rgb(0, 0, 0));
        CHECK_EQ(Color::FromString("rgb(300, -5, 3, 2)", clamped), Color::rgb(255, 0, 3, 255));
        CHECK(clamped);
        // Set again on each call.
        CHECK_EQ(Color::FromString("#123456", clamped), Color::rgb(0x123456));
        CHECK_FALSE(clamped);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_string: invalid rgb(…)")
    {
        for (const char* text : {"rgb()", "rgb(1)", "rgb(1, 2)", "rgb(1, 2, 3, 4, 5)", "rgb(1, 2, 3,)", "rgb(1,, 2, 3)", "rgb(1, 2, x)",
                                 "rgb(1 2 3)", "rgb(+1, 2, 3)", "rgb(1, 2, 3", "rgb 1, 2, 3)", "RGB(1, 2, 3)", " rgb(1, 2, 3)",
                                 "rgb(1, 2, 3) ", "rgba(1, 2, 3, 1)", "rgb(1e2, 2, 3)", "rgb(nan, 2, 3)", "rgb(inf, 2, 3)"}) {
            {
                INFO(text);
                CHECK_EQ(Color::FromString(text), std::nullopt);
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_rgb: bounds and rounding")
    {
        bool clamped = true;
        CHECK_EQ(Color::FromRgb(1, 2, 3, 1, clamped), Color::rgb(1, 2, 3));
        CHECK_FALSE(clamped);
        CHECK_EQ(Color::FromRgb(0, 0, 0, 0, clamped), Color::rgb(0, 0, 0, 0));
        CHECK_FALSE(clamped);
        CHECK_EQ(Color::FromRgb(255, 255, 255, 1, clamped), Color::rgb(255, 255, 255, 255));
        CHECK_FALSE(clamped);
        CHECK_EQ(Color::FromRgb(1.4, 1.5, 254.6, 0.5, clamped), Color::rgb(1, 2, 255, 128));
        CHECK_FALSE(clamped);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::from_rgb: each value out of bounds is clamped")
    {
        bool clamped = false;
        CHECK_EQ(Color::FromRgb(-1, 2, 3, 1, clamped), Color::rgb(0, 2, 3));
        CHECK(clamped);
        CHECK_EQ(Color::FromRgb(1, 256, 3, 1, clamped), Color::rgb(1, 255, 3));
        CHECK(clamped);
        CHECK_EQ(Color::FromRgb(1, 2, 300, 1, clamped), Color::rgb(1, 2, 255));
        CHECK(clamped);
        CHECK_EQ(Color::FromRgb(1, 2, 3, 1.5, clamped), Color::rgb(1, 2, 3, 255));
        CHECK(clamped);
        CHECK_EQ(Color::FromRgb(1, 2, 3, -0.5, clamped), Color::rgb(1, 2, 3, 0));
        CHECK(clamped);
        // Set again on each call.
        CHECK_EQ(Color::FromRgb(1, 2, 3, 1, clamped), Color::rgb(1, 2, 3));
        CHECK_FALSE(clamped);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::lighten and darken: known values")
    {
        // Computed apart from the engine, with the matrices of OKLab.
        CHECK_EQ(Colors::Blue.lighten(0.2f), Color::rgb(0x4C8FFF));
        CHECK_EQ(Colors::Blue.lighten(0.5f), Color::rgb(0x92BBFF));
        CHECK_EQ(Colors::Blue.darken(0.2f), Color::rgb(0x004FBF));
        CHECK_EQ(Colors::Blue.darken(0.5f), Color::rgb(0x002664));
        CHECK_EQ(Colors::Red.lighten(0.2f), Color::rgb(0xFA535D));
        CHECK_EQ(Colors::Red.darken(0.2f), Color::rgb(0xAD0027));
        CHECK_EQ(Colors::Yellow.lighten(0.2f), Color::rgb(0xFFCF63));
        CHECK_EQ(Colors::Yellow.darken(0.2f), Color::rgb(0xBE8F00));
        CHECK_EQ(Colors::Green.lighten(0.5f), Color::rgb(0x6CCE96));
        CHECK_EQ(Colors::Green.darken(0.5f), Color::rgb(0x00311A));
        CHECK_EQ(Colors::Gray600.lighten(0.2f), Color::rgb(0x868F98));
        CHECK_EQ(Colors::Gray600.darken(0.2f), Color::rgb(0x4D555D));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::lighten and darken: bounds of the amount")
    {
        for (const Color& color : {Colors::Blue, Colors::Yellow, Colors::Red900, Colors::Cyan100, Colors::Gray500, Colors::Black,
                                   Colors::White, Color::rgb(0x0000FF), Color::rgb(0x00FF00), Color::rgb(0xFF0000)}) {
            CAPTURE(color.to_string());
            CHECK_EQ(color.lighten(0), color);
            CHECK_EQ(color.darken(0), color);
            CHECK_EQ(color.lighten(1), Colors::White);
            CHECK_EQ(color.darken(1), Colors::Black);
            // Out of bounds: clamped.
            CHECK_EQ(color.lighten(-1), color);
            CHECK_EQ(color.darken(-1), color);
            CHECK_EQ(color.lighten(2), Colors::White);
            CHECK_EQ(color.darken(2), Colors::Black);
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::lighten and darken: white and black are the limits")
    {
        CHECK_EQ(Colors::White.lighten(0.3f), Colors::White);
        CHECK_EQ(Colors::Black.darken(0.3f), Colors::Black);
        CHECK_NE(Colors::White.darken(0.3f), Colors::White);
        CHECK_NE(Colors::Black.lighten(0.3f), Colors::Black);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::lighten and darken: the opacity does not change")
    {
        const Color color = Color::rgb(0x0D6EFD, 0x40);
        CHECK_EQ(color.lighten(0.2f), Color::rgb(0x4C8FFF, 0x40));
        CHECK_EQ(color.darken(0.2f), Color::rgb(0x004FBF, 0x40));
        CHECK_EQ(Colors::Transparent.lighten(0.5f).a, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::lighten and darken: a gray stays gray")
    {
        for (int value = 0; value <= 255; ++value) {
            const auto v = static_cast<std::uint8_t>(value);
            for (const float amount : {0.01f, 0.25f, 0.5f, 0.75f, 0.99f}) {
                for (const Color& color : {Color::rgb(v, v, v).lighten(amount), Color::rgb(v, v, v).darken(amount)}) {
                    CAPTURE(color.to_string());
                    CHECK_EQ(color.r, color.g);
                    CHECK_EQ(color.g, color.b);
                }
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::lighten and darken: lighter and darker with the amount")
    {
        const auto luminance = [](const Color& color) { return 0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b; };
        for (const Color& color : {Colors::Blue, Colors::Indigo, Colors::Purple, Colors::Pink, Colors::Red, Colors::Orange, Colors::Yellow,
                                   Colors::Green, Colors::Teal, Colors::Cyan, Colors::Gray500}) {
            CAPTURE(color.to_string());
            for (int i = 0; i < 10; ++i) {
                const float less = static_cast<float>(i) / 10, more = static_cast<float>(i + 1) / 10;
                CHECK_GT(luminance(color.lighten(more)), luminance(color.lighten(less)));
                CHECK_LT(luminance(color.darken(more)), luminance(color.darken(less)));
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::mix: part of the other color")
    {
        CHECK_EQ(Colors::Blue.mix(Colors::White, 0), Colors::Blue);
        CHECK_EQ(Colors::Blue.mix(Colors::White, 100), Colors::White);
        CHECK_EQ(Colors::Black.mix(Colors::White, 50), Color::rgb(128, 128, 128));   // rounded up
        CHECK_EQ(Colors::Blue.mix(Colors::White, 80), Colors::Blue100);
        CHECK_EQ(Colors::Blue.mix(Colors::Black, 60), Colors::Blue800);
        // Out of bounds: clamped.
        CHECK_EQ(Colors::Blue.mix(Colors::White, -10), Colors::Blue);
        CHECK_EQ(Colors::Blue.mix(Colors::White, 110), Colors::White);
        // The opacity is mixed too.
        CHECK_EQ(Color::rgb(0x000000, 0).mix(Color::rgb(0x646464, 200), 50), Color::rgb(0x323232, 100));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::contrast: white or black")
    {
        for (const Color& color : {Colors::Blue, Colors::Red, Colors::Green, Colors::Gray600, Colors::Black}) {
            {
                INFO(color.to_string());
                CHECK_EQ(color.contrast(), Colors::White);
            }
        }
        for (const Color& color : {Colors::Cyan, Colors::Yellow, Colors::Orange, Colors::Teal, Colors::Gray500, Colors::White}) {
            {
                INFO(color.to_string());
                CHECK_EQ(color.contrast(), Colors::Black);
            }
        }
        // Gray at the limit of the ratio of 4.5.
        CHECK_EQ(Color::rgb(0x767676).contrast(), Colors::White);
        CHECK_EQ(Color::rgb(0x777777).contrast(), Colors::Black);
        CHECK_EQ(Color::rgb(0x000000, 0).contrast(), Colors::White);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Colors: palette of Bootstrap, opaque")
    {
        CHECK_EQ(Colors::Blue, Color{.r = 0x0D, .g = 0x6E, .b = 0xFD, .a = 255});
        CHECK_EQ(Colors::Indigo, Color{.r = 0x66, .g = 0x10, .b = 0xF2, .a = 255});
        CHECK_EQ(Colors::Purple, Color{.r = 0x6F, .g = 0x42, .b = 0xC1, .a = 255});
        CHECK_EQ(Colors::Pink, Color{.r = 0xD6, .g = 0x33, .b = 0x84, .a = 255});
        CHECK_EQ(Colors::Red, Color{.r = 0xDC, .g = 0x35, .b = 0x45, .a = 255});
        CHECK_EQ(Colors::Orange, Color{.r = 0xFD, .g = 0x7E, .b = 0x14, .a = 255});
        CHECK_EQ(Colors::Yellow, Color{.r = 0xFF, .g = 0xC1, .b = 0x07, .a = 255});
        CHECK_EQ(Colors::Green, Color{.r = 0x19, .g = 0x87, .b = 0x54, .a = 255});
        CHECK_EQ(Colors::Teal, Color{.r = 0x20, .g = 0xC9, .b = 0x97, .a = 255});
        CHECK_EQ(Colors::Cyan, Color{.r = 0x0D, .g = 0xCA, .b = 0xF0, .a = 255});
        CHECK_EQ(Colors::White, Color{.r = 0xFF, .g = 0xFF, .b = 0xFF, .a = 255});
        CHECK_EQ(Colors::Black, Color{.r = 0x00, .g = 0x00, .b = 0x00, .a = 255});
        CHECK_EQ(Colors::Gray100, Color{.r = 0xF8, .g = 0xF9, .b = 0xFA, .a = 255});
        CHECK_EQ(Colors::Gray200, Color{.r = 0xE9, .g = 0xEC, .b = 0xEF, .a = 255});
        CHECK_EQ(Colors::Gray300, Color{.r = 0xDE, .g = 0xE2, .b = 0xE6, .a = 255});
        CHECK_EQ(Colors::Gray400, Color{.r = 0xCE, .g = 0xD4, .b = 0xDA, .a = 255});
        CHECK_EQ(Colors::Gray500, Color{.r = 0xAD, .g = 0xB5, .b = 0xBD, .a = 255});
        CHECK_EQ(Colors::Gray600, Color{.r = 0x6C, .g = 0x75, .b = 0x7D, .a = 255});
        CHECK_EQ(Colors::Gray700, Color{.r = 0x49, .g = 0x50, .b = 0x57, .a = 255});
        CHECK_EQ(Colors::Gray800, Color{.r = 0x34, .g = 0x3A, .b = 0x40, .a = 255});
        CHECK_EQ(Colors::Gray900, Color{.r = 0x21, .g = 0x25, .b = 0x29, .a = 255});
        static_assert(Colors::Blue == Color::rgb(0x0D6EFD));   // usable in a constant expression
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Colors::Transparent is not visible")
    {
        CHECK_EQ(Colors::Transparent, Color{.r = 0, .g = 0, .b = 0, .a = 0});
        CHECK_FALSE(Colors::Transparent.visible());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Colors: shades of a hue, mixed with white then with black")
    {
        struct Hue
        {
            Color base;
            std::array<Color, 9> shades;
        };
        const Hue hues[] = {
            {Colors::Blue,
             {Colors::Blue100, Colors::Blue200, Colors::Blue300, Colors::Blue400, Colors::Blue500, Colors::Blue600, Colors::Blue700,
              Colors::Blue800, Colors::Blue900}},
            {Colors::Indigo,
             {Colors::Indigo100, Colors::Indigo200, Colors::Indigo300, Colors::Indigo400, Colors::Indigo500, Colors::Indigo600,
              Colors::Indigo700, Colors::Indigo800, Colors::Indigo900}},
            {Colors::Purple,
             {Colors::Purple100, Colors::Purple200, Colors::Purple300, Colors::Purple400, Colors::Purple500, Colors::Purple600,
              Colors::Purple700, Colors::Purple800, Colors::Purple900}},
            {Colors::Pink,
             {Colors::Pink100, Colors::Pink200, Colors::Pink300, Colors::Pink400, Colors::Pink500, Colors::Pink600, Colors::Pink700,
              Colors::Pink800, Colors::Pink900}},
            {Colors::Red,
             {Colors::Red100, Colors::Red200, Colors::Red300, Colors::Red400, Colors::Red500, Colors::Red600, Colors::Red700,
              Colors::Red800, Colors::Red900}},
            {Colors::Orange,
             {Colors::Orange100, Colors::Orange200, Colors::Orange300, Colors::Orange400, Colors::Orange500, Colors::Orange600,
              Colors::Orange700, Colors::Orange800, Colors::Orange900}},
            {Colors::Yellow,
             {Colors::Yellow100, Colors::Yellow200, Colors::Yellow300, Colors::Yellow400, Colors::Yellow500, Colors::Yellow600,
              Colors::Yellow700, Colors::Yellow800, Colors::Yellow900}},
            {Colors::Green,
             {Colors::Green100, Colors::Green200, Colors::Green300, Colors::Green400, Colors::Green500, Colors::Green600, Colors::Green700,
              Colors::Green800, Colors::Green900}},
            {Colors::Teal,
             {Colors::Teal100, Colors::Teal200, Colors::Teal300, Colors::Teal400, Colors::Teal500, Colors::Teal600, Colors::Teal700,
              Colors::Teal800, Colors::Teal900}},
            {Colors::Cyan,
             {Colors::Cyan100, Colors::Cyan200, Colors::Cyan300, Colors::Cyan400, Colors::Cyan500, Colors::Cyan600, Colors::Cyan700,
              Colors::Cyan800, Colors::Cyan900}},
        };
        const auto mix = [](const Color& color, const int target, const int percent) {
            const auto component = [&](const int value) {
                return static_cast<std::uint8_t>((value * (100 - percent) + target * percent + 50) / 100);
            };
            return Color::rgb(component(color.r), component(color.g), component(color.b));
        };
        for (const auto& [base, shades] : hues) {
            for (int i = 0; i < 9; ++i) {
                const Color expected = i < 4 ? mix(base, 255, 80 - 20 * i) : mix(base, 0, 20 * (i - 4));
                CHECK_EQ(shades[static_cast<std::size_t>(i)], expected);
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Colors: shades of the compiled CSS of Bootstrap")
    {
        CHECK_EQ(Colors::Blue100, Color::rgb(0xCFE2FF));
        CHECK_EQ(Colors::Blue200, Color::rgb(0x9EC5FE));
        CHECK_EQ(Colors::Blue300, Color::rgb(0x6EA8FE));
        CHECK_EQ(Colors::Blue500, Colors::Blue);
        CHECK_EQ(Colors::Blue700, Color::rgb(0x084298));
        CHECK_EQ(Colors::Blue800, Color::rgb(0x052C65));
        CHECK_EQ(Colors::Blue900, Color::rgb(0x031633));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::to_string: #RRGGBB if opaque")
    {
        CHECK_EQ(Color::rgb(0x123456).to_string(), "#123456");
        CHECK_EQ(Color::rgb(0xABCDEF).to_string(), "#ABCDEF");
        CHECK_EQ(Color::rgb(0x000000).to_string(), "#000000");
        CHECK_EQ(Color::rgb(0xFFFFFF).to_string(), "#FFFFFF");
        CHECK_EQ(Color::rgb(1, 2, 3).to_string(), "#010203");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::to_string: #RRGGBBAA if not opaque")
    {
        CHECK_EQ(Color::rgb(0x123456, 0x78).to_string(), "#12345678");
        CHECK_EQ(Color::rgb(0xABCDEF, 254).to_string(), "#ABCDEFFE");
        CHECK_EQ(Color::rgb(0xABCDEF, 5).to_string(), "#ABCDEF05");
        CHECK_EQ(Color::rgb(0x000000, 0).to_string(), "#00000000");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Color::to_string: read back by FromString")
    {
        for (int alpha = 0; alpha <= 255; ++alpha) {
            const Color color = Color::rgb(0x0A80FF, static_cast<std::uint8_t>(alpha));
            CHECK_EQ(Color::FromString(color.to_string()), color);
        }
    }
}
