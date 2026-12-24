// Errors only known when drawing: one test per case, with what is drawn and the warnings.
//
// A wrong value is replaced, with a warning given to the LogReporter: no error is silent.
#include "recording_log.hpp"

#include <sle/internal/interaction.hpp>

#include <sle/engine.hpp>
#include <sle/painter.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace sle;

namespace {

using Messages = std::vector<std::string>;

// --------------------------------------------------------------------------
// Painter that keeps the texts, their fonts and their colors.
// --------------------------------------------------------------------------
class TextPainter final : public Painter
{
  public:
    Messages texts;
    std::vector<Font> fonts;
    std::vector<Color> colors;

    void rect(const Rect&, const Fill&, const Stroke&, const Corners&) override {}
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke&) override {}
    void text(Vec2, const Font& font, const Color color, const std::string_view text) override
    {
        texts.emplace_back(text);
        fonts.push_back(font);
        colors.push_back(color);
    }
    void image(const ImageFile&, const ImageFill&) override {}
    void push_clip(const Rect&) override {}
    void pop_clip() override {}
};

// --------------------------------------------------------------------------
// What a layout gives once drawn: its texts, its rectangles, its warnings.
// --------------------------------------------------------------------------
struct Drawing
{
    Messages texts;
    std::vector<Font> fonts;     // of each text
    std::vector<Color> colors;   // of each text
    std::vector<LayoutBox> boxes;
    Messages warnings;

    [[nodiscard]] Rect rect(const std::string& path) const
    {
        const auto box = std::ranges::find(boxes, path, &LayoutBox::path);
        REQUIRE_MESSAGE(box != boxes.end(), path);

        return box->rect;
    }
};

// --------------------------------------------------------------------------
// Node #main of `source` drawn in 400 x 300 with `data`. The data is not given to the loading: no strict mode, the
// errors that it causes are those of the draw.
// --------------------------------------------------------------------------
Drawing draw(const std::string& source, const nlohmann::json& data = nlohmann::json::object())
{
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    const std::string fonts = SIMPLE_LAYOUT_FONT_DIR;
    REQUIRE(engine.load_font_file(fonts + "/Inter-Regular.ttf", {.family = "ui"}));
    const bool loaded = engine.load_text(source, "t.layout");
    CHECK_EQ(log->take_text(), "");
    REQUIRE(loaded);

    TextPainter painter;
    engine.draw("main", {0, 0, 400, 300}, data, painter);

    Drawing drawing;
    drawing.texts = painter.texts;
    drawing.fonts = painter.fonts;
    drawing.colors = painter.colors;
    drawing.boxes.assign(engine.boxes().begin(), engine.boxes().end());
    for (const Diagnostic& diagnostic : log->take()) {
        CHECK_EQ(diagnostic.severity, Diagnostic::Severity::Warning);
        drawing.warnings.push_back(diagnostic.message);
    }

    return drawing;
}

// --------------------------------------------------------------------------
// Two boxes of 10 x 10 in a Row of 400 x 300 with the property `written`.
// --------------------------------------------------------------------------
Drawing draw_row(const std::string& written, const nlohmann::json& data = nlohmann::json::object())
{
    return draw("Row #main { " + written + " Row #a { width: 10px; height: 10px; } Row #b { width: 10px; height: 10px; } }", data);
}

// --------------------------------------------------------------------------
// Label with the text `text`, an expression.
// --------------------------------------------------------------------------
Drawing draw_text(const std::string& text, const nlohmann::json& data = nlohmann::json::object())
{
    return draw("Column #main { Label { text: " + text + "; } }", data);
}

