// Unit tests of internal/svg_text.hpp: numbers, colors, escapes and base64 of the SVG output.
#include <sle/internal/svg_text.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;

TEST_SUITE("svg_text")
{
    // ----------------------------------------------------------------------
    TEST_CASE("svg_number: two decimals at most, without trailing zeros, no negative zero")
    {
        CHECK_EQ(svg_number(12), "12");
        CHECK_EQ(svg_number(1.5f), "1.5");
        CHECK_EQ(svg_number(1.25f), "1.25");
        CHECK_EQ(svg_number(1.256f), "1.26");
        CHECK_EQ(svg_number(-3.1f), "-3.1");
        CHECK_EQ(svg_number(-0.001f), "0");
        CHECK_EQ(svg_number(0), "0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("css_color: #rrggbb when opaque, rgba otherwise")
    {
        CHECK_EQ(css_color(Color::rgb(0x12AB34)), "#12ab34");
        CHECK_EQ(css_color(Color::rgb(0x12AB34, 128)), "rgba(18,171,52,0.5)");
        CHECK_EQ(css_color(Color::rgb(0, 0, 0, 0)), "rgba(0,0,0,0)");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("xml_escape: &, <, > and quotes")
    {
        CHECK_EQ(xml_escape("a & b <c> \"d\" 'e'"), "a &amp; b &lt;c&gt; &quot;d&quot; 'e'");
        CHECK_EQ(xml_escape(""), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("base64: groups of three bytes, padded with =")
    {
        const auto encode = [](const std::string& text) { return base64(std::vector<unsigned char>(text.begin(), text.end())); };
        CHECK_EQ(encode(""), "");
        CHECK_EQ(encode("f"), "Zg==");
        CHECK_EQ(encode("fo"), "Zm8=");
        CHECK_EQ(encode("foo"), "Zm9v");
        CHECK_EQ(encode("foobar"), "Zm9vYmFy");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("css_string: between apostrophes, \\ and ' escaped, control characters in hexadecimal")
    {
        CHECK_EQ(css_string("Inter"), "'Inter'");
        CHECK_EQ(css_string("it's"), "'it\\'s'");
        CHECK_EQ(css_string("a\\b"), "'a\\\\b'");
        CHECK_EQ(css_string("a\nb"), "'a\\a b'");
    }
}
