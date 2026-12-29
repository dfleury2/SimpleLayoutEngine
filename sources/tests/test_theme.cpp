// Unit tests of theme.hpp: colors of the engine (ThemeOptions), fonts and icons of an Engine.
#include <sle/internal/assets.hpp>
#include <sle/internal/builder.hpp>
#include <sle/internal/widget_type.hpp>

#include <sle/engine.hpp>
#include <sle/painter_svg.hpp>
#include <sle/theme.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// SVG of the node `main` of `engine`, 10 × 10.
// --------------------------------------------------------------------------
std::string svg(Engine& engine)
{
    std::ostringstream out;
    SvgPainter painter(out, {10, 10}, {});
    engine.draw("main", {0, 0, 10, 10}, {}, painter);
    painter.finish();
    return out.str();
}

// --------------------------------------------------------------------------
int distance(const Color& x, const Color& y)
{
    return std::max({std::abs(x.r - y.r), std::abs(x.g - y.g), std::abs(x.b - y.b), std::abs(x.a - y.a)});
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("engine_color_name: names of language § 11.2, in its order, found again by find_engine_color")
{
    std::vector<std::string> names;
    for (const EngineColor color : kEngineColors) {
        names.push_back(engine_color_name(color));
        CHECK_EQ(find_engine_color(engine_color_name(color)), color);
    }
    CHECK_EQ(names, (std::vector<std::string>{"background", "foreground", "control", "border", "primary", "muted"}));
    CHECK_EQ(find_engine_color("amber"), std::nullopt);
    CHECK_EQ(find_engine_color(""), std::nullopt);
}

// --------------------------------------------------------------------------
TEST_CASE("ThemeOptions: colors of Dear ImGui by default, opaque, read by get")
{
    const ThemeOptions o;
    CHECK_EQ(o.background, Color::rgb(0x0F0F0F));
    CHECK_EQ(o.foreground, Colors::White);
    CHECK_EQ(o.control, Color::rgb(0x23456D));   // Button over WindowBg
    CHECK_EQ(o.border, Color::rgb(0x3F3F48));
    CHECK_EQ(o.primary, Color::rgb(0x4296FA));
    CHECK_EQ(o.muted, Color::rgb(0x808080));
    for (const EngineColor color : kEngineColors) {
        CHECK_EQ(o.get(color).a, 255);
    }
    const ThemeOptions custom{.control = Colors::Red, .muted = Colors::Green};
    CHECK_EQ(custom.get(EngineColor::Control), Colors::Red);
    CHECK_EQ(custom.get(EngineColor::Muted), Colors::Green);
    CHECK_EQ(custom.get(EngineColor::Background), o.background);
}

// --------------------------------------------------------------------------
// Values of the compiled CSS of Bootstrap 5.3.3, computed from `light` and `dark`: up to 6 for a component.
// --------------------------------------------------------------------------
TEST_CASE("ThemeOptions::CreateTheme: default colors, close to those of Bootstrap")
{
    const ThemeOptions dark = ThemeOptions::CreateTheme({}, ColorMode::Dark);
    CHECK_LE(distance(dark.background, Color::rgb(0x212529)), 0);
    CHECK_LE(distance(dark.foreground, Color::rgb(0xDEE2E6)), 6);
    CHECK_LE(distance(dark.control, Color::rgb(0x343A40)), 6);
    CHECK_LE(distance(dark.border, Color::rgb(0x495057)), 6);
    CHECK_LE(distance(dark.muted, Color::rgb(0xDEE2E6, 191)), 6);
    CHECK_EQ(dark.primary, Color::rgb(0x0D6EFD));

    const ThemeOptions light = ThemeOptions::CreateTheme({}, ColorMode::Light);
    CHECK_EQ(light.background, Colors::White);
    CHECK_EQ(light.foreground, Color::rgb(0x212529));
    CHECK_LE(distance(light.control, Color::rgb(0xE9ECEF)), 6);
    CHECK_LE(distance(light.border, Color::rgb(0xDEE2E6)), 6);
    CHECK_LE(distance(light.muted, Color::rgb(0x212529, 191)), 6);
}

// --------------------------------------------------------------------------
TEST_CASE("ThemeOptions::CreateTheme: backgrounds, texts and borders follow light and dark, primary is kept")
{
    const ThemeColor colors = {.primary = Colors::Purple, .light = Color::rgb(0xFFEEDD), .dark = Color::rgb(0x001133)};
    const ThemeOptions dark = ThemeOptions::CreateTheme(colors, ColorMode::Dark);
    CHECK_EQ(dark.background, colors.dark);
    CHECK_EQ(dark.foreground, colors.light.mix(colors.dark, 11));
    CHECK_EQ(dark.control, colors.light.mix(colors.dark, 90));
    CHECK_EQ(dark.border, colors.light.mix(colors.dark, 80));
    CHECK_EQ(dark.muted, dark.foreground.with_opacity(0.75f));
    CHECK_EQ(dark.primary, Colors::Purple);

    const ThemeOptions light = ThemeOptions::CreateTheme(colors, ColorMode::Light);
    CHECK_EQ(light.background, Colors::White);
    CHECK_EQ(light.foreground, colors.dark);
    CHECK_EQ(light.control, colors.light.mix(colors.dark, 6));
    CHECK_EQ(light.border, colors.light.mix(colors.dark, 11));
    CHECK_EQ(light.primary, Colors::Purple);
}

// --------------------------------------------------------------------------
TEST_CASE("Engine: colors given to the constructor, used by the fallbacks and by a written name")
{
    Engine imgui;
    CHECK_EQ(imgui.colors(), ThemeOptions{});

    const ThemeOptions colors{.control = Color::rgb(0x102030), .border = Color::rgb(0x405060), .primary = Color::rgb(0x708090)};
    Engine engine(colors);
    CHECK_EQ(engine.colors(), colors);
    // Fallback of a Button (`control`, `1dpx border`), and a color of the engine written in the file.
    REQUIRE(engine.load_text(R"(Column #main { Button { height: 10px; } Row { height: 10px; background: primary; } })"));
    const std::string s = svg(engine);
    CHECK_NE(s.find("#102030"), std::string::npos);
    CHECK_NE(s.find("#405060"), std::string::npos);
    CHECK_NE(s.find("#708090"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("Engine: the only color names are those of the engine")
{
    Engine engine;
    CHECK(engine.load_text("Row #main { background: control; border: 1dpx border; color: muted; }"));
    CHECK_FALSE(engine.load_text("Row #main { background: amber; }"));
    CHECK_FALSE(engine.load_text("Row #main { background: body-bg; }"));
    CHECK(engine.load_text("$amber = #f2a541; Row #main { background: $amber; }"));
}

// --------------------------------------------------------------------------
TEST_CASE("TypeRegistry: own fallbacks that name a color of the engine resolved with the colors of the registry")
{
    const ThemeOptions colors{.control = Color::rgb(0x112233), .border = Color::rgb(0x445566)};
    const TypeRegistry registry(colors);
    CHECK_EQ(registry.colors(), colors);
    const WidgetType& button = registry.at("Button");
    CHECK_EQ(button.property(Property::background_color).fallback.value, Value::Color(colors.control));
    CHECK_EQ(button.property(Property::border).fallback.value, Value::List({Value::Dpx(1), Value::Color(colors.border)}));
    CHECK_EQ(registry.at("Separator").property(Property::color).fallback.value, Value::Color(colors.border));

    // The shared registry has the default colors.
    CHECK_EQ(builtin_registry().at("Button").property(Property::background_color).fallback.value, Value::Color(ThemeOptions{}.control));
}

// --------------------------------------------------------------------------
TEST_CASE("Engine: font embedded in ImGui by default, Latin text measured")
{
    const Assets a = Assets::engine_defaults({});
    REQUIRE(a.fonts.contains("ui"));
    CHECK_EQ(a.default_family, "ui");
    CHECK_EQ(a.default_font_size, 14);
    const FontFile& file = *a.fonts.at("ui").regular();
    for (const char32_t c : {U'A', U'é', U'ç'}) {
        CAPTURE(int(c));
        CHECK(file.has_glyph(c));
    }
    const FontMetrics metrics(a.fonts);
    CHECK_GT(metrics.width(metrics.font("ui", 13), "Click here"), 0);

    // No "…" in this font: truncation with three dots.
    CHECK_FALSE(file.has_glyph(U'…'));
    const Font font = metrics.font("ui", 13);
    const std::string cut = metrics.truncate(font, "Click here", metrics.width(font, "Click..."));
    CHECK(cut.ends_with("..."));
    CHECK(cut.starts_with("Cl"));
}

// --------------------------------------------------------------------------
TEST_CASE("SvgPainter: letter-spacing of a Label written in pixels, absent without it")
{
    const auto draw = [](const std::string& layout) {
        Engine engine;
        REQUIRE(engine.load_text(layout));
        std::ostringstream out;
        SvgPainter painter(out, {100, 20}, {});
        engine.draw("main", {0, 0, 100, 20}, {}, painter);
        painter.finish();
        return out.str();
    };
    CHECK_NE(draw(R"(Row #main { Label { text: "AB"; font-size: 20px; letter-spacing: 0.5; } })").find(R"(letter-spacing="10")"),
             std::string::npos);
    CHECK_EQ(draw(R"(Row #main { Label { text: "AB"; } })").find("letter-spacing"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("FontMetrics: letter spacing between the letters, in the width and the truncation")
{
    const Assets a = Assets::engine_defaults({});
    const FontMetrics metrics(a.fonts);
    const Font font = metrics.font("ui", 13);
    Font spaced = font;
    spaced.letter_spacing = 3;
    CHECK_EQ(metrics.width(spaced, ""), 0);
    CHECK_EQ(metrics.width(spaced, "A"), metrics.width(font, "A"));
    CHECK_EQ(metrics.width(spaced, "Click"), std::ceil(metrics.width(font, "Click") + 4 * 3));
    // Widths rounded up one by one: one pixel of margin.
    CHECK_EQ(metrics.truncate(spaced, "Click here", metrics.width(spaced, "Cli...") + 1), "Cli...");
    CHECK_EQ(metrics.truncate(spaced, "Click here", metrics.width(spaced, "Cl...") + 1), "Cl...");
}

// --------------------------------------------------------------------------
TEST_CASE("FontMetrics: ellipsize always ends with the mark, truncate only a text that is too long")
{
    const Assets assets = Assets::engine_defaults({});
    const FontMetrics metrics(assets.fonts);
    const Font font = metrics.font("ui", 13);
    CHECK_EQ(metrics.truncate(font, "Click", 1000), "Click");
    CHECK_EQ(metrics.ellipsize(font, "Click", 1000), "Click...");
    CHECK_EQ(metrics.ellipsize(font, "Click", metrics.width(font, "Cli...")), "Cli...");
    CHECK_EQ(metrics.ellipsize(font, "Click", 0), "...");
    CHECK_EQ(metrics.ellipsize(font, "", 1000), "...");
}

// --------------------------------------------------------------------------
TEST_CASE("FontMetrics: x_height, height of the lowercase letters, in proportion to the size")
{
    const Assets assets = Assets::engine_defaults({});
    const FontMetrics metrics(assets.fonts);
    const float height = metrics.x_height(metrics.font("ui", 13));
    CHECK_GT(height, 0);
    CHECK_LT(height, metrics.ascent(metrics.font("ui", 13)));
    CHECK_EQ(metrics.x_height(metrics.font("ui", 26)), doctest::Approx(2 * height));
}

// --------------------------------------------------------------------------
TEST_CASE("Engine: fonts and default font, checked at load and measured")
{
    Assets a;
    CHECK(a.fonts.empty());
    CHECK_EQ(a.default_family, "ui");

    const auto inter = FontFile::load(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf");
    REQUIRE(inter);
    CHECK(a.load_font(inter, {.family = "mono"}).empty());
    a.default_font("mono", 13);
    REQUIRE(a.fonts.contains("mono"));
    CHECK_EQ(a.fonts.at("mono").regular(), inter);
    CHECK(a.fonts.at("mono").fallbacks.empty());
    CHECK_EQ(a.default_family, "mono");
    CHECK_EQ(a.default_font_size, 13);

    // Family unknown on loading, then registered: taken into account by the next load.
    Engine engine;
    const char* src = "Column #main { Label { text: \"a\"; font: mono 12px; } }";
    CHECK_FALSE(engine.load_text(src, "t.layout"));
    CHECK(engine.load_font(inter, {.family = "mono"}));
    CHECK(engine.load_text(src, "t.layout"));
}

// --------------------------------------------------------------------------
TEST_CASE("Engine: icons, chevron by default, checked at load")
{
    Assets a;
    CHECK_EQ(a.find_icon("play"), nullptr);
    a.icon("play", {{.path = {{.kind = PathCmd::Kind::Move}, {.kind = PathCmd::Kind::Close}}, .fill = true}});
    REQUIRE_NE(a.find_icon("play"), nullptr);
    CHECK_EQ(a.find_icon("play")->size(), 1);
    CHECK(a.find_icon("play")->front().fill);

    const Assets defaults = Assets::engine_defaults({});
    REQUIRE_NE(defaults.find_icon("chevron"), nullptr);
    CHECK(defaults.find_icon("chevron")->front().fill);

    Engine engine;
    const char* src = "Column #main { Icon { icon: play; } }";
    CHECK_FALSE(engine.load_text(src, "t.layout"));
    engine.icon("play", {});
    CHECK(engine.load_text(src, "t.layout"));
}

// --------------------------------------------------------------------------
TEST_CASE("FontMetrics: face used for a weight and a style, regular face when the family does not have it")
{
    const std::string dir = SIMPLE_LAYOUT_FONT_DIR;
    Assets a;
    CHECK(a.load_font(FontFile::load(dir + "/Inter-Regular.ttf"), {.family = "ui"}).empty());
    CHECK(a.load_font(FontFile::load(dir + "/Inter-Bold.ttf"), {.family = "ui", .weight = FontWeight::Bold}).empty());
    CHECK(a.load_font(FontFile::load(dir + "/JetBrainsMono-Regular.ttf"), {.family = "ui", .fallback = true}).empty());
    CHECK(a.load_font(FontFile::load(dir + "/Inter-Bold.ttf"), {.family = "heavy", .weight = FontWeight::Bold}).empty());
    CHECK_EQ(a.fonts.at("ui").fallbacks.size(), 1);
    CHECK_FALSE(a.load_font(FontFile::load(dir + "/Inter-Bold.ttf"), {.family = "italic"}).empty());

    const FontMetrics metrics(a.fonts);
    CHECK(metrics.has_family("ui"));
    CHECK_FALSE(metrics.has_family("heavy"));   // no regular face
    CHECK(metrics.has_face("ui", FontWeight::Bold, FontStyle::Normal));
    CHECK_FALSE(metrics.has_face("ui", FontWeight::Regular, FontStyle::Italic));

    const Font regular = metrics.font("ui", 14);
    const Font bold = metrics.font("ui", 14, FontWeight::Bold);
    const Font italic = metrics.font("ui", 14, FontWeight::Regular, FontStyle::Italic);
    CHECK_EQ(bold.weight, FontWeight::Bold);
    CHECK_GT(metrics.width(bold, "Wide text"), metrics.width(regular, "Wide text"));
    // Missing face: the regular one, and the font says so.
    CHECK_EQ(italic.weight, FontWeight::Regular);
    CHECK_EQ(italic.style, FontStyle::Normal);
    CHECK_EQ(metrics.width(italic, "Wide text"), metrics.width(regular, "Wide text"));
    CHECK_EQ(metrics.font("ui", 14, FontWeight::Bold, FontStyle::Italic).weight, FontWeight::Regular);
}
