// Unit tests of painter_svg.hpp: escaping of the CSS strings and of the texts.
#include "image_file.hpp"

#include <sle/painter_svg.hpp>

#include <doctest/doctest.h>

#include <sstream>
#include <string>

using namespace sle;

TEST_SUITE("painter_svg")
{
    // ----------------------------------------------------------------------
    TEST_CASE("SvgPainter: family names and url are escaped in the CSS strings and in XML")
    {
        SvgOptions options;
        options.fonts.push_back({.family = "a'b\"c<d", .file = nullptr, .url = "f'o\\o\n.ttf", .fallbacks = {"e&f"}});
        std::ostringstream out;
        {
            SvgPainter painter(out, {10, 10}, options);
            painter.text({0, 5}, Font{.family = "a'b\"c<d"}, Color::rgb(0), "x'y\"z<");
        }
        const std::string svg = out.str();
        CHECK_NE(svg.find(R"(font-family: 'sl-a\'b&quot;c&lt;d';)"), std::string::npos);
        CHECK_NE(svg.find(R"(src: url('f\'o\\o\a .ttf');)"), std::string::npos);
        CHECK_NE(svg.find(R"(font-family="'sl-a\'b&quot;c&lt;d', 'sl-e&amp;f', sans-serif")"), std::string::npos);
        CHECK_NE(svg.find(R"(>x'y&quot;z&lt;</text>)"), std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("SvgPainter: an ordinary family name is unchanged")
    {
        SvgOptions options;
        options.fonts.push_back({.family = "ui", .file = nullptr, .url = "Inter.ttf", .fallbacks = {}});
        std::ostringstream out;
        {
            SvgPainter painter(out, {10, 10}, options);
            painter.text({0, 5}, Font{.family = "ui"}, Color::rgb(0), "a");
        }
        const std::string svg = out.str();
        CHECK_NE(svg.find("@font-face { font-family: 'sl-ui'; src: url('Inter.ttf'); }"), std::string::npos);
        CHECK_NE(svg.find(R"(font-family="'sl-ui', sans-serif")"), std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("SvgPainter: one @font-face per face drawn, weight and style of the text")
    {
        SvgOptions options;
        options.fonts.push_back({.family = "ui", .url = "Inter-Regular.ttf"});
        options.fonts.push_back({.family = "ui", .url = "Inter-Bold.ttf", .weight = FontWeight::Bold});
        options.fonts.push_back({.family = "ui", .url = "Inter-BoldItalic.ttf", .weight = FontWeight::Bold, .style = FontStyle::Italic});
        std::ostringstream out;
        {
            SvgPainter painter(out, {10, 10}, options);
            painter.text({0, 5}, Font{.family = "ui"}, Color::rgb(0), "regular");
            painter.text({0, 5}, Font{.family = "ui", .weight = FontWeight::Bold, .style = FontStyle::Italic}, Color::rgb(0), "both");
        }
        const std::string svg = out.str();
        CHECK_NE(svg.find("@font-face { font-family: 'sl-ui'; src: url('Inter-Regular.ttf'); }"), std::string::npos);
        CHECK_EQ(svg.find("Inter-Bold.ttf"), std::string::npos);   // face given, but not drawn: not in the SVG
        CHECK_NE(svg.find("@font-face { font-family: 'sl-ui'; font-weight: bold; font-style: italic; src: url('Inter-BoldItalic.ttf'); }"),
                 std::string::npos);
        CHECK_NE(svg.find(R"(font-family="'sl-ui', sans-serif" font-size="12" fill=)"), std::string::npos);
        CHECK_NE(svg.find(R"(font-family="'sl-ui', sans-serif" font-size="12" font-weight="bold" font-style="italic" fill=)"),
                 std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("SvgPainter: the faces of the fallback families of a drawn face are declared, the others are not")
    {
        SvgOptions options;
        options.fonts.push_back({.family = "ui", .url = "ui.ttf", .fallbacks = {"symbols"}});
        options.fonts.push_back({.family = "symbols", .url = "symbols.ttf"});
        options.fonts.push_back({.family = "mono", .url = "mono.ttf"});
        std::ostringstream out;
        {
            SvgPainter painter(out, {10, 10}, options);
            painter.text({0, 5}, Font{.family = "ui"}, Color::rgb(0), "a");
        }
        const std::string svg = out.str();
        CHECK_NE(svg.find("url('ui.ttf')"), std::string::npos);
        CHECK_NE(svg.find("url('symbols.ttf')"), std::string::npos);
        CHECK_EQ(svg.find("mono.ttf"), std::string::npos);
        CHECK_LT(svg.find("<style>"), svg.find("<text"));   // header before the drawing
        CHECK(svg.ends_with("</svg>\n"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("SvgPainter: an image embedded once, cut at its area, repeated by a pattern")
    {
        const ImagePtr image = test::image();
        std::ostringstream out;
        {
            SvgPainter painter(out, {100, 100}, {});
            const Rect area{0, 0, 100, 100};
            painter.image(*image, {.copy = {10, 10, 40, 20}, .area = area});
            painter.image(*image, {.copy = {-10, 10, 40, 20}, .area = area, .corners = Corners::all(8), .opacity = 0.5f});
            painter.image(*image, {.copy = {0, 10, 4, 2}, .repeat_x = true, .area = area});
        }
        const std::string svg = out.str();
        const auto count = [&](const std::string& part) {
            int found = 0;
            for (std::size_t at = svg.find(part); at != std::string::npos; at = svg.find(part, at + 1)) {
                ++found;
            }
            return found;
        };
        CHECK_EQ(count("data:image/png;base64,"), 1);
        CHECK_EQ(count("<use href=\"#image1\""), 3);
        CHECK_NE(svg.find(R"svg(<g><use href="#image1" transform="translate(10 10) scale(40 20)"/></g>)svg"), std::string::npos);
        CHECK_NE(svg.find(R"(width="100" height="100" rx="8"/></clipPath>)"), std::string::npos);
        CHECK_NE(svg.find(R"svg(<g clip-path="url(#clip1)" opacity="0.5">)svg"), std::string::npos);
        CHECK_NE(svg.find(R"svg(<rect x="0" y="10" width="100" height="2" fill="url(#pattern1)"/>)svg"), std::string::npos);
    }
}
