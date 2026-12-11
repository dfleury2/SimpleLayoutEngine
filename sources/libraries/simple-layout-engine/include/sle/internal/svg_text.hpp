#pragma once

#include <sle/color.hpp>

#include <string>
#include <string_view>
#include <vector>

// Texts written in an SVG document by SvgPainter: numbers, colors, escapes, embedded fonts.
namespace sle {

// --------------------------------------------------------------------------
// Number with two decimals at most, without trailing zeros nor a final point; "0" for a negative zero.
// --------------------------------------------------------------------------
[[nodiscard]] std::string svg_number(float value);

// --------------------------------------------------------------------------
// CSS color: `#rrggbb` when opaque, otherwise `rgba(r,g,b,opacity)`.
// --------------------------------------------------------------------------
[[nodiscard]] std::string css_color(Color color);

// --------------------------------------------------------------------------
// Text with `&`, `<`, `>` and `"` escaped, for an XML attribute or element.
// --------------------------------------------------------------------------
[[nodiscard]] std::string xml_escape(std::string_view text);

// --------------------------------------------------------------------------
// Base64 encoding, padded with `=`.
// --------------------------------------------------------------------------
[[nodiscard]] std::string base64(const std::vector<unsigned char>& data);

// --------------------------------------------------------------------------
// CSS string between apostrophes, to be XML-escaped after: \ and ' escaped, control characters written as
// hexadecimal escapes.
// --------------------------------------------------------------------------
[[nodiscard]] std::string css_string(std::string_view text);

}   // namespace sle
