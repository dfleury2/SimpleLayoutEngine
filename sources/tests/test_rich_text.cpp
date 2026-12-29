// Unit tests of internal/rich_text.hpp: runs, lines, frames and decorations of a text with `markup` or
// `text-decoration`, from the layout to the painter.
#include "helpers.hpp"

#include <sle/internal/context_menu.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/rich_text.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

using namespace sle;
using namespace sle::test;

namespace {

// Styles named by the texts of the tests.
const std::string kStyles = R"(
style big { font-size: 2em; }
style key { background: #112233; border: 2dpx #445566; rounding: 3px; padding: 1px 5px 2px 7px; }
style red { color: #ff0000; }
style half { opacity: 0.5; }
)";

constexpr Color kRed = Color::rgb(0xFF0000);
constexpr Color kKeyBackground = Color::rgb(0x112233);

// --------------------------------------------------------------------------
// Painter that keeps what is drawn, in order.
// --------------------------------------------------------------------------
class RecordingPainter final : public Painter
{
  public:
    struct Shape
    {
        Rect rect;
        Color fill;
        Stroke stroke;
        std::size_t texts_before = 0;   // texts already drawn: behind the others
    };
    struct Text
    {
        std::string text;
        Vec2 baseline;
        Font font;
        Color color;
    };

    void rect(const Rect& rect, const Fill& fill, const Stroke& stroke, const Corners&) override
    {
        shapes.push_back({
            .rect = rect,
            .fill = fill.color,
            .stroke = stroke,
            .texts_before = texts.size(),
        });
    }
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke&) override {}
    void text(const Vec2 baseline, const Font& font, const Color color, const std::string_view text) override
    {
        texts.push_back({
            .text = std::string(text),
            .baseline = baseline,
            .font = font,
            .color = color,
        });
    }
    void image(const ImageFile&, const ImageFill&) override {}
    void push_clip(const Rect& rect) override { clips.push_back(rect); }
    void pop_clip() override {}

    std::vector<Shape> shapes;
    std::vector<Text> texts;
    std::vector<Rect> clips;
};

// --------------------------------------------------------------------------
// Layout whose root #main contains a Label with `properties`, laid out and drawn in a rectangle; the root has the font
// `ui` of 10px.
// --------------------------------------------------------------------------
struct Drawn
{
    explicit Drawn(const std::string& properties, const std::string& styles = kStyles, const Vec2 size = {.x = 400, .y = 100})
        : Drawn(Node{"Label { " + properties + " }"}, styles, size)
    {
    }

