// Unit tests of painter_svg.hpp: escaping of the CSS strings and of the texts.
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
}
