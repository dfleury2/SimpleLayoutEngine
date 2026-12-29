// Unit tests of internal/builtin_types.hpp: builtin types that measure and draw themselves, with their look, and
// react to the pointer.
#include "image_file.hpp"

#include <sle/internal/assets.hpp>
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>

#include <doctest/doctest.h>

#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Filled rectangles drawn.
// --------------------------------------------------------------------------
class RecordingPainter final : public Painter
{
  public:
    void rect(const Rect& r, const Fill& fill, const Stroke&, const Corners&) override { rects.emplace_back(r, fill.color); }
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke& stroke) override { path_strokes.push_back(stroke); }
    void text(Vec2, const Font&, Color, std::string_view) override {}
    void image(const ImageFile& image, const ImageFill& fill) override { images.emplace_back(image.name(), fill); }
    void push_clip(const Rect&) override {}
    void pop_clip() override {}

    std::vector<std::pair<Rect, Color>> rects;
    std::vector<Stroke> path_strokes;
    std::vector<std::pair<std::string, ImageFill>> images;
};

// --------------------------------------------------------------------------
// Colors of a small theme: `border` and `amber`, the other names invalid (transparent).
// --------------------------------------------------------------------------
class Context final : public DrawContext
{
  public:
    Painter& painter() override { return recorder; }
    [[nodiscard]] Color color(const Widget&, const Value& value) const override
    {
        if (const auto* c = value.get<Color>()) {
            return *c;
        }
        return value.text() == "border" ? kBorder : value.text() == "amber" ? kAmber : Color{0, 0, 0, 0};
    }
    [[nodiscard]] Color named(const EngineColor color) const override { return ThemeOptions{}.get(color); }
    [[nodiscard]] const DrawOptions& options() const override { return draw_options; }
    void text(const Font& font, const std::string& s, const Rect&, Color color, Box::TextAlign, bool ellipsis) override
    {
        texts.push_back({s, color, ellipsis, font.letter_spacing});
    }
    void icon(const std::string& name, const Rect& r, Color color, float stroke) override { icons.push_back({name, r, color, stroke}); }
    [[nodiscard]] bool hovered(const Widget& w) const override { return w.path == hovered_path; }
    [[nodiscard]] bool has_icon(const std::string& name) const override { return name != "close"; }
    void background(const Widget&, const Color color) override { backgrounds.push_back(color); }
    void background_images(const Widget&) override { ++background_image_calls; }
    void border(const Widget&) override { ++borders; }
    void border(const Widget&, const Color color) override { border_colors.push_back(color); }
    void warn(const Widget&, const std::string& message) const override { warnings.push_back(message); }
    [[nodiscard]] ImagePtr image(const Widget&, const Value& value) const override
    {
        return value.is<ImagePtr>() ? *value.get<ImagePtr>() : theme.find_image(value.text());
    }
    [[nodiscard]] const FontMetrics& metrics() const override { return font_metrics; }
    [[nodiscard]] bool interactive() const override { return false; }
    [[nodiscard]] const Interaction& interaction() const override { throw std::logic_error("static output"); }
    void scroll_bars(const Widget&, const ScrollLayout&) override {}

    struct Text
    {
        std::string text;
        Color color;
        bool ellipsis;
        float letter_spacing;
    };
    struct Icon
    {
        std::string name;
        Rect rect;
        Color color;
        float stroke;
    };

    static constexpr Color kBorder = Color::rgb(0x3F3F48);
    static constexpr Color kAmber = Color::rgb(0xF2A541);
    RecordingPainter recorder;
    DrawOptions draw_options;
    Assets theme;
    FontMetrics font_metrics{theme.fonts};
    std::string hovered_path = "-";
    std::vector<Text> texts;
    std::vector<Icon> icons;
    std::vector<Color> backgrounds;
    int background_image_calls = 0;
    int borders = 0;
    std::vector<Color> border_colors;
    mutable std::vector<std::string> warnings;
};

// --------------------------------------------------------------------------
Widget node(const std::string& type, const std::vector<std::pair<std::string, Value>>& props = {}, std::vector<Widget> children = {})
{
    Widget w;
    w.type = type;
    for (const auto& [name, value] : props) {
        w.props[name] = value;
    }
    w.children = std::move(children);
    return w;
}

// --------------------------------------------------------------------------
// Pointer services that record what the types ask for.
// --------------------------------------------------------------------------
class Pointer final : public PointerContext
{
  public:
    [[nodiscard]] const Input& input() const override { return in; }
    void emit(const Widget&, const std::string& event, const nlohmann::json& value) override { events.emplace_back(event, value); }
    void capture(const Widget& w, const bool hovered) override
    {
        captured = w.path;
        capture_hovered = hovered;
        captured_state = nullptr;
    }
    [[nodiscard]] nlohmann::json& state() override { return captured_state; }
    [[nodiscard]] const Widget* find(const std::string& path) const override { return path == target_path ? target : nullptr; }
    void open_list(const Widget& combo) override { opened = combo.path; }
    void focus(const Widget& edit) override { focused = edit.path; }
    void choose_tab(const Widget& tab) override { chosen = tab.path; }
    void toggle_item(const Widget& item) override { toggled.push_back(item.path); }
    void resize(const Widget& w, Axis, const float size) override { resized.emplace_back(w.path, size); }

    Input in;
    std::vector<std::pair<std::string, nlohmann::json>> events;
    std::string captured, opened, focused, chosen;
    std::vector<std::string> toggled;
    bool capture_hovered = false;
    nlohmann::json captured_state;
    std::string target_path;
    const Widget* target = nullptr;
    std::vector<std::pair<std::string, float>> resized;
};

