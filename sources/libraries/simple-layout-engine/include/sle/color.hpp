#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace sle {

// --------------------------------------------------------------------------
// RGBA color, components from 0 to 255.
// --------------------------------------------------------------------------
struct Color
{
    std::uint8_t r = 0, g = 0, b = 0, a = 255;

    static constexpr Color rgb(const std::uint8_t r, const std::uint8_t g, const std::uint8_t b, const std::uint8_t a = 255)
    {
        return {.r = r, .g = g, .b = b, .a = a};
    }

    static constexpr Color rgb(const unsigned hex, const std::uint8_t alpha = 255)
    {
        return {
            .r = static_cast<std::uint8_t>((hex >> 16) & 0xFF),
            .g = static_cast<std::uint8_t>((hex >> 8) & 0xFF),
            .b = static_cast<std::uint8_t>(hex & 0xFF),
            .a = alpha,
        };
    }

    // Color written `#rrggbb` or `#rrggbbaa`, in lower or upper case, or `rgb(r, g, b)` or `rgb(r, g, b, opacity)` with
    // numbers (see FromRgb()); nothing if the text is not one. `clamped` is set to true if a value of `rgb(…)` was out
    // of bounds, otherwise to false.
    [[nodiscard]] static std::optional<Color> FromString(const std::string& text, bool& clamped);
    [[nodiscard]] static std::optional<Color> FromString(const std::string& text);

    // Color of the `rgb(r, g, b, opacity)` notation: components from 0 to 255, opacity from 0 to 1. The values are
    // rounded; those out of bounds are brought back within them, and `clamped` is then set to true, otherwise to false.
    [[nodiscard]] static Color FromRgb(double r, double g, double b, double opacity, bool& clamped);

    // Text `#RRGGBB`, or `#RRGGBBAA` if the color is not opaque; FromString() gives the same color back.
    [[nodiscard]] std::string to_string() const;

    [[nodiscard]] Color with_opacity(float opacity) const;
    // Color of the same hue, brought closer to white or to black: 0 changes nothing, 1 gives white or black. The amount
    // is the part of the way covered by the lightness of OKLCH, where equal steps look equal; the chroma is kept, or
    // reduced when no RGB color has it. The opacity does not change.
    [[nodiscard]] Color lighten(float amount) const;
    [[nodiscard]] Color darken(float amount) const;

    // Mix of the RGB components and of the opacity, with `percent` (0 to 100) of `other`.
    [[nodiscard]] Color mix(const Color& other, int percent) const;
    // Color of a text over this one: white if its WCAG contrast is above 4.5, otherwise black. The opacity is ignored.
    [[nodiscard]] Color contrast() const;

    [[nodiscard]] bool visible() const { return a != 0; }

    bool operator==(const Color&) const = default;
};

// --------------------------------------------------------------------------
// Palette of Bootstrap 5.3. The shades of a hue and the grays go from the lightest (100) to the darkest (900): 500 is
// the hue itself, 100 to 400 are mixed with white (80%, 60%, 40%, 20%), 600 to 900 with black (20%, 40%, 60%, 80%).
// --------------------------------------------------------------------------
struct Colors
{
    static constexpr Color Blue = Color::rgb(0x0D6EFD);
    static constexpr Color Blue100 = Color::rgb(0xCFE2FF);
    static constexpr Color Blue200 = Color::rgb(0x9EC5FE);
    static constexpr Color Blue300 = Color::rgb(0x6EA8FE);
    static constexpr Color Blue400 = Color::rgb(0x3D8BFD);
    static constexpr Color Blue500 = Blue;
    static constexpr Color Blue600 = Color::rgb(0x0A58CA);
    static constexpr Color Blue700 = Color::rgb(0x084298);
    static constexpr Color Blue800 = Color::rgb(0x052C65);
    static constexpr Color Blue900 = Color::rgb(0x031633);

    static constexpr Color Indigo = Color::rgb(0x6610F2);
    static constexpr Color Indigo100 = Color::rgb(0xE0CFFC);
    static constexpr Color Indigo200 = Color::rgb(0xC29FFA);
    static constexpr Color Indigo300 = Color::rgb(0xA370F7);
    static constexpr Color Indigo400 = Color::rgb(0x8540F5);
    static constexpr Color Indigo500 = Indigo;
    static constexpr Color Indigo600 = Color::rgb(0x520DC2);
    static constexpr Color Indigo700 = Color::rgb(0x3D0A91);
    static constexpr Color Indigo800 = Color::rgb(0x290661);
    static constexpr Color Indigo900 = Color::rgb(0x140330);

    static constexpr Color Purple = Color::rgb(0x6F42C1);
    static constexpr Color Purple100 = Color::rgb(0xE2D9F3);
    static constexpr Color Purple200 = Color::rgb(0xC5B3E6);
    static constexpr Color Purple300 = Color::rgb(0xA98EDA);
    static constexpr Color Purple400 = Color::rgb(0x8C68CD);
    static constexpr Color Purple500 = Purple;
    static constexpr Color Purple600 = Color::rgb(0x59359A);
    static constexpr Color Purple700 = Color::rgb(0x432874);
    static constexpr Color Purple800 = Color::rgb(0x2C1A4D);
    static constexpr Color Purple900 = Color::rgb(0x160D27);