// --------------------------------------------------------------------------
// Warnings of the call of `action` with `argument`: "pick" takes an integer, "late" has no lambda.
// --------------------------------------------------------------------------
Messages call_warnings(const std::string& action, const std::vector<nlohmann::json>& arguments)
{
    Actions actions;
    actions["pick"] = make_action([](int) { FAIL_CHECK("action called"); });
    actions["late"] = ActionSpec{.params = {}, .invoke = {}};

    const std::vector<QueuedEvent> events = {{
        .path = "main/button0",
        .event = "click",
        .action = action,
        .args = arguments,
        .source = "t.layout:1:1",
    }};
    RuntimeLog log;
    CHECK_EQ(dispatch_events(events, actions, log), 0);

    Messages messages;
    for (const auto& diagnostic : log.take()) {
        messages.push_back(diagnostic.message);
    }

    return messages;
}

}   // namespace

// ==========================================================================
TEST_SUITE("drawing errors: types and keywords")
{
    // ----------------------------------------------------------------------
    TEST_CASE("gap: a string is 0")
    {
        const Drawing drawing = draw_row("gap: $word;", {{"word", "abc"}});
        CHECK_EQ(drawing.rect("main/b").x, 10);   // against `a`
        CHECK_EQ(drawing.warnings, Messages{"gap: length expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("padding: a string is 0")
    {
        const Drawing drawing = draw_row("padding: $word;", {{"word", "abc"}});
        CHECK_EQ(drawing.rect("main/a").x, 0);
        CHECK_EQ(drawing.warnings, Messages{"padding: length expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("width: a string is the automatic size")
    {
        const Drawing drawing = draw("Row #main { Row #a { width: $word; Row { width: 25px; } } }", {{"word", "abc"}});
        CHECK_EQ(drawing.rect("main/a").w, 25);   // that of the content
        CHECK_EQ(drawing.warnings, Messages{"width: length expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("border: a string is no border")
    {
        const Drawing drawing = draw_row("border: $word;", {{"word", "abc"}});
        CHECK_EQ(drawing.warnings, Messages{"border: length expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("font-size: a string is the inherited size")
    {
        const Drawing drawing = draw("Column #main { font-size: 20px; Label { text: \"x\"; font-size: $word; } }", {{"word", "abc"}});
        REQUIRE_EQ(drawing.fonts.size(), 1);
        CHECK_EQ(drawing.fonts[0].size, 20);
        CHECK_EQ(drawing.warnings, Messages{"font-size: length expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("font-weight: an unknown keyword is regular")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; font-weight: $word; } }", {{"word", "heavy"}});
        CHECK_EQ(drawing.texts, Messages{"x"});
        CHECK_EQ(drawing.warnings, Messages{"font-weight: invalid value (expected: regular, bold), not 'heavy'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text-align: an unknown keyword is left")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; text-align: $word; } }", {{"word", "middle"}});
        CHECK_EQ(drawing.texts, Messages{"x"});
        CHECK_EQ(drawing.warnings, Messages{"text-align: invalid value (expected: left, center, right), not 'middle'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("align: an unknown keyword is stretch")
    {
        const Drawing drawing = draw("Row #main { align: $word; Row #a { width: 10px; } }", {{"word", "middle"}});
        CHECK_EQ(drawing.rect("main/a").h, 300);
        CHECK_EQ(drawing.warnings, Messages{"align: invalid value (expected: start, center, end, stretch), not 'middle'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("wrong value written in the layout: error on loading, also between quotes")
    {
        const auto load_error = [](const std::string& written) {
            const auto log = std::make_shared<test::RecordingLog>();
            Engine engine({}, log);
            CHECK_FALSE(engine.load_text("Row #main { " + written + " }", "t.layout"));
            const std::vector<Diagnostic> diagnostics = log->take();
            REQUIRE_EQ(diagnostics.size(), 1);
            return diagnostics[0].message;
        };
        CHECK_EQ(load_error("align: \"middle\";"), "align: invalid value (expected: start, center, end, stretch), not 'middle'");
        CHECK_EQ(load_error("gap: \"wide\";"), "gap: length expected, not 'wide'");
        CHECK_EQ(load_error("padding: wide;"), "padding: length expected, not symbol 'wide'");
        CHECK_EQ(load_error("flex: 1 true 0;"), "flex: number expected, not boolean");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("justify: a number is start")
    {
        const Drawing drawing = draw_row("justify: $number;", {{"number", 12}});
        CHECK_EQ(drawing.rect("main/a").x, 0);
        CHECK_EQ(drawing.warnings, Messages{"justify: invalid value (expected: start, center, end, space-between), not number"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Slider: a string as the value is not shown")
    {
        const Drawing drawing = draw("Column #main { Slider { value: $word; } }", {{"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{});
        CHECK_EQ(drawing.warnings, Messages{"value: number expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Toggle: a string as the value")
    {
        const Drawing drawing = draw("Column #main { Toggle { text: \"x\"; value: $word; } }", {{"word", "abc"}});
        CHECK_EQ(drawing.warnings, Messages{"value: boolean expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: a string as the value shows the first item")
    {
        const Drawing drawing =
            draw("Column #main { Combo { items: $items; value: $word; } }", {{"items", {"one", "two"}}, {"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{"one"});
        CHECK_EQ(drawing.warnings, Messages{"value: number expected, not 'abc'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: a value past the last item shows the last item")
    {
        const Drawing drawing = draw("Column #main { Combo { items: $items; value: 9; } }", {{"items", {"one", "two"}}});
        CHECK_EQ(drawing.texts, Messages{"two"});
        CHECK_EQ(drawing.warnings, Messages{"value: no item at index 9 (2 in all), the nearest one is shown"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: a string as the items is an empty list")
    {
        const Drawing drawing = draw("Column #main { Combo { items: $word; value: 0; } }", {{"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{});
        CHECK_EQ(drawing.warnings, Messages{"items: array expected, not string"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text: an object or an array is an empty text")
    {
        const Drawing object = draw_text("$value", {{"value", {{"a", 1}}}});
        CHECK_EQ(object.texts, Messages{});
        CHECK_EQ(object.warnings, Messages{"text: text expected, not object"});

        const Drawing array = draw_text("\"list: {$value}\"", {{"value", {1, 2}}});
        CHECK_EQ(array.texts, Messages{"list: "});
        CHECK_EQ(array.warnings, Messages{"text expected in a string, not array"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("negation: the opposite of a string is 0")
    {
        const Drawing drawing = draw_text("\"{-$word}\"", {{"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{"0"});
        CHECK_EQ(drawing.warnings, Messages{"operation - on string"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("index: a decimal number gives no element")
    {
        const Drawing drawing = draw_text("$items[$rank]", {{"items", {"one", "two"}}, {"rank", 1.7}});
        CHECK_EQ(drawing.texts, Messages{});
        CHECK_EQ(drawing.warnings, Messages{"whole number expected as an index, not 1.7"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("rgb(): a string is 0")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; color: rgb($word, 255, 0); } }", {{"word", "abc"}});
        REQUIRE_EQ(drawing.colors.size(), 1);
        CHECK_EQ(drawing.colors[0], Color::rgb(0x00ff00));
        CHECK_EQ(drawing.warnings, Messages{"rgb(): number expected, not string"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("null is accepted everywhere, without a warning")
    {
        const Drawing row = draw_row("gap: $none; padding: $none; align: $none;", {{"none", nullptr}});
        CHECK_EQ(row.warnings, Messages{});

        const Drawing controls = draw("Column #main { Label { text: $none; } Slider { value: $none; } Toggle { value: $none; }"
                                      " Combo { items: $none; value: $none; } }",
                                      {{"none", nullptr}});
        CHECK_EQ(controls.warnings, Messages{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("visible and enabled take any value, like if")
    {
        const Drawing drawing = draw_row("visible: $word; enabled: $word;", {{"word", "abc"}});
        CHECK_EQ(drawing.warnings, Messages{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: an array of objects")
    {
        const Drawing drawing = draw("Column #main { Combo { items: $items; } }", {{"items", {{{"name", "one"}}}}});
        CHECK_EQ(drawing.warnings, Messages{"items: array of texts expected, not of objects"});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: correct values")
{
    // ----------------------------------------------------------------------
    TEST_CASE("??: no warning for a missing index or a missing field on its left")
    {
        const Drawing index = draw_text("\"{$items[5] ?? 3}\"", {{"items", {1, 2}}});
        CHECK_EQ(index.texts, Messages{"3"});
        CHECK_EQ(index.warnings, Messages{});

        const Drawing field = draw_text("\"{$song.title ?? 3}\"", {{"song", {{"tempo", 90}}}});
        CHECK_EQ(field.texts, Messages{"3"});
        CHECK_EQ(field.warnings, Messages{});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: data")
{
    // ----------------------------------------------------------------------
    TEST_CASE("variable not found: empty text")
    {
        const Drawing drawing = draw_text("\"<{$tempo}>\"");
        CHECK_EQ(drawing.texts, Messages{"<>"});
        CHECK_EQ(drawing.warnings, Messages{"variable not found: $tempo"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("missing field: empty text")
    {
        const Drawing drawing = draw_text("\"<{$song.title}>\"", {{"song", {{"tempo", 90}}}});
        CHECK_EQ(drawing.texts, Messages{"<>"});
        CHECK_EQ(drawing.warnings, Messages{"missing field: .title"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("missing index: empty text")
    {
        const Drawing drawing = draw_text("\"<{$items[5]}>\"", {{"items", {1, 2}}});
        CHECK_EQ(drawing.texts, Messages{"<>"});
        CHECK_EQ(drawing.warnings, Messages{"missing index: [5]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("for over something other than an array: no iteration")
    {
        const Drawing drawing = draw("Column #main { for $item in $word { Label { text: \"x\"; } } }", {{"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{});
        CHECK_EQ(drawing.warnings, Messages{"for: string is not an array"});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: computations")
{
    // ----------------------------------------------------------------------
    TEST_CASE("operation on a string: 0")
    {
        const Drawing drawing = draw_text("\"{($word + 1)}\"", {{"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{"0"});
        CHECK_EQ(drawing.warnings, Messages{"operation + between string and number"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("operation between incompatible units: 0")
    {
        const Drawing drawing = draw_row("gap: ($number + 4px);", {{"number", 12}});
        CHECK_EQ(drawing.rect("main/b").x, 10);
        CHECK_EQ(drawing.warnings, Messages{"incompatible units: unitless + px"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("comparison between a string and a number: false")
    {
        const Drawing drawing =
            draw("Column #main { if $word > 3 { Label { text: \"yes\"; } } else { Label { text: \"no\"; } } }", {{"word", "abc"}});
        CHECK_EQ(drawing.texts, Messages{"no"});
        CHECK_EQ(drawing.warnings, Messages{"comparison > between string and number"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("division by zero: 0")
    {
        const Drawing drawing = draw_text("\"{(10 / $count)}\"", {{"count", 0}});
        CHECK_EQ(drawing.texts, Messages{"0"});
        CHECK_EQ(drawing.warnings, Messages{"division by zero"});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: values of the properties")
{
    // ----------------------------------------------------------------------
    TEST_CASE("length without a unit: property ignored")
    {
        const Drawing drawing = draw_row("gap: $number;", {{"number", 12}});
        CHECK_EQ(drawing.rect("main/b").x, 10);
        CHECK_EQ(drawing.warnings, Messages{"gap: unitless length (write for example 8px or 1dpx)"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("font-size of zero: inherited size")
    {
        const Drawing drawing =
            draw("Column #main { font-size: 20px; Label { text: \"x\"; font-size: ($number * 1px); } }", {{"number", 0}});
        REQUIRE_EQ(drawing.fonts.size(), 1);
        CHECK_EQ(drawing.fonts[0].size, 20);
        CHECK_EQ(drawing.warnings, Messages{"invalid font size: 0"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("invalid color: black")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; color: $word; } }", {{"word", "abc"}});
        REQUIRE_EQ(drawing.colors.size(), 1);
        CHECK_EQ(drawing.colors[0], Color{});
        CHECK_EQ(drawing.warnings, Messages{"invalid color: abc"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("rgb() out of range: clamped")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; color: rgb($red, 0, 0); } }", {{"red", 300}});
        REQUIRE_EQ(drawing.colors.size(), 1);
        CHECK_EQ(drawing.colors[0], Color::rgb(0xff0000));
        CHECK_EQ(drawing.warnings, Messages{"rgb(): value out of range, clamped"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("color function: invalid color, wrong amount")
    {
        const std::string label = "Column #main { Label { text: \"x\"; color: ";
        CHECK_EQ(draw(label + "lighten($word, 10%); } }", {{"word", "abc"}}).warnings, Messages{"lighten(): invalid color: abc"});
        CHECK_EQ(draw(label + "lighten(primary, $word); } }", {{"word", "abc"}}).warnings,
                 Messages{"lighten(): amount in % expected: abc"});
        CHECK_EQ(draw(label + "lighten(primary, ($number * 1%)); } }", {{"number", 200}}).warnings,
                 Messages{"lighten(): amount out of range, clamped: 200"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Slider: wrong step, wrong bounds")
    {
        CHECK_EQ(draw("Column #main { Slider { value: 5; step: $step; } }", {{"step", -1}}).warnings,
                 Messages{"step: number > 0 expected, not -1; ignored"});
        CHECK_EQ(draw("Column #main { Slider { value: 5; min: $min; max: 10; } }", {{"min", 0.5}}).warnings,
                 Messages{
                     "min: max - min (9.5) is not a multiple of step (1); ignored",
                     "max: max - min (9.5) is not a multiple of step (1); ignored",
                 });
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: fonts and images")
{
    // ----------------------------------------------------------------------
    TEST_CASE("unknown font family: default family")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; font-name: $family; } }", {{"family", "fancy"}});
        CHECK_EQ(drawing.texts, Messages{"x"});
        CHECK_EQ(drawing.warnings, Messages{"unknown font family: fancy"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("face that the family does not have: regular face")
    {
        const Drawing drawing = draw("Column #main { Label { text: \"x\"; font-weight: bold; } }");
        CHECK_EQ(drawing.texts, Messages{"x"});
        CHECK_EQ(drawing.warnings, Messages{"font family ui has no bold face: regular face used"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("unknown image: nothing drawn")
    {
        const Drawing drawing = draw("Column #main { Image { image: $cover; } }", {{"cover", "cover"}});
        CHECK_EQ(drawing.warnings, Messages{"no image loaded under the name 'cover'"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("unknown icon: nothing drawn")
    {
        const std::string icon = "Column #main { Icon { icon: $icon; } }";
        CHECK_EQ(draw(icon, {{"icon", "missing"}}).warnings, Messages{"unknown icon: missing"});
        CHECK_EQ(draw(icon, {{"icon", 12}}).warnings, Messages{"icon: name expected, not number"});
        CHECK_EQ(draw(icon, {{"icon", ""}}).warnings, Messages{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("number in place of an image: nothing drawn")
    {
        const Drawing drawing = draw("Column #main { Image { image: $number; } }", {{"number", 12}});
        CHECK_EQ(drawing.warnings, Messages{"image: image(\"file.png\"), the name of an image or null expected"});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: styles named by a variable")
{
    // ----------------------------------------------------------------------
    TEST_CASE("unknown style, value that is not a name: ignored")
    {
        CHECK_EQ(draw_row("use $look;", {{"look", "fancy"}}).warnings, Messages{"unknown style 'fancy'"});
        CHECK_EQ(draw_row("use $look;", {{"look", 12}}).warnings, Messages{"use: style name expected, not number"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("style that uses itself: ignored")
    {
        const Drawing drawing = draw("style loop { use $look; } Row #main { use $look; }", {{"look", "loop"}});
        CHECK_EQ(drawing.warnings, Messages{"circular use of styles: loop -> loop"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("property that the type does not accept: ignored")
    {
        const Drawing drawing = draw("style s { gap: 4px; } Column #main { Label { text: \"x\"; use $look; } }", {{"look", "s"}});
        CHECK_EQ(drawing.warnings, Messages{"property gap of style 's' not applicable to Label (t.layout:1:57)"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("state that the type does not have: ignored")
    {
        const Drawing drawing =
            draw("style s { :checked { color: primary; } } Column #main { Label { text: \"x\"; use $look; } }", {{"look", "s"}});
        CHECK_EQ(
            drawing.warnings,
            Messages{
                "state :checked of style 's' not allowed in Label: only in a Tab, a TreeItem, a Toggle or a MenuItem (t.layout:1:76)"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("state block in a state block, enabled in a state block: ignored")
    {
        const std::string row = " Row #main { :hover { use $look; } }";
        CHECK_EQ(draw("style s { :hover { gap: 4px; } }" + row, {{"look", "s"}}).warnings,
                 Messages{"state block of style 's' not allowed in a state block (t.layout:1:55)"});
        CHECK_EQ(draw("style s { enabled: false; }" + row, {{"look", "s"}}).warnings,
                 Messages{"enabled not allowed in a state block, of style 's' (t.layout:1:50)"});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: structure")
{
    // ----------------------------------------------------------------------
    TEST_CASE("several children where only one is expected")
    {
        const std::string children = "Label { text: \"a\"; } Label { text: \"b\"; }";
        CHECK_EQ(draw("Row #main { Dialog { " + children + " } }").warnings, Messages{"Dialog: only one child expected"});
        CHECK_EQ(draw("Row #main { Overlay { " + children + " } }").warnings, Messages{"Overlay: only one child expected"});
        CHECK_EQ(draw("Tabs #main { Tab { title: \"t\"; " + children + " } }").warnings, Messages{"Tab: only one child expected"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("two ContextMenu in the same node: the first one is used")
    {
        const std::string menu = "if $yes { ContextMenu { MenuItem { text: \"x\"; } } } ";
        const Drawing drawing = draw("Row #main { " + menu + menu + "}", {{"yes", true}});
        CHECK_EQ(drawing.warnings, Messages{"two ContextMenu in the same node: the first one is used"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Splitter without two neighbors")
    {
        CHECK_EQ(draw("Row #main { Splitter { } }").warnings, Messages{"Splitter: expected between two children of a Row or Column"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("component that contains itself without an end: not drawn past the limit")
    {
        const Drawing drawing = draw("component Loop() { Column { Loop { } } } Column #main { Loop { } }");
        CHECK_EQ(drawing.warnings, Messages{"Loop not drawn: more than 100 component instances nested"});
    }
}

// ==========================================================================
TEST_SUITE("drawing errors: actions")
{
    // ----------------------------------------------------------------------
    TEST_CASE("call ignored: action unknown, without a lambda, wrong number of arguments, wrong type")
    {
        CHECK_EQ(call_warnings("unknown", {}), Messages{"action unknown: not registered, call ignored"});
        CHECK_EQ(call_warnings("late", {}), Messages{"action late: declared without a lambda, call ignored"});
        CHECK_EQ(call_warnings("pick", {}), Messages{"action pick: 1 argument(s) expected, 0 given"});
        CHECK_EQ(call_warnings("pick", {"abc"}), Messages{"action pick: argument 1: expected integer, given string; call ignored"});
    }
}