    // Any other node, instead of the Label.
    struct Node
    {
        std::string source;
    };
    explicit Drawn(const Node& node, const std::string& styles = kStyles, const Vec2 size = {.x = 400, .y = 100})
    {
        // The four faces of the family.
        const std::string directory = std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-";
        (void)host.assets.load_font(FontFile::load(directory + "Bold.ttf"), {.family = "ui", .weight = FontWeight::Bold});
        (void)host.assets.load_font(FontFile::load(directory + "Italic.ttf"), {.family = "ui", .style = FontStyle::Italic});

        const std::string source = styles + "Column #main { font: ui 10px; color: #ffffff; " + node.source + " }";
        INFO(source);
        loaded = load(source, host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        root = build_tree(loaded.program, loaded.program.nodes.at("main"), nlohmann::json::object(), log);
        link_parents(root);

        const DrawOptions options;
        const FrameContext frame{host.assets, options, log};
        std::vector<LayoutBox> boxes;
        layout_and_draw(root, {0, 0, size.x, size.y}, frame, painter, boxes);
        for (const Diagnostic& diagnostic : log.take()) {
            warnings.push_back(diagnostic.message);
        }
    }

    [[nodiscard]] const Widget& label() const { return root.children.at(0); }
    [[nodiscard]] RichText text() const { return rich_text(label()); }

    // Texts drawn, in order.
    [[nodiscard]] std::vector<std::string> shown() const
    {
        std::vector<std::string> texts;
        for (const auto& text : painter.texts) {
            texts.push_back(text.text);
        }
        return texts;
    }

    Host host = make_host();
    FontMetrics metrics{host.assets.fonts};
    Loaded loaded;
    RuntimeLog log;
    Widget root;
    RecordingPainter painter;
    std::vector<std::string> warnings;
};

// --------------------------------------------------------------------------
// Label whose text is read with its tags.
// --------------------------------------------------------------------------
Drawn markup(const std::string& text, const std::string& properties = {})
{
    return Drawn("text: \"" + text + "\"; markup: true; " + properties);
}

using Texts = std::vector<std::string>;

}   // namespace

TEST_SUITE("rich_text")
{
    // ----------------------------------------------------------------------
    TEST_CASE("Label: the tags are read with markup only")
    {
        CHECK_EQ(Drawn("text: \"a <b>b</b>\";").shown(), Texts{"a <b>b</b>"});
        CHECK_EQ(Drawn("text: \"a <b>b</b>\"; markup: false;").shown(), Texts{"a <b>b</b>"});
        CHECK_EQ(markup("a <b>b</b>").shown(), Texts{"a ", "b"});
        CHECK_EQ(markup("&lt;b>").shown(), Texts{"<b>"});
        CHECK_EQ(markup("").shown(), Texts{});
        CHECK_EQ(markup("").warnings, Texts{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text_decoration_of: none, one or several lines")
    {
        CHECK_FALSE(text_decoration_of(Value::Null()).visible());
        CHECK_FALSE(text_decoration_of(Value::Symbol("none")).visible());
        CHECK_EQ(text_decoration_of(Value::Symbol("underline")), TextDecoration{.underline = true});
        CHECK_EQ(text_decoration_of(Value::String("overline")), TextDecoration{.overline = true});
        CHECK_EQ(text_decoration_of(Value::List({Value::Symbol("underline"), Value::Symbol("line-through")})),
                 TextDecoration{.underline = true, .line_through = true});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("predefined tags: weight, style and decoration; a style of the same name replaces them")
    {
        const Drawn drawn = markup("<b>b</b><i>i</i><u>u</u><s>s</s>");
        CHECK_EQ(drawn.warnings, Texts{});
        REQUIRE_EQ(drawn.painter.texts.size(), 4);
        CHECK_EQ(drawn.painter.texts[0].font.weight, FontWeight::Bold);
        CHECK_EQ(drawn.painter.texts[1].font.style, FontStyle::Italic);
        const RichText text = drawn.text();
        CHECK_EQ(text.elements[3].decoration, TextDecoration{.underline = true});
        CHECK_EQ(text.elements[4].decoration, TextDecoration{.line_through = true});

        const Drawn replaced("text: \"<b>b</b>\"; markup: true;", "style b { color: #ff0000; }");
        REQUIRE_EQ(replaced.painter.texts.size(), 1);
        CHECK_EQ(replaced.painter.texts[0].font.weight, FontWeight::Regular);
        CHECK_EQ(replaced.painter.texts[0].color, kRed);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("a run takes the values of the text around it, em multiplies its size, opacity multiplies")
    {
        const Drawn drawn = markup("a<red>b<big>c<half>d<half>e</half></half></big></red>", "opacity: 0.5; letter-spacing: 0.1;");
        REQUIRE_EQ(drawn.painter.texts.size(), 5);
        const auto& texts = drawn.painter.texts;
        CHECK_EQ(texts[0].color, Colors::White.with_opacity(0.5f));
        CHECK_EQ(texts[1].color, kRed.with_opacity(0.5f));
        CHECK_EQ(texts[1].font.size, 10);
        CHECK_EQ(texts[2].font.size, 20);
        CHECK_EQ(texts[2].font.letter_spacing, doctest::Approx(2));   // em of the font of the run
        CHECK_EQ(texts[3].color, kRed.with_opacity(0.25f));
        CHECK_EQ(texts[4].color, kRed.with_opacity(0.125f));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("the shorthand font sets the weight back")
    {
        const Drawn drawn("text: \"<b><small>a</small></b>\"; markup: true;", "style small { font: ui 8px; }");
        REQUIRE_EQ(drawn.painter.texts.size(), 1);
        CHECK_EQ(drawn.painter.texts[0].font.weight, FontWeight::Regular);
        CHECK_EQ(drawn.painter.texts[0].font.size, 8);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("<style …>: its properties, the wrong ones ignored with a warning")
    {
        const Drawn drawn = markup("<style color: #ff0000; font-size: 20px;>a</style>");
        CHECK_EQ(drawn.warnings, Texts{});
        REQUIRE_EQ(drawn.painter.texts.size(), 1);
        CHECK_EQ(drawn.painter.texts[0].color, kRed);
        CHECK_EQ(drawn.painter.texts[0].font.size, 20);

        // The others apply.
        const auto warning = [](const std::string& property) {
            const Drawn wrong = markup("<style " + property + " color: #ff0000;>a</style>");
            REQUIRE_EQ(wrong.painter.texts.size(), 1);
            CHECK_EQ(wrong.painter.texts[0].color, kRed);
            REQUIRE_EQ(wrong.warnings.size(), 1);
            return wrong.warnings.front();
        };
        CHECK_EQ(warning("gap: 2px;"), "markup: property gap not applicable to a tag");
        CHECK_EQ(warning("padding: 1px 2px 3px;"), "markup: padding: 1, 2 or 4 values expected");
        CHECK_EQ(warning("rounding: 3;"), "rounding: unitless length (write for example 8px or 1dpx)");
        CHECK_NE(warning("text-decoration: wavy;").find("text-decoration: invalid value"), std::string::npos);
        CHECK_NE(warning("font-name: nothing;").find("unknown font family: nothing"), std::string::npos);

        // An invalid color: that of the text around.
        const Drawn color = markup("<red><style color: nothing;>a</style></red>");
        CHECK_EQ(color.painter.texts.at(0).color, kRed);
        CHECK_EQ(color.warnings, Texts{"invalid color: nothing"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("a named style: what does not apply to a run is ignored with a warning")
    {
        const Drawn drawn("text: \"<odd>a</odd>\"; markup: true;",
                          "style odd { gap: 2px; use other; :hover { color: #00ff00; } } style other { color: #ff0000; }");
        REQUIRE_EQ(drawn.painter.texts.size(), 1);
        CHECK_EQ(drawn.painter.texts[0].color, kRed);
        REQUIRE_EQ(drawn.warnings.size(), 2);
        CHECK_NE(drawn.warnings[0].find("property gap of style 'odd' not applicable to markup tag"), std::string::npos);
        CHECK_NE(drawn.warnings[1].find("state block of style 'odd' not allowed in markup tag"), std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("split_rich_lines: a run over several lines, empty lines kept")
    {
        CHECK_EQ(split_rich_lines({}), std::vector<RichRuns>{{}});
        CHECK_EQ(split_rich_lines({{"a\nb", 0}, {"c", 1}}), std::vector<RichRuns>{{{"a", 0}}, {{"b", 0}, {"c", 1}}});
        CHECK_EQ(split_rich_lines({{"a\n\n", 1}}), std::vector<RichRuns>{{{"a", 1}}, {}, {}});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("layout_rich_line: runs end to end, on a shared baseline, the font of the node always counted")
    {
        const Drawn drawn = markup("a<big>b</big>c");
        const RichText text = drawn.text();
        const std::vector<RichLine> lines = layout_rich_text(text, drawn.metrics);
        REQUIRE_EQ(lines.size(), 1);
        const RichLine& line = lines[0];
        const Font& small = text.elements[0].font;
        const Font& big = text.elements[1].font;
        REQUIRE_EQ(line.pieces.size(), 3);
        CHECK_EQ(line.pieces[1].x, drawn.metrics.width(small, "a"));
        CHECK_EQ(line.pieces[2].x, line.pieces[1].x + drawn.metrics.width(big, "b"));
        CHECK_EQ(line.width, line.pieces[2].x + drawn.metrics.width(small, "c"));
        CHECK_EQ(line.ascent, drawn.metrics.ascent(big));
        CHECK_EQ(line.height, 20);

        // The label has this size, and its texts are on the same baseline.
        CHECK_EQ(drawn.label().measured_w, line.width);
        CHECK_EQ(drawn.label().measured_h, 20);
        for (const auto& shown : drawn.painter.texts) {
            CHECK_EQ(shown.baseline.y, drawn.metrics.ascent(big));
        }

        // A smaller run, or an empty line, does not reduce the line.
        CHECK_EQ(markup("<style font-size: 5px;>a</style>").label().measured_h, 10);
        CHECK_EQ(markup("<big>a</big>\\n\\nb").label().measured_h, 40);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("layout_rich_line: the letter-spacing is also between two runs")
    {
        const Drawn drawn = markup("a<red>b</red>", "letter-spacing: 0.4;");
        const Drawn plain = Drawn("text: \"ab\"; letter-spacing: 0.4;");
        CHECK_EQ(drawn.label().measured_w, doctest::Approx(plain.label().measured_w).epsilon(0.1));
        CHECK_EQ(layout_rich_text(drawn.text(), drawn.metrics)[0].pieces[1].x, drawn.metrics.width(drawn.text().elements[0].font, "a") + 4);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("frame: horizontal padding in the line, vertical padding out of it, behind the text")
    {
        const Drawn drawn = markup("a<key>b</key>c");
        const RichText text = drawn.text();
        const RichLine line = layout_rich_text(text, drawn.metrics)[0];
        const float before = drawn.metrics.width(text.elements[0].font, "a");
        const float inside = drawn.metrics.width(text.elements[1].font, "b");
        CHECK_EQ(line.height, 10);
        CHECK_EQ(line.pieces[1].x, before + 7);
        CHECK_EQ(line.pieces[2].x, before + 7 + inside + 5);

        // Background, then border inside of the frame.
        REQUIRE_EQ(drawn.painter.shapes.size(), 2);
        const auto& background = drawn.painter.shapes[0];
        CHECK_EQ(background.fill, kKeyBackground);
        CHECK_EQ(background.texts_before, 0);
        CHECK_EQ(background.rect.x, before);
        CHECK_EQ(background.rect.w, 7 + inside + 5);
        CHECK_EQ(background.rect.y, -1);
        CHECK_EQ(background.rect.h, 1 + 10 + 2);
        CHECK_EQ(drawn.painter.shapes[1].stroke.width, 2);
        CHECK_EQ(drawn.painter.shapes[1].stroke.color, Color::rgb(0x445566));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("frame: a missing border color is that of the run, the opacity applies to it")
    {
        const Drawn drawn = markup("<style border: 1px; color: #ff0000; opacity: 0.5;>a</style>");
        REQUIRE_EQ(drawn.painter.shapes.size(), 1);
        CHECK_EQ(drawn.painter.shapes[0].stroke.color, kRed.with_opacity(0.5f));

        const Drawn sides = markup("<style border-bottom: 1px #ff0000;>a</style>");
        REQUIRE_EQ(sides.painter.shapes.size(), 1);
        CHECK_EQ(sides.painter.shapes[0].fill, kRed);
        CHECK_EQ(sides.painter.shapes[0].rect.h, 1);
        CHECK_EQ(sides.painter.shapes[0].rect.bottom(), 10);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("frame: one per line, nested ones after those that contain them, not inherited")
    {
        const Drawn lines = markup("<key>a\\nb</key>");
        CHECK_EQ(lines.painter.shapes.size(), 4);

        const Drawn nested = markup("<key>a<style background: #ff0000;>b</style>c</key>");
        const RichLine line = layout_rich_text(nested.text(), nested.metrics)[0];
        REQUIRE_EQ(line.spans.size(), 3);
        CHECK_EQ(line.spans[1].right, line.width);
        CHECK_EQ(line.spans[2].left, line.pieces[1].x);   // no padding of its own
        CHECK_EQ(nested.painter.shapes.back().fill, kRed);

        // Two tags of the same name are two frames.
        CHECK_EQ(layout_rich_text(markup("<key>a</key><key>b</key>").text(), nested.metrics)[0].spans.size(), 3);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("truncate_rich_line: the run cut ends with the mark and closes its frame")
    {
        const Drawn drawn = markup("abc <key>defghij</key> klm");
        const RichText text = drawn.text();
        const RichLine line = layout_rich_text(text, drawn.metrics)[0];
        const auto cut = [&](const float width) {
            const RichLine shown = truncate_rich_line(text, line, drawn.metrics, width);
            CHECK_LE(shown.width, width);
            RichRuns runs;
            for (const RichPiece& piece : shown.pieces) {
                runs.push_back(piece.run);
            }
            return runs;
        };

        CHECK_EQ(cut(line.width).size(), 3);
        CHECK_EQ(cut(line.width - 1).back().element, 0);
        CHECK(cut(line.width - 1).back().text.ends_with("…"));

        // In the frame: its right padding still fits.
        const RichRuns framed = cut(line.pieces[1].x + 30);
        REQUIRE_EQ(framed.size(), 2);
        CHECK_EQ(framed[1].element, 1);
        CHECK(framed[1].text.ends_with("…"));

        // No room for the mark in the frame: at the end of the previous run, which is complete or not.
        const RichRuns before = cut(line.pieces[1].x + 6);
        REQUIRE_EQ(before.size(), 1);
        CHECK(before[0].text.ends_with("…"));

        // Nothing fits: the mark alone.
        const RichLine alone = truncate_rich_line(text, line, drawn.metrics, 1);
        REQUIRE_EQ(alone.pieces.size(), 1);
        CHECK_EQ(alone.pieces[0].run.text, "…");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Label: overflow and text-align act on the whole line")
    {
        const Drawn cut = markup("abc <b>defghij</b>", "width: 40px;");
        CHECK(cut.shown().back().ends_with("…"));
        CHECK(cut.painter.clips.empty());

        const Drawn clipped = markup("abc <key>defghij</key>", "width: 40px; overflow: clip;");
        CHECK_EQ(clipped.shown(), Texts{"abc ", "defghij"});
        REQUIRE_EQ(clipped.painter.clips.size(), 1);
        CHECK_EQ(clipped.painter.clips[0].w, 40);
        CHECK_EQ(clipped.painter.clips[0].y, -1);   // the vertical padding of the frame is not cut

        const Drawn right = markup("a<b>b</b>\\nabcd", "width: 200px; text-align: right;");
        const auto lines = layout_rich_text(right.text(), right.metrics);
        CHECK_EQ(right.painter.texts[0].baseline.x, 200 - lines[0].width);
        CHECK_EQ(right.painter.texts[2].baseline.x, 200 - lines[1].width);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text-decoration of a Label: over its whole width, without changing its size")
    {
        const std::string text = "text: \"a b\"; ";
        const Drawn plain(text);
        const Drawn drawn(text + "text-decoration: underline overline line-through; color: #ff0000;");
        CHECK_EQ(drawn.label().measured_w, plain.label().measured_w);
        CHECK_EQ(drawn.label().measured_h, plain.label().measured_h);
        CHECK(plain.painter.shapes.empty());

        REQUIRE_EQ(drawn.painter.shapes.size(), 3);
        const float baseline = drawn.painter.texts[0].baseline.y;
        CHECK_EQ(baseline, plain.metrics.ascent(plain.label().box.font));
        for (const auto& line : drawn.painter.shapes) {
            CHECK_EQ(line.fill, kRed);
            CHECK_EQ(line.rect.x, 0);
            CHECK_EQ(line.rect.w, plain.label().measured_w);
            CHECK_EQ(line.rect.h, 1);
        }

        // Under, over (behind the text), through (over the text).
        CHECK_GE(drawn.painter.shapes[0].rect.y, baseline);
        CHECK_EQ(drawn.painter.shapes[1].rect.y, 0);
        CHECK_LT(drawn.painter.shapes[2].rect.y, baseline);
        CHECK_GT(drawn.painter.shapes[2].rect.y, 0);
        CHECK_EQ(drawn.painter.shapes[1].texts_before, 0);
        CHECK_EQ(drawn.painter.shapes[2].texts_before, 1);

        CHECK(Drawn(text + "text-decoration: none;").painter.shapes.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text-decoration: added up, each line with the color and the thickness of the text that writes it")
    {
        const Drawn drawn = markup("<u>a<red><style font-size: 28px; text-decoration: overline;>b</style></red>"
                                   "<style text-decoration: none;>c</style></u>");
        REQUIRE_EQ(drawn.painter.shapes.size(), 2);
        const auto& underline = drawn.painter.shapes[0];
        const auto& overline = drawn.painter.shapes[1];
        CHECK_EQ(underline.fill, Colors::White);
        CHECK_EQ(underline.rect.h, 1);
        CHECK_EQ(underline.rect.w, drawn.label().measured_w);   // under the two others, `none` removes nothing
        CHECK_EQ(overline.fill, kRed);
        CHECK_EQ(overline.rect.h, 2);
        CHECK_EQ(overline.rect.x, drawn.painter.texts[1].baseline.x);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("markup in the types with a text or a tooltip, text-decoration in those with a text")
    {
        for (const WidgetType& type : builtin_types()) {
            CAPTURE(type.name());
            CHECK_EQ(type.accepts(Property::markup), type.accepts(Property::text) || type.accepts(Property::tooltip));
            CHECK_EQ(type.accepts(Property::text_decoration), type.accepts(Property::text));
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text_line_size: a single line, a line feed is a space")
    {
        const Drawn plain(Drawn::Node{"Toggle { text: \"a b\"; font: ui 10px; }"});
        const Drawn tags(Drawn::Node{"Toggle { text: \"a\\n<red>b</red>\"; markup: true; font: ui 10px; }"});
        CHECK_EQ(tags.shown(), Texts{"a ", "b"});
        const Vec2 size = text_line_size(tags.label(), tags.metrics);
        CHECK_EQ(size.y, 10);
        CHECK_EQ(size.x, doctest::Approx(text_line_size(plain.label(), plain.metrics).x).epsilon(0.1));
        CHECK_EQ(text_line_size(plain.label(), plain.metrics).y, 10);

        const Drawn big(Drawn::Node{"Toggle { text: \"a<big>b</big>\"; markup: true; font: ui 10px; }"});
        CHECK_EQ(text_line_size(big.label(), big.metrics).y, 20);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Button: the runs in its content, centered in its height, never cut")
    {
        const Drawn plain(Drawn::Node{"Row { Button { text: \"Save R\"; } }"});
        const Drawn drawn(Drawn::Node{"Row { Button { text: \"Save <key>R</key>\"; markup: true; } }"});
        const Widget& button = drawn.label().children.at(0);
        const Widget& plain_button = plain.label().children.at(0);
        CHECK_EQ(drawn.shown(), Texts{"Save ", "R"});
        CHECK_EQ(button.rect.h, plain_button.rect.h);
        CHECK_GE(button.rect.w, plain_button.rect.w + 12);   // padding of the frame
        CHECK_EQ(drawn.painter.texts[0].baseline.y, plain.painter.texts[0].baseline.y);

        // A larger run does not change its height, and stays centered.
        const Drawn big(Drawn::Node{"Row { Button { text: \"a<big>b</big>\"; markup: true; } }"});
        const Rect& rect = big.label().children.at(0).rect;
        CHECK_EQ(rect.h, 28);
        const Font& font = big.painter.texts.at(1).font;
        CHECK_EQ(big.painter.texts[1].baseline.y, rect.y + (28 - font.size) / 2 + big.metrics.ascent(font));

        const Drawn narrow(Drawn::Node{"Button { width: 20px; text: \"Save <b>as</b>\"; markup: true; }"});
        CHECK_EQ(narrow.shown(), Texts{"Save ", "as"});

        const Drawn underlined(Drawn::Node{"Button { text: \"Save\"; text-decoration: underline; }"});
        CHECK_EQ(underlined.painter.shapes.back().rect.w, text_line_size(underlined.label(), underlined.metrics).x);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Toggle and TreeItem: as high as their line, cut in their content")
    {
        const Drawn toggle(Drawn::Node{"Toggle { text: \"a<big>b</big>\"; markup: true; font: ui 10px; }"});
        CHECK_EQ(toggle.shown(), Texts{"a", "b"});
        CHECK_EQ(toggle.label().rect.h, 20);
        const Drawn cut(Drawn::Node{"Toggle { width: 60px; text: \"a <b>text too long</b>\"; markup: true; }"});
        CHECK(cut.shown().back().ends_with("…"));

        const Drawn tree(Drawn::Node{"Tree { TreeItem { text: \"a<big>b</big>\"; markup: true; } }"});
        CHECK_EQ(tree.shown(), Texts{"a", "b"});
        CHECK_EQ(tree.label().children.at(0).rect.h, 20 + 2 * 2);   // padding of the item
        const Drawn cut_tree(Drawn::Node{"Tree { width: 60px; TreeItem { text: \"a <key>text too long</key>\"; markup: true; } }"});
        CHECK(cut_tree.shown().back().ends_with("…"));
        for (const auto& shape : cut_tree.painter.shapes) {
            CHECK_LE(shape.rect.right(), 60);
        }
    }

    // ----------------------------------------------------------------------
    // Texts drawn once the pointer has stayed over the node: its own, then those of its tooltip.
    // ----------------------------------------------------------------------
    struct TooltipDrawn
    {
        explicit TooltipDrawn(const std::string& node)
        {
            const Host host = make_host();
            const auto loaded = load(kStyles + "Column #main { " + node + " }", host);
            REQUIRE_MESSAGE(loaded.ok, loaded.errors());
            const Rect area{0, 0, 400, 100};
            Widget root = laid_out(loaded, host, "main", area, log);

            Interaction interaction;
            const FontMetrics metrics{host.assets.fonts};
            std::vector<QueuedEvent> events;
            for (const double time : {0.0, 1.0}) {
                Input input;
                input.pointer = {
                    .x = 5,
                    .y = 5,
                };
                input.hovered = true;
                input.time = time;
                interaction.update(root, input, metrics, events);
            }
            REQUIRE(interaction.tooltip());
            apply_states(root, interaction.hovered_chain(), interaction.pressed());

            const Widget style = build_tooltip_style(loaded.program, nlohmann::json::object(), log);
            const DrawOptions options;
            std::vector<LayoutBox> boxes;
            layout_and_draw(root, area, FrameContext{host.assets, options, log, &interaction, &style}, painter, boxes);
        }

        [[nodiscard]] Texts shown() const
        {
            Texts texts;
            for (const auto& text : painter.texts) {
                texts.push_back(text.text);
            }

            return texts;
        }

        RuntimeLog log;
        RecordingPainter painter;
    };

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: the tags of the chosen item, size of the largest item whatever the choice")
    {
        const std::string items = "Combo { items: \"a <big>b</big>\" \"R&amp;B <red>c</red>\" \"plain\"; font: ui 10px; ";
        const auto combo = [&](const std::string& properties) { return Drawn(Drawn::Node{"Row { " + items + properties + " } }"}); };
        const Drawn first = combo("markup: true; height: auto; padding: 0;");
        const Drawn second = combo("markup: true; height: auto; padding: 0; value: 1;");
        const Drawn last = combo("markup: true; value: 2;");
        CHECK_EQ(first.shown(), Texts{"a ", "b"});
        CHECK_EQ(second.shown(), Texts{"R&B ", "c"});
        CHECK_EQ(second.painter.texts[1].color, kRed);
        CHECK_EQ(last.shown(), Texts{"plain"});
        CHECK(first.warnings.empty());

        // As high as the highest item, unless the height is that of the type.
        const auto rect = [](const Drawn& drawn) { return drawn.label().children.at(0).rect; };
        CHECK_EQ(rect(first).h, 20);
        CHECK_EQ(rect(first), rect(second));
        CHECK_EQ(rect(last).h, 22);

        // An item without tags keeps nothing; without markup, the tags are shown.
        CHECK_EQ(first.label().children.at(0).markups.size(), 2);
        CHECK_EQ(combo("").shown(), Texts{"a <big>b</big>"});

        // Too long: cut before the chevron, in the run.
        CHECK(combo("markup: true; width: 40px; value: 1;").shown().back().ends_with("…"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: items of the data, unknown tag, tags of its tooltip not mixed with those of the items")
    {
        const Drawn unknown(Drawn::Node{"Combo { items: \"<nope>a</nope>\" \"b\"; markup: true; }"});
        CHECK_EQ(unknown.shown(), Texts{"<nope>a</nope>"});
        CHECK_FALSE(unknown.warnings.empty());

        // The markup is also that of the tooltip.
        const TooltipDrawn drawn("Combo { items: \"<b>a</b>\" \"b\"; tooltip: \"<red>c</red>\"; markup: true; }");
        CHECK_EQ(drawn.shown(), Texts{"a", "c"});
        CHECK_EQ(drawn.painter.texts[1].color, kRed);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: the open list shows the tags of each item, centered in its row")
    {
        const Host host = make_host();
        const auto loaded = load(kStyles + "Column #main { Combo { items: $items; markup: true; } }", host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        const Rect area{0, 0, 400, 300};
        const nlohmann::json data = {{"items", {"<key>a</key> 1", "<red>b</red> 2", 3}}};
        Widget root = build_tree(loaded.program, loaded.program.nodes.at("main"), data, log);
        link_parents(root);
        const DrawOptions options;
        std::vector<LayoutBox> boxes;
        RecordingPainter closed;
        layout_and_draw(root, area, FrameContext{host.assets, options, log}, closed, boxes);

        // Click on the field: its list opens on the release.
        Interaction interaction;
        const FontMetrics metrics{host.assets.fonts};
        std::vector<QueuedEvent> events;
        for (const bool is_down : {false, true, false}) {
            Input input;
            input.pointer = {
                .x = 5,
                .y = 5,
            };
            input.hovered = true;
            input.down[Input::Left] = is_down;
            interaction.update(root, input, metrics, events);
        }
        REQUIRE_FALSE(interaction.combo().empty());

        // The field, then a row per item, each one with its runs.
        RecordingPainter painter;
        layout_and_draw(root, area, FrameContext{host.assets, options, log, &interaction}, painter, boxes);
        Texts shown;
        for (const auto& text : painter.texts) {
            shown.push_back(text.text);
        }
        CHECK_EQ(shown, Texts{"a", " 1", "a", " 1", "b", " 2", "3"});
        CHECK_EQ(painter.texts.at(4).color, kRed);
        const float row_height = root.children.at(0).rect.h;
        CHECK_EQ(painter.texts[4].baseline.y, painter.texts[2].baseline.y + row_height);
        CHECK_EQ(painter.texts[6].baseline.y, painter.texts[4].baseline.y + row_height);
        CHECK(log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("MenuItem and Menu: the runs count in the width of the menu, and are drawn in the open menu")
    {
        const Host host = make_host();
        const auto loaded = load(kStyles + R"(
Column #main {
    Label {
        text: "target";
        ContextMenu {
            open: true;
            MenuItem { text: "Open <key>O</key>"; markup: true; on click: play(); }
            Menu { text: "<red>More</red>"; markup: true; MenuItem { text: "A"; on click: play(); } }
            MenuItem { text: "a<big>b</big>"; markup: true; height: auto; padding: 0; on click: play(); }
            MenuItem { text: "Old"; text-decoration: line-through; on click: play(); }
        }
    }
}
)",
                                 host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        const Rect area{0, 0, 400, 300};
        Widget root = laid_out(loaded, host, "main", area, log);
        const FontMetrics metrics{host.assets.fonts};

        // Heights of the rows: that of the type, except for `auto`; width of the widest one.
        const Widget* menu = context_menu_of(root.children.at(0));
        REQUIRE(menu);
        const std::vector<const Widget*> rows = menu_rows(*menu);
        CHECK_EQ(menu_row_height(*rows.at(0), metrics), 24);
        CHECK_EQ(menu_row_height(*rows.at(2), metrics), rows[2]->box.font.size * 2);
        const MenuPanel panel = size_menu_panel(*menu, menu->box, area, metrics);
        CHECK_GE(panel.rect.w, text_line_size(*rows[0], metrics).x);

        // Open menu, copied by the Interaction, then drawn.
        Interaction interaction;
        std::vector<QueuedEvent> events;
        interaction.update(root, Input{}, metrics, events);
        interaction.update(root, Input{}, metrics, events);
        REQUIRE(interaction.menu());
        const DrawOptions options;
        RecordingPainter painter;
        std::vector<LayoutBox> boxes;
        layout_and_draw(root, area, FrameContext{host.assets, options, log, &interaction}, painter, boxes);
        const auto drawn = [&](const std::string& text) {
            const auto it = std::ranges::find(painter.texts, text, &RecordingPainter::Text::text);
            REQUIRE(it != painter.texts.end());
            return *it;
        };
        CHECK_EQ(drawn("Open ").baseline.y, drawn("O").baseline.y);
        CHECK_EQ(drawn("More").color, kRed);
        CHECK_EQ(drawn("b").font.size, drawn("a").font.size * 2);
        CHECK(std::ranges::any_of(painter.shapes, [](const auto& shape) { return shape.fill == kKeyBackground; }));
        CHECK(log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("tooltip: its tags are read with the markup of the node")
    {
        const TooltipDrawn plain("Row { height: 20px; tooltip: \"a <red>b</red>\"; }");
        CHECK_EQ(plain.shown(), Texts{"a <red>b</red>"});

        // A node without a text, a run over two lines, the size and the color of the tooltip around.
        TooltipDrawn drawn("Row { height: 20px; font-size: 30px; tooltip: \"a <red>b\\nc</red> <big>d</big>\"; markup: true; }");
        CHECK_EQ(drawn.shown(), Texts{"a ", "b", "c", " ", "d"});
        const auto& texts = drawn.painter.texts;
        CHECK_EQ(texts[1].color, kRed);
        CHECK_NE(texts[0].color, kRed);
        CHECK_GT(texts[2].baseline.y, texts[1].baseline.y);
        CHECK_LT(texts[0].font.size, 30);
        CHECK_EQ(texts[4].font.size, texts[0].font.size * 2);
        CHECK(drawn.log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("tooltip: beside the text of the node, in a state block, unknown tag")
    {
        const TooltipDrawn both("Label { text: \"<b>x</b>\"; tooltip: \"<red>y</red>\"; markup: true; }");
        CHECK_EQ(both.shown(), Texts{"x", "y"});
        CHECK_EQ(both.painter.texts[1].color, kRed);

        const TooltipDrawn hovered("Row { height: 20px; tooltip: \"a\"; markup: true; :hover { tooltip: \"<red>b</red>\"; } }");
        CHECK_EQ(hovered.shown(), Texts{"b"});

        TooltipDrawn unknown("Row { height: 20px; tooltip: \"<nope>b</nope>\"; markup: true; }");
        CHECK_EQ(unknown.shown(), Texts{"<nope>b</nope>"});
        CHECK_FALSE(unknown.log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("states: the runs follow the color and the text of the node")
    {
        const Host host = make_host();
        const auto loaded = load(kStyles + "Column #main { Label #a { text: \"<u>a</u>\"; markup: true;"
                                           ":hover { color: #ff0000; text: \"<big>b</big>\"; } } }",
                                 host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        Widget root = build_tree(loaded.program, loaded.program.nodes.at("main"), nlohmann::json::object(), log);
        link_parents(root);
        const std::vector<std::string> hovered = {"main/a"};
        REQUIRE(apply_states(root, hovered, "", ""));

        const DrawOptions options;
        const FrameContext frame{host.assets, options, log};
        RecordingPainter painter;
        std::vector<LayoutBox> boxes;
        layout_and_draw(root, {0, 0, 400, 100}, frame, painter, boxes);
        REQUIRE_EQ(painter.texts.size(), 1);
        CHECK_EQ(painter.texts[0].text, "b");
        CHECK_EQ(painter.texts[0].color, kRed);
        CHECK_EQ(painter.texts[0].font.size, root.children[0].box.font.size * 2);
        CHECK(log.take().empty());
    }
}