    static constexpr Color Pink = Color::rgb(0xD63384);
    static constexpr Color Pink100 = Color::rgb(0xF7D6E6);
    static constexpr Color Pink200 = Color::rgb(0xEFADCE);
    static constexpr Color Pink300 = Color::rgb(0xE685B5);
    static constexpr Color Pink400 = Color::rgb(0xDE5C9D);
    static constexpr Color Pink500 = Pink;
    static constexpr Color Pink600 = Color::rgb(0xAB296A);
    static constexpr Color Pink700 = Color::rgb(0x801F4F);
    static constexpr Color Pink800 = Color::rgb(0x561435);
    static constexpr Color Pink900 = Color::rgb(0x2B0A1A);

    static constexpr Color Red = Color::rgb(0xDC3545);
    static constexpr Color Red100 = Color::rgb(0xF8D7DA);
    static constexpr Color Red200 = Color::rgb(0xF1AEB5);
    static constexpr Color Red300 = Color::rgb(0xEA868F);
    static constexpr Color Red400 = Color::rgb(0xE35D6A);
    static constexpr Color Red500 = Red;
    static constexpr Color Red600 = Color::rgb(0xB02A37);
    static constexpr Color Red700 = Color::rgb(0x842029);
    static constexpr Color Red800 = Color::rgb(0x58151C);
    static constexpr Color Red900 = Color::rgb(0x2C0B0E);

    static constexpr Color Orange = Color::rgb(0xFD7E14);
    static constexpr Color Orange100 = Color::rgb(0xFFE5D0);
    static constexpr Color Orange200 = Color::rgb(0xFECBA1);
    static constexpr Color Orange300 = Color::rgb(0xFEB272);
    static constexpr Color Orange400 = Color::rgb(0xFD9843);
    static constexpr Color Orange500 = Orange;
    static constexpr Color Orange600 = Color::rgb(0xCA6510);
    static constexpr Color Orange700 = Color::rgb(0x984C0C);
    static constexpr Color Orange800 = Color::rgb(0x653208);
    static constexpr Color Orange900 = Color::rgb(0x331904);

    static constexpr Color Yellow = Color::rgb(0xFFC107);
    static constexpr Color Yellow100 = Color::rgb(0xFFF3CD);
    static constexpr Color Yellow200 = Color::rgb(0xFFE69C);
    static constexpr Color Yellow300 = Color::rgb(0xFFDA6A);
    static constexpr Color Yellow400 = Color::rgb(0xFFCD39);
    static constexpr Color Yellow500 = Yellow;
    static constexpr Color Yellow600 = Color::rgb(0xCC9A06);
    static constexpr Color Yellow700 = Color::rgb(0x997404);
    static constexpr Color Yellow800 = Color::rgb(0x664D03);
    static constexpr Color Yellow900 = Color::rgb(0x332701);

    static constexpr Color Green = Color::rgb(0x198754);
    static constexpr Color Green100 = Color::rgb(0xD1E7DD);
    static constexpr Color Green200 = Color::rgb(0xA3CFBB);
    static constexpr Color Green300 = Color::rgb(0x75B798);
    static constexpr Color Green400 = Color::rgb(0x479F76);
    static constexpr Color Green500 = Green;
    static constexpr Color Green600 = Color::rgb(0x146C43);
    static constexpr Color Green700 = Color::rgb(0x0F5132);
    static constexpr Color Green800 = Color::rgb(0x0A3622);
    static constexpr Color Green900 = Color::rgb(0x051B11);

    static constexpr Color Teal = Color::rgb(0x20C997);
    static constexpr Color Teal100 = Color::rgb(0xD2F4EA);
    static constexpr Color Teal200 = Color::rgb(0xA6E9D5);
    static constexpr Color Teal300 = Color::rgb(0x79DFC1);
    static constexpr Color Teal400 = Color::rgb(0x4DD4AC);
    static constexpr Color Teal500 = Teal;
    static constexpr Color Teal600 = Color::rgb(0x1AA179);
    static constexpr Color Teal700 = Color::rgb(0x13795B);
    static constexpr Color Teal800 = Color::rgb(0x0D503C);
    static constexpr Color Teal900 = Color::rgb(0x06281E);

    static constexpr Color Cyan = Color::rgb(0x0DCAF0);
    static constexpr Color Cyan100 = Color::rgb(0xCFF4FC);
    static constexpr Color Cyan200 = Color::rgb(0x9EEAF9);
    static constexpr Color Cyan300 = Color::rgb(0x6EDFF6);
    static constexpr Color Cyan400 = Color::rgb(0x3DD5F3);
    static constexpr Color Cyan500 = Cyan;
    static constexpr Color Cyan600 = Color::rgb(0x0AA2C0);
    static constexpr Color Cyan700 = Color::rgb(0x087990);
    static constexpr Color Cyan800 = Color::rgb(0x055160);
    static constexpr Color Cyan900 = Color::rgb(0x032830);

    static constexpr Color White = Color::rgb(0xFFFFFF);
    static constexpr Color Black = Color::rgb(0x000000);
    static constexpr Color Transparent = Color::rgb(0x000000, 0);   // not in Bootstrap

    static constexpr Color Gray100 = Color::rgb(0xF8F9FA);
    static constexpr Color Gray200 = Color::rgb(0xE9ECEF);
    static constexpr Color Gray300 = Color::rgb(0xDEE2E6);
    static constexpr Color Gray400 = Color::rgb(0xCED4DA);
    static constexpr Color Gray500 = Color::rgb(0xADB5BD);
    static constexpr Color Gray600 = Color::rgb(0x6C757D);
    static constexpr Color Gray700 = Color::rgb(0x495057);
    static constexpr Color Gray800 = Color::rgb(0x343A40);
    static constexpr Color Gray900 = Color::rgb(0x212529);
};

}   // namespace sle