// --------------------------------------------------------------------------
// Font `ui` of 14px added to the theme of `context`.
// --------------------------------------------------------------------------
Font ui_font(Context& context)
{
    (void)context.theme.load_font(FontFile::load(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf"), {.family = "ui"});
    return context.font_metrics.font("ui", 14);
}

}   // namespace

TEST_SUITE("builtin_types")
{
    // ----------------------------------------------------------------------
    TEST_CASE("builtin_type: the types that draw themselves, the others are descriptions")
    {
        CHECK(dynamic_cast<const SeparatorType*>(&builtin_type("Separator")));
        CHECK(dynamic_cast<const LabelType*>(&builtin_type("Label")));
        CHECK(dynamic_cast<const IconType*>(&builtin_type("Icon")));
        CHECK(dynamic_cast<const ImageType*>(&builtin_type("Image")));
        CHECK(dynamic_cast<const SplitterType*>(&builtin_type("Splitter")));
        CHECK(dynamic_cast<const ToggleType*>(&builtin_type("Toggle")));
        CHECK(dynamic_cast<const SliderType*>(&builtin_type("Slider")));
        CHECK(dynamic_cast<const ComboType*>(&builtin_type("Combo")));
        CHECK(dynamic_cast<const TextEditType*>(&builtin_type("TextEdit")));
        CHECK(dynamic_cast<const ButtonType*>(&builtin_type("Button")));
        CHECK(dynamic_cast<const DialogType*>(&builtin_type("Dialog")));
        CHECK_EQ(typeid(builtin_type("Row")), typeid(WidgetType));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Separator: border color unless written, whatever the color of its parent")
    {
        Widget root = node("Column", {{Property::color, Value::Symbol("amber")}},
                           {node("Separator"), node("Separator", {{Property::color, Value::Symbol("amber")}})});
        link_parents(root);
        root.children[0].rect = {0, 10, 100, 1};
        const auto& separator = dynamic_cast<const SeparatorType&>(root.children[0].widget_type());
        Context context;
        CHECK_EQ(separator.look(root.children[0], context).color, Context::kBorder);
        CHECK_EQ(separator.look(root.children[1], context).color, Context::kAmber);

        separator.draw(root.children[0], context);
        REQUIRE_EQ(context.recorder.rects.size(), 1);
        const Rect& r = context.recorder.rects[0].first;
        CHECK_EQ(r.y, 10);
        CHECK_EQ(r.w, 100);
        CHECK_EQ(r.h, 1);
        CHECK_EQ(context.recorder.rects[0].second, Context::kBorder);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("link_parents: each node linked to its builtin type")
    {
        Widget root = node("Column", {}, {node("Separator")});
        link_parents(root);
        CHECK_EQ(&root.widget_type(), &builtin_type("Column"));
        CHECK_EQ(&root.children[0].widget_type(), &builtin_type("Separator"));

        const Widget alone = node("Label");   // not linked: found by its name
        CHECK_EQ(&alone.widget_type(), &builtin_type("Label"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Label: text, inherited color with the opacity, overflow")
    {
        Widget root = node("Column", {},
                           {node("Label", {{Property::text, Value::String("Hello")}, {Property::opacity, Value::Number(0.5)}}),
                            node("Label", {{Property::overflow, Value::Symbol("clip")}})});
        link_parents(root);
        root.children[0].box.color = Colors::White;
        const auto& label = dynamic_cast<const LabelType&>(builtin_type("Label"));
        const LabelLook l = label.look(root.children[0]);
        CHECK_EQ(l.text, "Hello");
        CHECK_EQ(l.color, Colors::White.with_opacity(0.5f));
        CHECK(l.ellipsis);
        CHECK_EQ(label.look(root.children[1]).text, "");
        CHECK_FALSE(label.look(root.children[1]).ellipsis);

        Context context;
        label.draw(root.children[0], context);
        REQUIRE_EQ(context.texts.size(), 1);
        CHECK_EQ(context.texts[0].text, "Hello");
        CHECK_EQ(context.texts[0].letter_spacing, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Label: letter-spacing in em, in pixels in the font of the drawn text")
    {
        Widget root =
            node("Column", {}, {node("Label", {{Property::text, Value::String("AB")}, {Property::letter_spacing, Value::Number(0.25)}})});
        link_parents(root);
        root.children[0].box.font.size = 16;
        const auto& label = dynamic_cast<const LabelType&>(builtin_type("Label"));
        CHECK_EQ(label.look(root.children[0]).font.letter_spacing, 4);
        Context context;
        label.draw(root.children[0], context);
        REQUIRE_EQ(context.texts.size(), 1);
        CHECK_EQ(context.texts[0].letter_spacing, 4);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Icon: icon of the theme, stroke 2 unless written, in the centered square")
    {
        Widget root = node("Row", {}, {node("Icon", {{Property::icon, Value::Symbol("play")}})});
        link_parents(root);
        Widget& w = root.children[0];
        w.rect = {0, 0, 40, 20};
        const auto& icon = dynamic_cast<const IconType&>(builtin_type("Icon"));
        CHECK_EQ(icon.look(w).icon, "play");
        CHECK_EQ(icon.look(w).stroke, 2);

        Context context;
        icon.draw(w, context);
        REQUIRE_EQ(context.icons.size(), 1);
        CHECK_EQ(context.icons[0].rect.x, 10);
        CHECK_EQ(context.icons[0].rect.w, 20);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Image: natural size with the scale, fitted in its rectangle, nothing without an image")
    {
        Widget root = node("Row", {}, {node("Image", {{Property::image, Value::Image(test::image())}}), node("Image")});
        link_parents(root);
        Widget& widget = root.children[0];
        widget.box.k = 2;
        widget.box.rounding = 6;
        widget.rect = {0, 0, 100, 100};
        const auto& type = dynamic_cast<const ImageType&>(widget.widget_type());
        Context context;
        const Vec2 natural = type.measure(widget, context);   // 4 x 2 pixels
        CHECK_EQ(natural.x, 8);
        CHECK_EQ(natural.y, 4);

        // contain: the rounded corners are those of the image.
        const ImageFill contain = type.look(widget, context).fill;
        CHECK_EQ(contain.copy, Rect{.x = 0, .y = 25, .w = 100, .h = 50});
        CHECK_EQ(contain.area, contain.copy);
        CHECK_EQ(contain.corners.tl, 6);

        // cover: cut at the rectangle of the node.
        widget.props[Property::fit] = Value::Symbol(Keyword::cover);
        widget.props[Property::opacity] = Value::Number(0.5);
        const ImageFill cover = type.look(widget, context).fill;
        CHECK_EQ(cover.copy, Rect{.x = -50, .y = 0, .w = 200, .h = 100});
        CHECK_EQ(cover.area, widget.rect);
        CHECK_EQ(cover.opacity, 0.5f);

        type.draw(widget, context);
        type.draw(root.children[1], context);
        CHECK_EQ(context.recorder.images.size(), 1);
        CHECK_EQ(type.measure(root.children[1], context).x, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Splitter: border color, muted and wider under the pointer, warning without neighbors")
    {
        Widget root = node("Row", {}, {node("Splitter")});
        link_parents(root);
        Widget& w = root.children[0];
        w.path = "m/splitter0";
        w.box.k = 1;
        const auto& splitter = dynamic_cast<const SplitterType&>(builtin_type("Splitter"));
        Context context;
        CHECK_EQ(splitter.look(w, context).color, Context::kBorder);
        CHECK_EQ(splitter.look(w, context).thickness, 1);
        context.hovered_path = w.path;
        CHECK_EQ(splitter.look(w, context).color, ThemeOptions{}.get(EngineColor::Muted));
        CHECK_EQ(splitter.look(w, context).thickness, 2);

        splitter.draw(w, context);
        CHECK(context.recorder.rects.empty());
        CHECK_EQ(context.warnings.size(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Toggle: filled box of `box-color` when checked, frame of the inherited color otherwise")
    {
        Widget root = node("Column", {},
                           {node("Toggle", {{Property::text, Value::String("On")}}),
                            node("Toggle", {{Property::value, Value::Bool(true)}, {Property::box_color, Value::Symbol("amber")}})});
        link_parents(root);
        for (Widget& w : root.children) {
            w.rect = {0, 0, 100, 20};
            w.box.k = 1;
            w.box.color = Colors::White;
        }
        const auto& toggle = dynamic_cast<const ToggleType&>(builtin_type("Toggle"));
        Context context;
        CHECK_FALSE(toggle.look(root.children[0], context).checked);
        CHECK(toggle.look(root.children[1], context).checked);
        CHECK_EQ(toggle.look(root.children[1], context).mark, Context::kAmber);
        CHECK_EQ(get(root.children[0], Property::box_color), Value::Symbol("primary"));

        toggle.draw(root.children[1], context);
        REQUIRE_EQ(context.recorder.rects.size(), 1);
        CHECK_EQ(context.recorder.rects[0].second, Context::kAmber);
        toggle.draw(root.children[0], context);
        REQUIRE_EQ(context.texts.size(), 2);
        CHECK_EQ(context.texts[1].text, "On");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Slider: value with the decimals of step or of min, empty without a value")
    {
        Widget root = node("Column", {},
                           {
                               node("Slider", {{Property::value, Value::Number(2)}, {Property::step, Value::Number(0.25)}}),
                               node("Slider", {{Property::value, Value::Number(3)}, {Property::min, Value::Number(0.5)}}),
                               node("Slider"),
                           });
        link_parents(root);
        const auto& slider = dynamic_cast<const SliderType&>(builtin_type("Slider"));
        Context context;
        CHECK_EQ(slider.look(root.children[0], context).shown, "2.00");
        CHECK_EQ(slider.look(root.children[1], context).shown, "3.0");
        CHECK_EQ(slider.look(root.children[2], context).shown, "");
        CHECK_EQ(slider.look(root.children[2], context).arrows, ThemeOptions{}.get(EngineColor::Muted));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: items written or of the data, chosen one kept in the list")
    {
        const nlohmann::json data = {"a", "b", "c"};
        Widget root = node("Column", {},
                           {
                               node("Combo", {{Property::items, Value::from_json(data)}, {Property::value, Value::Number(1)}}),
                               node("Combo", {{Property::items, Value::List({Value::String("x"), Value::String("y")})},
                                              {Property::value, Value::Number(9)}}),
                               node("Combo"),
                           });
        link_parents(root);
        const auto& combo = dynamic_cast<const ComboType&>(builtin_type("Combo"));
        Context context;
        const ComboLook a = combo.look(root.children[0], context);
        CHECK_EQ(a.items, std::vector<std::string>{"a", "b", "c"});
        CHECK_EQ(a.index, 1);
        CHECK_EQ(a.background, ThemeOptions{}.get(EngineColor::Control));
        CHECK_EQ(combo.look(root.children[1], context).index, 1);   // kept in the list
        CHECK(combo.look(root.children[2], context).items.empty());

        root.children[0].box.k = 1;
        root.children[0].rect = {0, 0, 100, 22};
        combo.draw(root.children[0], context);
        REQUIRE_EQ(context.texts.size(), 1);
        CHECK_EQ(context.texts[0].text, "b");
        REQUIRE_EQ(context.icons.size(), 1);
        CHECK_EQ(context.icons[0].name, "chevron");
        CHECK_EQ(context.backgrounds, std::vector<Color>{ThemeOptions{}.get(EngineColor::Control)});
        CHECK_EQ(context.borders, 1);   // its `border`, after its background
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: value without the focus on a static output, multiline")
    {
        Widget root = node(
            "Column", {},
            {node("TextEdit", {{Property::value, Value::String("abc")}}), node("TextEdit", {{Property::multiline, Value::Bool(true)}})});
        link_parents(root);
        const auto& edit = dynamic_cast<const TextEditType&>(builtin_type("TextEdit"));
        Context context;
        const TextEditLook l = edit.look(root.children[0], context);
        CHECK_EQ(l.text, "abc");
        CHECK_FALSE(l.focused);
        CHECK_FALSE(l.multiline);
        CHECK_EQ(l.accent, ThemeOptions{}.get(EngineColor::Primary));
        CHECK(edit.look(root.children[1], context).multiline);
        CHECK_EQ(edit.look(root.children[1], context).text, "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: placeholder in place of an empty text only, line breaks only with multiline")
    {
        const Value hint = Value::String("Type\nhere");
        Widget root = node("Column", {},
                           {
                               node("TextEdit", {{Property::placeholder, hint}}),
                               node("TextEdit", {{Property::placeholder, hint}, {Property::multiline, Value::Bool(true)}}),
                               node("TextEdit", {{Property::placeholder, hint}, {Property::value, Value::String("abc")}}),
                               node("TextEdit"),
                           });
        link_parents(root);
        const auto& edit = dynamic_cast<const TextEditType&>(builtin_type("TextEdit"));
        Context context;

        const TextEditLook single = edit.look(root.children[0], context);
        CHECK_EQ(single.text, "");
        CHECK_EQ(single.placeholder, "Type here");
        CHECK_EQ(single.placeholder_color, ThemeOptions{}.get(EngineColor::Muted));
        CHECK_EQ(edit.look(root.children[1], context).placeholder, "Type\nhere");
        CHECK_EQ(edit.look(root.children[2], context).placeholder, "");
        CHECK_EQ(edit.look(root.children[3], context).placeholder, "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: background of its Box, then its images, under its border")
    {
        Widget root = node("Column", {}, {node("TextEdit")});
        link_parents(root);
        Context context;
        root.children[0].box.font = ui_font(context);
        root.children[0].box.background = Context::kAmber;
        builtin_type("TextEdit").draw(root.children[0], context);
        CHECK_EQ(context.backgrounds, std::vector<Color>{Context::kAmber});
        CHECK_EQ(context.background_image_calls, 1);
        CHECK_EQ(context.borders, 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Button: icon then text, content-align unless text-align is written on it, nothing with children")
    {
        Widget root =
            node("Column", {},
                 {
                     node("Button", {{Property::text, Value::String("Play")}, {Property::icon, Value::Symbol("play")}}),
                     node("Button", {{Property::content_align, Value::Symbol("left")}}),
                     node("Button", {{Property::content_align, Value::Symbol("left")}, {Property::text_align, Value::Symbol("right")}}),
                     node("Button", {}, {node("Label")}),
                 });
        link_parents(root);
        for (Widget& w : root.children) {
            w.box.k = 2;
            w.box.text_align = Box::TextAlign::Right;
        }
        const auto& button = dynamic_cast<const ButtonType&>(builtin_type("Button"));
        const ButtonLook l = button.look(root.children[0]);
        CHECK_EQ(l.text, "Play");
        CHECK_EQ(l.icon, "play");
        CHECK_EQ(l.icon_size, 26);   // 13px at zoom 2
        CHECK_EQ(l.align, Box::TextAlign::Center);
        CHECK_EQ(button.look(root.children[1]).icon_size, 0);
        CHECK_EQ(button.look(root.children[1]).align, Box::TextAlign::Left);
        CHECK_EQ(button.look(root.children[2]).align, Box::TextAlign::Right);

        Context context;
        button.draw(root.children[3], context);
        CHECK(context.icons.empty());
        Widget icon_only = root.children[0];   // measuring a text needs a font
        icon_only.props.erase(Property::text);
        button.draw(icon_only, context);
        REQUIRE_EQ(context.icons.size(), 1);
        CHECK_EQ(context.icons[0].name, "play");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ButtonLook: content width of the icon, the gap between icon and text, then the text")
    {
        Context context;
        const Font font = ui_font(context);
        const FontMetrics& metrics = context.font_metrics;
        const float text_width = metrics.width(font, "Play");

        const ButtonLook icon_only{.icon = "play", .icon_size = 20, .gap = 5};
        CHECK_EQ(icon_only.content_width(0), 20);

        const ButtonLook text_only{.text = "Play", .gap = 5};
        CHECK_EQ(text_only.content_width(text_width), doctest::Approx(text_width));

        const ButtonLook icon_and_text{.text = "Play", .icon = "play", .icon_size = 20, .gap = 5};
        CHECK_EQ(icon_and_text.content_width(text_width), doctest::Approx(20 + 5 + text_width));

        const ButtonLook empty{.gap = 5};
        CHECK_EQ(empty.content_width(0), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ButtonLook: content against the padding, inside the border only when it takes space, or centered")
    {
        Box box;
        box.padding[Box::Left] = 4;
        box.padding[Box::Right] = 6;
        box.border[Box::Left] = 1;
        box.border[Box::Right] = 2;
        const Rect rect{.x = 100, .y = 0, .w = 80, .h = 30};
        const float width = 20;

        ButtonLook appearance;
        appearance.align = Box::TextAlign::Left;
        CHECK_EQ(appearance.content_left(rect, box, false, width), 104);
        CHECK_EQ(appearance.content_left(rect, box, true, width), 105);

        appearance.align = Box::TextAlign::Right;
        CHECK_EQ(appearance.content_left(rect, box, false, width), 154);   // 180 - 6 - 20
        CHECK_EQ(appearance.content_left(rect, box, true, width), 152);    // 180 - 2 - 6 - 20

        appearance.align = Box::TextAlign::Center;
        CHECK_EQ(appearance.content_left(rect, box, false, width), 130);   // padding and border ignored
        CHECK_EQ(appearance.content_left(rect, box, true, width), 130);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("centered_square: square of the given side in the middle of the rectangle")
    {
        const Rect rect{.x = 10, .y = 20, .w = 40, .h = 30};
        const Rect square = centered_square(rect, 10);
        CHECK_EQ(square.x, 25);
        CHECK_EQ(square.y, 30);
        CHECK_EQ(square.w, 10);
        CHECK_EQ(square.h, 10);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text_lines: one line per line feed, an empty last line after a final one")
    {
        CHECK_EQ(text_lines(""), std::vector<std::string_view>{""});
        CHECK_EQ(text_lines("one"), std::vector<std::string_view>{"one"});
        CHECK_EQ(text_lines("one\ntwo"), std::vector<std::string_view>{"one", "two"});
        CHECK_EQ(text_lines("one\n"), std::vector<std::string_view>{"one", ""});
        CHECK_EQ(text_lines("\n\nthree"), std::vector<std::string_view>{"", "", "three"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("slider_fraction: fraction of the width under the pointer, kept between the edges")
    {
        const Rect rect{.x = 100, .y = 0, .w = 200, .h = 20};
        CHECK_EQ(slider_fraction(100, rect), 0);
        CHECK_EQ(slider_fraction(150, rect), 0.25);
        CHECK_EQ(slider_fraction(300, rect), 1);
        CHECK_EQ(slider_fraction(50, rect), 0);    // before the left edge
        CHECK_EQ(slider_fraction(400, rect), 1);   // after the right edge

        const Rect no_width{.x = 100, .y = 0, .w = 0, .h = 20};
        CHECK_EQ(slider_fraction(150, no_width), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("splitter_dragged_size: moved in the direction of the neighbor, within its bounds")
    {
        SplitInfo split;
        split.min = 50;
        split.max = 300;

        // Neighbor before the Splitter: grows when the pointer moves forward.
        split.direction = 1;
        CHECK_EQ(splitter_dragged_size(split, 100, 30), 130);
        CHECK_EQ(splitter_dragged_size(split, 100, -30), 70);

        // Neighbor after the Splitter: shrinks when the pointer moves forward.
        split.direction = -1;
        CHECK_EQ(splitter_dragged_size(split, 100, 30), 70);

        // Kept within the bounds.
        CHECK_EQ(splitter_dragged_size(split, 100, 80), 50);
        CHECK_EQ(splitter_dragged_size(split, 100, -500), 300);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("line_selection: selected part of a line, with the width of a selected line feed")
    {
        Context context;
        const Font font = ui_font(context);
        const FontMetrics& metrics = context.font_metrics;
        const float line_feed = std::ceil(font.size * TextEditType::kLineFeedWidth);

        // Line "hello world" at 6 in the text "first\nhello world".
        const std::string_view line = "hello world";
        const std::size_t begin = 6;

        // No selection, or one on another line.
        CHECK(line_selection(metrics, font, line, begin, 8, 8).empty());
        CHECK(line_selection(metrics, font, line, begin, 0, 4).empty());
        CHECK(line_selection(metrics, font, line, begin, 18, 20).empty());

        // Inside the line: "llo".
        const LineSelection inside = line_selection(metrics, font, line, begin, 8, 11);
        CHECK_EQ(inside.left, doctest::Approx(metrics.width(font, "he")));
        CHECK_EQ(inside.right, doctest::Approx(metrics.width(font, "hello")));

        // From the line before: from the start of the line.
        const LineSelection from_before = line_selection(metrics, font, line, begin, 2, 11);
        CHECK_EQ(from_before.left, 0);

        // Going on after the line: up to its end, then the line feed.
        const LineSelection after = line_selection(metrics, font, line, begin, 8, 30);
        CHECK_EQ(after.right, doctest::Approx(metrics.width(font, line) + line_feed));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("DialogType::draw_cross: icon `close` of the host, otherwise two diagonals")
    {
        Context context;
        const Rect rect{.x = 0, .y = 0, .w = 20, .h = 20};

        // No icon `close` in the theme of the test: two diagonals, at least one output pixel thick.
        DialogType::draw_cross(context, rect, Context::kAmber, 0.5f);
        CHECK(context.icons.empty());
        REQUIRE_EQ(context.recorder.path_strokes.size(), 2);
        CHECK_EQ(context.recorder.path_strokes[0].color, Context::kAmber);
        CHECK_EQ(context.recorder.path_strokes[0].width, 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: background, title bar of the control color, title, cross drawn by two lines, then border")
    {
        Widget root = node("Column", {}, {});
        root.floating.push_back(node("Dialog", {{Property::title, Value::String("Settings")}}));
        link_parents(root);
        Widget& w = root.floating[0];
        w.box.k = 1;
        w.box.background = Context::kAmber;
        w.box.border_color[Box::Top] = Context::kAmber;
        w.rect = {0, 0, 200, 100};
        w.dialog = DialogInfo{.title = {0, 0, 200, 28}, .close = {172, 0, 28, 28}};
        const auto& dialog = dynamic_cast<const DialogType&>(builtin_type("Dialog"));
        CHECK(dialog.draws_decor());
        CHECK_FALSE(builtin_type("Button").draws_decor());

        Context context;
        const DialogLook l = dialog.look(w, context);
        CHECK_EQ(l.title, "Settings");
        CHECK_EQ(l.line, Context::kAmber);                 // that of the top border
        CHECK_EQ(l.title_background, Color{0, 0, 0, 0});   // `control`: not a color of the theme of the test

        dialog.draw(w, context);
        REQUIRE_EQ(context.backgrounds.size(), 2);
        CHECK_EQ(context.backgrounds[0], Context::kAmber);
        CHECK_EQ(context.borders, 1);
        REQUIRE_EQ(context.texts.size(), 1);
        CHECK_EQ(context.texts[0].text, "Settings");
        CHECK(context.icons.empty());   // no icon `close`: two lines
    }

    // ----------------------------------------------------------------------
    TEST_CASE("measure: content of each type without its padding, in output pixels")
    {
        Context context;
        const Font font = ui_font(context);
        const FontMetrics& metrics = context.font_metrics;
        Widget root = node("Column", {}, {});
        root.floating.push_back(node("Dialog", {{Property::title, Value::String("Settings")}}));
        const auto add = [&](Widget w) {
            w.box.k = 1;
            w.box.font = font;
            root.children.push_back(std::move(w));
        };
        add(node("Label", {{Property::text, Value::String("Hello")}, {Property::letter_spacing, Value::Number(0.1)}}));
        add(node("Icon"));
        add(node("Icon", {{Property::size, Value::Dpx(10)}}));
        add(node("Separator", {{Property::length, Value::Px(50)}}));
        add(node("Separator", {{Property::length, Value::Px(50)}, {Property::orientation, Value::Symbol("vertical")}}));
        add(node("Splitter"));
        add(node("Toggle"));
        add(node("Toggle", {{Property::text, Value::String("On")}}));
        add(node("Slider"));
        add(node("TextEdit"));
        add(node("TextEdit", {{Property::multiline, Value::Bool(true)}}));
        add(node("Combo", {{Property::items, Value::List({Value::String("a"), Value::String("bbb")})}}));
        add(node("Button", {{Property::text, Value::String("OK")}, {Property::icon, Value::Symbol("play")}}));
        add(node("Button", {}, {node("Label")}));
        add(node("Row"));
        link_parents(root);
        root.children[12].box.gap = 5;
        Widget& d = root.floating[0];
        d.box.k = 1;
        d.box.font = font;
        d.box.padding[1] = d.box.padding[3] = 14;

        const auto size = [&](const Widget& w) { return w.widget_type().measure(w, context); };
        const auto check = [&](const Widget& w, const float width, const float height) {
            CAPTURE(w.type);
            const Vec2 s = size(w);
            CHECK_EQ(s.x, doctest::Approx(width));
            CHECK_EQ(s.y, doctest::Approx(height));
        };
        const auto& c = root.children;
        Font spaced = font;
        spaced.letter_spacing = 0.1f * 14;
        check(c[0], metrics.width(spaced, "Hello"), 14);
        check(c[1], 16, 16);
        check(c[2], 10, 10);
        check(c[3], 50, 1);
        check(c[4], 1, 50);
        check(c[5], 8, 8);
        check(c[6], 13, 14);
        check(c[7], 13 + 5 + metrics.width(font, "On"), 14);
        check(c[8], 110, 16);
        check(c[9], 150, 16);   // one line, centered in the content, multiline or not
        check(c[10], 150, 16);
        check(c[11], metrics.width(font, "bbb") + 16, 14);
        check(c[12], 13 + 5 + metrics.width(font, "OK"), 14);             // icon-size 13px of the virtual root
        check(c[13], 0, 0);                                               // its children are its content
        check(c[14], 0, 0);                                               // a container measures its children itself
        check(d, metrics.width(font, "Settings") + 2 * 14 - 2 * 14, 0);   // without close: no cross
    }

    // ----------------------------------------------------------------------
    TEST_CASE("takes_clicks: Button and the controls, not the others")
    {
        for (const char* name : {"Button", "Toggle", "Slider", "Combo", "TextEdit", "Splitter"}) {
            CAPTURE(name);
            CHECK(builtin_type(name).takes_clicks());
        }
        for (const char* name : {"Row", "Label", "Icon", "Separator", "Dialog", "Overlay"}) {
            CAPTURE(name);
            CHECK_FALSE(builtin_type(name).takes_clicks());
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Toggle: captures the press, change with the other value on a release over it only")
    {
        Widget w = node("Toggle", {{Property::value, Value::Bool(true)}});
        w.path = "t";
        const WidgetType& toggle = builtin_type("Toggle");
        Pointer pointer;
        toggle.press(w, pointer);
        CHECK_EQ(pointer.captured, "t");
        CHECK_FALSE(pointer.capture_hovered);
        toggle.release(w, false, pointer);
        CHECK(pointer.events.empty());
        toggle.release(w, true, pointer);
        REQUIRE_EQ(pointer.events.size(), 1);
        CHECK_EQ(pointer.events[0].first, "change");
        CHECK_EQ(pointer.events[0].second, false);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: list opened on a release over it, if it has items")
    {
        Widget empty = node("Combo");
        Widget combo = node("Combo", {{Property::items, Value::List({Value::String("a"), Value::String("b")})}});
        combo.path = "c";
        const WidgetType& type = builtin_type("Combo");
        Pointer pointer;
        type.press(combo, pointer);
        CHECK_EQ(pointer.captured, "c");
        type.release(combo, false, pointer);
        type.release(empty, true, pointer);
        CHECK(pointer.opened.empty());
        type.release(combo, true, pointer);
        CHECK_EQ(pointer.opened, "c");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Slider: change on each new value while dragged, then release with the last one")
    {
        Widget w = node("Slider", {{Property::step, Value::Number(10)}});
        w.path = "s";
        w.rect = {0, 0, 100, 20};
        const WidgetType& slider = builtin_type("Slider");
        Pointer pointer;
        slider.press(w, pointer);
        CHECK(pointer.capture_hovered);
        pointer.in.pointer = {42, 5};
        slider.drag(w, pointer);
        pointer.in.pointer = {43, 5};   // same value: no event
        slider.drag(w, pointer);
        pointer.in.pointer = {500, 5};   // clamped to the max
        slider.drag(w, pointer);
        slider.release(w, false, pointer);
        REQUIRE_EQ(pointer.events.size(), 3);
        CHECK_EQ(pointer.events[0].first, "change");
        CHECK_EQ(pointer.events[0].second, 40.0);
        CHECK_EQ(pointer.events[1].second, 100.0);
        CHECK_EQ(pointer.events[2].first, "release");
        CHECK_EQ(pointer.events[2].second, 100.0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Splitter: captured only between two nodes, resizes its neighbor from the size at the press")
    {
        Widget alone = node("Splitter");
        const WidgetType& splitter = builtin_type("Splitter");
        Pointer pointer;
        splitter.press(alone, pointer);
        CHECK(pointer.captured.empty());

        Widget neighbor = node("Column");
        neighbor.path = "left";
        neighbor.box.k = 2;
        Widget w = node("Splitter");
        w.path = "split";
        w.split = SplitInfo{.axis = Axis::X, .target = "left", .size = 100, .min = 50, .max = 300, .direction = 1};
        pointer.target_path = "left";
        pointer.target = &neighbor;
        pointer.in.pointer = {10, 0};
        splitter.press(w, pointer);
        CHECK_EQ(pointer.captured, "split");
        splitter.drag(w, pointer);   // not moved
        CHECK(pointer.resized.empty());
        pointer.in.pointer = {40, 0};
        splitter.drag(w, pointer);
        REQUIRE_EQ(pointer.resized.size(), 1);
        CHECK_EQ(pointer.resized[0].first, "left");
        CHECK_EQ(pointer.resized[0].second, 130);
        REQUIRE_EQ(pointer.events.size(), 1);
        CHECK_EQ(pointer.events[0].second, 65.0);   // in px of the neighbor
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: the press gives the focus, without capture")
    {
        Widget w = node("TextEdit");
        w.path = "e";
        Pointer pointer;
        builtin_type("TextEdit").press(w, pointer);
        CHECK_EQ(pointer.focused, "e");
        CHECK(pointer.captured.empty());
    }
    // ----------------------------------------------------------------------
    TEST_CASE("Tabs: tab_index, shown_tab from value or the kept index, within the bounds, a hidden tab skipped")
    {
        const auto tab = [](const bool visible) { return node("Tab", {{Property::visible, Value::Bool(visible)}}); };
        Widget tabs = node("Tabs", {}, {tab(true), tab(false), tab(true)});
        link_parents(tabs);
        CHECK_EQ(tab_index(tabs.children[0]), 0);
        CHECK_EQ(tab_index(tabs.children[2]), 2);
        CHECK_EQ(tab_index(node("Tab")), 0);   // without parent

        // Kept index, within the bounds; a hidden tab gives the first visible one.
        CHECK(shown_tab(tabs, 0) == std::size_t{0});
        CHECK(shown_tab(tabs, 2) == std::size_t{2});
        CHECK(shown_tab(tabs, 9) == std::size_t{2});
        CHECK(shown_tab(tabs, 1) == std::size_t{0});

        // `value` wins over the kept index.
        tabs.props[Property::value] = Value::Number(2);
        CHECK(shown_tab(tabs, 0) == std::size_t{2});
        tabs.props[Property::value] = Value::Number(-3);
        CHECK(shown_tab(tabs, 2) == std::size_t{0});

        // No visible tab: nothing.
        Widget hidden = node("Tabs", {}, {tab(false)});
        link_parents(hidden);
        CHECK_FALSE(shown_tab(hidden, 0).has_value());
        CHECK_FALSE(shown_tab(node("Tabs"), 0).has_value());

        // Page: the first visible child.
        Widget pages = node("Tab", {}, {node("Label", {{Property::visible, Value::Bool(false)}}), node("Label"), node("Label")});
        link_parents(pages);
        CHECK_EQ(tab_page(pages), &pages.children[1]);
        Widget empty = node("Tab");
        CHECK_EQ(tab_page(empty), nullptr);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Tab: title centered, mark of the chosen tab unless :checked writes the border, chosen on release")
    {
        Widget root = node("Tabs", {}, {node("Tab", {{Property::title, Value::String("Mixer")}}), node("Tab")});
        link_parents(root);
        const auto& type = dynamic_cast<const TabType&>(builtin_type("Tab"));
        Context context;

        // Not chosen: no mark.
        Widget& tab = root.children[0];
        TabLook look = type.look(tab, context);
        CHECK_EQ(look.title, "Mixer");
        CHECK_EQ(look.align, Box::TextAlign::Center);
        CHECK_FALSE(look.marked);

        // Chosen: the mark of the primary color at the bottom of its place.
        tab.checked = true;
        tab.box.k = 1;
        tab.rect = {10, 0, 60, 24};
        look = type.look(tab, context);
        CHECK(look.marked);
        CHECK_EQ(look.mark, ThemeOptions{}.get(EngineColor::Primary));
        type.draw(tab, context);
        REQUIRE_EQ(context.texts.size(), 1);
        CHECK_EQ(context.texts[0].text, "Mixer");
        REQUIRE_EQ(context.recorder.rects.size(), 1);
        const Rect& mark = context.recorder.rects[0].first;
        CHECK_EQ(mark.x, 10);
        CHECK_EQ(mark.y, 22);
        CHECK_EQ(mark.w, 60);
        CHECK_EQ(mark.h, 2);

        // A :checked block that writes the border replaces it.
        tab.states.push_back({ast::State::Checked, Property::border_bottom, Value::Px(1)});
        CHECK_FALSE(type.look(tab, context).marked);

        // Chosen on a release over it only.
        Pointer pointer;
        tab.path = "t";
        type.press(tab, pointer);
        CHECK_EQ(pointer.captured, "t");
        type.release(tab, false, pointer);
        CHECK(pointer.chosen.empty());
        type.release(tab, true, pointer);
        CHECK_EQ(pointer.chosen, "t");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Tree: depth of an item, its sub-items, open from `open` or the kept state, rows in reading order")
    {
        const auto item = [](const std::string& path, std::vector<Widget> sub_items = {}) {
            Widget tree_item = node("TreeItem", {}, std::move(sub_items));
            tree_item.path = path;
            return tree_item;
        };
        Widget hidden = item("hidden");
        hidden.props[Property::visible] = Value::Bool(false);
        Widget tree = node("Tree", {}, {item("a", {item("a1", {item("a11")}), node("Toggle")}), item("b", {hidden})});
        link_parents(tree);
        Widget& first = tree.children[0];
        Widget& second = tree.children[1];

        // Depth: TreeItem nodes around it.
        CHECK_EQ(tree_item_depth(first), 0);
        CHECK_EQ(tree_item_depth(first.children[0]), 1);
        CHECK_EQ(tree_item_depth(first.children[0].children[0]), 2);

        // Sub-items: visible TreeItem children only.
        CHECK(has_sub_items(first));
        CHECK_FALSE(has_sub_items(second));
        CHECK_FALSE(has_sub_items(first.children[0].children[0]));

        // Open: closed at first, then the kept state; `open` wins over it.
        const std::unordered_map<std::string, bool> kept{{"a", true}};
        CHECK(tree_item_open(first, kept));
        CHECK_FALSE(tree_item_open(second, kept));
        first.props[Property::open] = Value::Bool(false);
        CHECK_FALSE(tree_item_open(first, kept));

        // Rows: the sub-items of an open item after it, none of a closed one.
        for (auto& child : tree.children) {
            child.box.visible = true;
        }
        const auto paths = [&tree] {
            std::vector<std::string> found;
            for (const Widget* row : tree_rows(tree)) {
                found.push_back(row->path);
            }
            return found;
        };
        CHECK_EQ(paths(), std::vector<std::string>{"a", "b"});

        first.open = true;
        first.children[0].open = true;
        CHECK_EQ(paths(), std::vector<std::string>{"a", "a1", "a11", "b"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TreeItem: indentation, arrow, icon and text; selection unless :checked writes the background")
    {
        Context context;
        const Font font = ui_font(context);
        const FontMetrics& metrics = context.font_metrics;
        Widget tree = node("Tree", {}, {node("TreeItem", {{Property::text, Value::String("Drums")}}, {node("TreeItem")})});
        link_parents(tree);
        const auto& type = dynamic_cast<const TreeItemType&>(builtin_type("TreeItem"));
        Widget& parent = tree.children[0];
        Widget& child = parent.children[0];
        for (Widget* item : {&parent, &child}) {
            item->box.k = 1;
            item->box.font = font;
            item->box.gap = 4;
        }

        // Without indentation: the arrow, then the text after the gap.
        const TreeItemRow parent_row = type.row(parent);
        CHECK(parent_row.has_arrow);
        CHECK_EQ(parent_row.indent(), 0);
        CHECK_EQ(type.measure(parent, context).x, doctest::Approx(14 + 4 + metrics.width(font, "Drums")));
        CHECK_EQ(type.measure(parent, context).y, 14);

        // A sub-item: one step of an arrow and a gap, its icon after its arrow; no arrow without sub-items.
        child.props[Property::icon] = Value::Symbol("folder");
        const TreeItemRow child_row = type.row(child);
        CHECK_FALSE(child_row.has_arrow);
        CHECK_EQ(child_row.indent(), 18);
        CHECK_EQ(type.measure(child, context).x, doctest::Approx(18 + 14 + 4 + 13));
        const Rect content{
            .x = 10,
            .y = 5,
            .w = 200,
            .h = 20,
        };
        const Rect arrow = child_row.arrow_rect(content);
        CHECK_EQ(arrow.x, 28);
        CHECK_EQ(arrow.w, 14);
        CHECK_EQ(arrow.h, 20);

        // Selected: the background of the primary color, unless :checked writes the background.
        parent.checked = true;
        TreeItemLook look = type.look(parent, context);
        CHECK(look.highlighted);
        CHECK_EQ(look.highlight, ThemeOptions{}.get(EngineColor::Primary).with_opacity(TreeItemType::kSelectionOpacity));
        parent.states.push_back({ast::State::Checked, Property::background, Value::Symbol("amber")});
        CHECK_FALSE(type.look(parent, context).highlighted);

        // Drawn: the arrow, the text.
        parent.rect = {0, 0, 200, 20};
        type.draw(parent, context);
        REQUIRE_EQ(context.texts.size(), 1);
        CHECK_EQ(context.texts[0].text, "Drums");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TreeItem: opened or closed by a release over its arrow, or a double click on its row")
    {
        Widget tree = node("Tree", {}, {node("TreeItem", {}, {node("TreeItem")})});
        link_parents(tree);
        const auto& type = builtin_type("TreeItem");
        Widget& item = tree.children[0];
        item.path = "item";
        item.box.k = 1;
        item.box.font.size = 14;
        item.box.gap = 4;
        item.rect = {0, 0, 200, 20};

        // Press on the arrow: captured, toggled on a release over it only.
        Pointer pointer;
        pointer.in.pointer = {7, 10};
        type.press(item, pointer);
        CHECK_EQ(pointer.captured, "item");
        type.release(item, false, pointer);
        CHECK(pointer.toggled.empty());
        type.release(item, true, pointer);
        CHECK_EQ(pointer.toggled, std::vector<std::string>{"item"});

        // Press on the text: nothing, a double click toggles at once.
        Pointer row;
        row.in.pointer = {100, 10};
        type.press(item, row);
        CHECK(row.captured.empty());
        CHECK(row.toggled.empty());
        row.in.double_click[Input::Left] = true;
        type.press(item, row);
        CHECK_EQ(row.toggled, std::vector<std::string>{"item"});

        // Without sub-items: neither.
        Widget& leaf = item.children[0];
        leaf.rect = {0, 20, 200, 20};
        Pointer leaf_pointer;
        leaf_pointer.in.pointer = {25, 30};
        leaf_pointer.in.double_click[Input::Left] = true;
        type.press(leaf, leaf_pointer);
        CHECK(leaf_pointer.captured.empty());
        CHECK(leaf_pointer.toggled.empty());
    }
}
