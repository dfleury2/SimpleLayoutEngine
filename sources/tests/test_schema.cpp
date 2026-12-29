// Unit tests of internal/schema.hpp: builtin types, properties, events, units per slot.
#include <sle/internal/schema.hpp>
#include <sle/internal/widget_type.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

using namespace sle;

TEST_SUITE("schema")
{
    // ----------------------------------------------------------------------
    TEST_CASE("is_builtin_type")
    {
        for (const char* t : {"Row", "Column", "Stack", "Grid", "Scroll", "Spacer", "Label", "Icon", "Separator", "Button", "Toggle",
                              "Combo", "Slider", "TextEdit", "Splitter"})
            CHECK_MESSAGE(is_builtin_type(t), t);
        CHECK_FALSE(is_builtin_type("row"));
        CHECK_FALSE(is_builtin_type("Badge"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("builtin_properties: those of all the types, sorted, without duplicates")
    {
        const std::vector<std::string> names = builtin_properties();
        CHECK(std::ranges::is_sorted(names));
        CHECK_EQ(std::ranges::adjacent_find(names), names.end());
        for (const char* name : {"width", "padding-left", "title-background", "multiline", "cell-height", "anchor"}) {
            CHECK_MESSAGE(std::ranges::binary_search(names, std::string(name)), name);
        }
        CHECK_FALSE(std::ranges::binary_search(names, std::string("badge")));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("builtin_keywords: those of the enumerations, sorted, without duplicates")
    {
        const std::vector<std::string> keywords = builtin_keywords();
        CHECK(std::ranges::is_sorted(keywords));
        CHECK_EQ(std::ranges::adjacent_find(keywords), keywords.end());
        for (const char* k : {"left", "center", "stretch", "space-between", "bottom-right", "ellipsis", "both"}) {
            CHECK_MESSAGE(std::ranges::binary_search(keywords, std::string(k)), k);
        }
        CHECK_FALSE(std::ranges::binary_search(keywords, std::string("auto")));   // a size, not an enumeration
    }

    // ----------------------------------------------------------------------
    TEST_CASE("property_spec: common, decoration and type-specific properties")
    {
        CHECK_EQ(property_spec("Label", "width")->kind, PropKind::Size);
        CHECK_EQ(property_spec("Label", "text")->kind, PropKind::Text);
        CHECK_EQ(property_spec("Row", "padding")->kind, PropKind::Spacing);
        CHECK_EQ(property_spec("Button", "background")->kind, PropKind::Background);
        CHECK_FALSE(property_spec("Label", "padding").has_value());   // no decoration
        for (const char* type : {"Toggle", "Combo", "Slider", "TextEdit"}) {
            CAPTURE(type);
            REQUIRE(property_spec(type, "padding").has_value());   // padding without the whole decoration
            CHECK_EQ(property_spec(type, "padding")->kind, PropKind::Spacing);
            CHECK_EQ(property_spec(type, "padding-left")->kind, PropKind::Length);
            CHECK_EQ(property_spec(type, "background").has_value(), std::string_view(type) == "TextEdit");
            // Frame of Combo, Slider and TextEdit: `border` and `rounding`; none for the box of a Toggle.
            const bool frame = std::string_view(type) != "Toggle";
            CHECK_EQ(property_spec(type, "border").has_value(), frame);
            CHECK_EQ(property_spec(type, "rounding").has_value(), frame);
        }
        CHECK_FALSE(property_spec("Row", "text").has_value());
        CHECK_FALSE(property_spec("Row", "inconnue").has_value());

        const auto align = property_spec("Column", "align");
        REQUIRE(align.has_value());
        CHECK_EQ(align->kind, PropKind::Enum);
        CHECK_EQ(align->keywords, (std::vector<std::string>{"start", "center", "end", "stretch"}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Overlay: properties and event")
    {
        CHECK(is_builtin_type("Overlay"));
        for (const char* name : {"visible", "background", "padding", "padding-left", "font", "font-size", "color", "text-align", "zoom"}) {
            CHECK_MESSAGE(property_spec("Overlay", name).has_value(), name);
        }
        for (const char* name : {"width", "margin", "flex", "grow", "border", "rounding", "gap", "anchor", "x"}) {
            CHECK_MESSAGE(!property_spec("Overlay", name).has_value(), name);
        }
        CHECK(type_has_event("Overlay", "close"));
        CHECK_FALSE(type_has_event("Overlay", "click"));
        CHECK_FALSE(type_has_event("Column", "close"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: properties and event")
    {
        CHECK(is_builtin_type("Dialog"));
        for (const char* name : {"title", "title-background", "visible", "anchor", "x", "y", "width", "max-height", "padding-top",
                                 "background", "border-left", "rounding", "font", "color", "zoom"}) {
            CHECK_MESSAGE(property_spec("Dialog", name).has_value(), name);
        }
        for (const char* name : {"margin", "margin-top", "flex", "flex-grow", "grow", "gap", "align", "text"}) {
            CHECK_MESSAGE(!property_spec("Dialog", name).has_value(), name);
        }
        CHECK(type_has_event("Dialog", "close"));
        CHECK_FALSE(type_has_event("Dialog", "click"));
        CHECK(is_floating("Dialog"));
        CHECK(is_floating("Overlay"));
        CHECK_FALSE(is_floating("Column"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("type_has_event")
    {
        CHECK(type_has_event("Label", "click"));
        CHECK(type_has_event("Row", "double-click"));
        CHECK(type_has_event("Slider", "change"));
        CHECK(type_has_event("Slider", "release"));
        CHECK_FALSE(type_has_event("Button", "change"));
        CHECK(type_has_event("TextEdit", "submit"));
        CHECK(type_has_event("Splitter", "change"));
        CHECK_FALSE(type_has_event("Splitter", "release"));
        CHECK_FALSE(type_has_event("Toggle", "submit"));
        CHECK_FALSE(type_has_event("Button", "hover"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("count_error: number of values of a property")
    {
        CHECK_FALSE(count_error(PropKind::Spacing, 1));
        CHECK_FALSE(count_error(PropKind::Spacing, 2));
        CHECK_FALSE(count_error(PropKind::Spacing, 4));
        CHECK_EQ(count_error(PropKind::Spacing, 3), "1, 2 or 4 values expected");
        CHECK_FALSE(count_error(PropKind::FontSize, 1));
        CHECK_EQ(count_error(PropKind::FontSize, 2), "one value expected");
        CHECK_EQ(count_error(PropKind::FontName, 0), "one value expected");
        CHECK_FALSE(count_error(PropKind::Border, 2));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("markup tag: properties of a run, no states, not a type of node")
    {
        const std::string& tag = markup_tag_type().name();
        for (const char* name : {"font", "font-size", "color", "letter-spacing", "opacity", "text-decoration", "background",
                                 "background-color", "border", "border-left", "rounding", "padding", "padding-top"}) {
            CAPTURE(name);
            CHECK(property_spec(tag, name));
        }
        for (const char* name : {"gap", "width", "margin", "text", "background-image", "background-size", "zoom", "text-align"}) {
            CAPTURE(name);
            CHECK_FALSE(property_spec(tag, name));
        }
        CHECK(has_no_states(tag));
        CHECK_FALSE(is_builtin_type(tag));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("property_slot: expected unit at each position")
    {
        CHECK_EQ(property_slot(PropKind::Length, 0, 1), Slot::Length);
        CHECK_EQ(property_slot(PropKind::Spacing, 3, 4), Slot::Length);
        CHECK_EQ(property_slot(PropKind::Size, 0, 1), Slot::Size);
        CHECK_EQ(property_slot(PropKind::Number, 0, 1), Slot::Number);
        CHECK_EQ(property_slot(PropKind::Border, 0, 2), Slot::Length);
        CHECK_EQ(property_slot(PropKind::Border, 1, 2), Slot::None);
        CHECK_EQ(property_slot(PropKind::Font, 0, 2), Slot::FontSize);   // a number is the size, wherever it is
        CHECK_EQ(property_slot(PropKind::Font, 1, 2), Slot::FontSize);
        CHECK_EQ(property_slot(PropKind::FontSize, 0, 1), Slot::FontSize);
        CHECK_EQ(property_slot(PropKind::Flex, 0, 1), Slot::Number);
        CHECK_EQ(property_slot(PropKind::Flex, 1, 3), Slot::Number);
        CHECK_EQ(property_slot(PropKind::Flex, 2, 3), Slot::Size);
        CHECK_EQ(property_slot(PropKind::Color, 0, 1), Slot::None);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("slot_error: rejected units")
    {
        CHECK_FALSE(slot_error(Slot::Number, 0.0, false));
        CHECK(slot_error(Slot::Number, Px{}, false));
        CHECK_FALSE(slot_error(Slot::Length, Px{}, false));
        CHECK_FALSE(slot_error(Slot::Length, 0.0, true));   // 0 without unit
        CHECK(slot_error(Slot::Length, 0.0, false));
        CHECK(slot_error(Slot::Length, Percent{}, false));
        CHECK(slot_error(Slot::Length, Em{}, false));
        CHECK(slot_error(Slot::Size, Em{}, false));
        CHECK(slot_error(Slot::Number, Em{}, false));
        CHECK_FALSE(slot_error(Slot::FontSize, Em{}, false));
        CHECK_FALSE(slot_error(Slot::FontSize, Px{}, false));
        CHECK(slot_error(Slot::FontSize, Percent{}, false));
        CHECK(slot_error(Slot::FontSize, 0.0, false));
        CHECK_FALSE(slot_error(Slot::Size, Percent{}, false));
        CHECK(slot_error(Slot::Size, 0.0, false));
        CHECK_FALSE(slot_error(Slot::None, Px{}, false));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("type_error: rejected types and keywords")
    {
        const auto rejected = [](const PropKind kind, const Slot slot, const Value& value, const std::string& name = "test") {
            return type_error(name, {.kind = kind, .keywords = {"left", "right"}}, slot, value).has_value();
        };
        const Value word = Value::String("abc");
        const nlohmann::json object = {{"a", 1}};

        // Keywords, written as a symbol or read from the data.
        CHECK_FALSE(rejected(PropKind::Enum, Slot::None, Value::Symbol("left")));
        CHECK_FALSE(rejected(PropKind::Enum, Slot::None, Value::String("right")));
        CHECK(rejected(PropKind::Enum, Slot::None, word));
        CHECK(rejected(PropKind::Enum, Slot::None, Value::Number(1)));

        // Numbers, `auto` only for a length or a size.
        CHECK_FALSE(rejected(PropKind::Number, Slot::Number, Value::Number(1)));
        CHECK_FALSE(rejected(PropKind::Size, Slot::Size, Value::String("auto")));
        CHECK(rejected(PropKind::Number, Slot::Number, Value::String("auto")));
        CHECK(rejected(PropKind::FontSize, Slot::FontSize, Value::Symbol("auto")));
        CHECK(rejected(PropKind::Length, Slot::Length, word));
        CHECK(rejected(PropKind::Spacing, Slot::Length, Value::Bool(true)));

        // The color of a border has no slot.
        CHECK(rejected(PropKind::Border, Slot::Length, word));
        CHECK_FALSE(rejected(PropKind::Border, Slot::None, word));

        // Booleans, any value for `visible` and `enabled`.
        CHECK_FALSE(rejected(PropKind::Bool, Slot::None, Value::Number(1)));
        CHECK(rejected(PropKind::Bool, Slot::None, word));
        CHECK_FALSE(rejected(PropKind::Bool, Slot::None, word, "visible"));

        // Texts and names.
        CHECK_FALSE(rejected(PropKind::Text, Slot::None, Value::Number(1)));
        CHECK(rejected(PropKind::Text, Slot::None, Value::from_json(object)));
        CHECK_FALSE(rejected(PropKind::Icon, Slot::None, word));
        CHECK(rejected(PropKind::Icon, Slot::None, Value::Number(1)));

        // null everywhere.
        for (const PropKind kind : {PropKind::Enum, PropKind::Length, PropKind::Number, PropKind::Bool, PropKind::Text, PropKind::Icon}) {
            CHECK_FALSE(rejected(kind, property_slot(kind, 0, 1), Value::Null()));
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("step_error and slider_range_error: rules of a Slider")
    {
        CHECK_FALSE(step_error(1));
        CHECK_FALSE(step_error(0.25));
        CHECK_FALSE(step_error(5));
        CHECK_EQ(step_error(0), "number > 0 expected, not 0");
        CHECK(step_error(-1));
        CHECK_EQ(step_error(0.0000001), "at most 6 decimals expected");

        CHECK_FALSE(slider_range_error(0, 100, 1));
        CHECK_FALSE(slider_range_error(0, 100, 5));
        CHECK_FALSE(slider_range_error(0.5, 10.5, 1));
        CHECK_FALSE(slider_range_error(0, 1, 0.1));   // 10 steps despite the rounding of 0.1
        CHECK_FALSE(slider_range_error(-12.5, 12.5, 0.5));
        CHECK_EQ(slider_range_error(0.5, 10, 1), "max - min (9.5) is not a multiple of step (1)");
        CHECK(slider_range_error(0, 100, 3));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("slider_decimals and slider_value: value on the grid of step")
    {
        CHECK_EQ(slider_decimals(0, 1), 0);
        CHECK_EQ(slider_decimals(0, 0.25), 2);
        CHECK_EQ(slider_decimals(0.5, 1), 1);
        CHECK_EQ(slider_decimals(-12.5, 5), 1);

        CHECK_EQ(slider_value(0, 100, 1, 0.374), 37);
        CHECK_EQ(slider_value(0, 100, 5, 0.374), 35);
        CHECK_EQ(slider_value(0, 1, 0.1, 0.3), 0.3);   // not 0.30000000000000004
        CHECK_EQ(slider_value(0.5, 10.5, 1, 0.5), 5.5);
        CHECK_EQ(slider_value(0, 1, 0.25, 1), 1);
        CHECK_EQ(slider_value(0, 1, 0.25, 0), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("font_part and written_font_part: part of each value of the shorthand font")
    {
        const auto symbol = [](const std::string& name) { return ast::Expr{.variant = ast::Symbol{name}, .pos = {}}; };
        const auto number = [](const double value) { return ast::Expr{.variant = ast::Literal{Value::Px(value)}, .pos = {}}; };
        const auto choice = [](const ast::Expr& then_value, const ast::Expr& else_value) {
            const ast::Expr condition{.variant = ast::Var{"dark"}, .pos = {}};
            return ast::Expr{.variant = ast::Conditional{.condition = condition, .then_value = then_value, .else_value = else_value},
                             .pos = {}};
        };

        CHECK_EQ(font_part("bold"), FontPart::Weight);
        CHECK_EQ(font_part("italic"), FontPart::Style);
        CHECK_EQ(font_part("Inter"), FontPart::Family);

        // Written values.
        CHECK_EQ(written_font_part(symbol("regular")), FontPart::Weight);
        CHECK_EQ(written_font_part(number(12)), FontPart::Size);
        CHECK_EQ(written_font_part(choice(symbol("bold"), symbol("regular"))), FontPart::Weight);

        // A variable, or possible values of different parts: unknown.
        CHECK_FALSE(written_font_part(ast::Expr{.variant = ast::Var{"size"}, .pos = {}}));
        CHECK_FALSE(written_font_part(choice(symbol("bold"), number(12))));
        CHECK_FALSE(written_font_part(choice(symbol("bold"), ast::Expr{.variant = ast::Var{"weight"}, .pos = {}})));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("split_layers: values, positions and separators of each layer")
    {
        ast::Property property;
        property.name = "background";
        for (const char* name : {"a", "b", "c", "d"}) {
            property.values.push_back({.variant = ast::Symbol{name}, .pos = {}});
        }
        property.separators = {
            {.kind = ast::Separator::Kind::Comma, .index = 1},
            {.kind = ast::Separator::Kind::Slash, .index = 3},
        };
        const std::vector<ast::Property> layers = split_layers(property);
        REQUIRE_EQ(layers.size(), 2);
        CHECK_EQ(layers[0].values.size(), 1);
        CHECK(layers[0].separators.empty());
        CHECK_EQ(layers[1].name, "background");
        CHECK_EQ(layers[1].values.size(), 3);
        REQUIRE_EQ(layers[1].separators.size(), 1);
        CHECK_EQ(layers[1].separators[0].index, 2);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("written_value: known on loading or not")
    {
        const ast::Expr number{.variant = ast::Literal{Value::Px(8)}, .pos = {}};
        CHECK_EQ(written_value(number), Value::Px(8));
        CHECK_EQ(written_value({.variant = ast::Negate{.operand = number}, .pos = {}}), Value::Px(-8));
        CHECK_EQ(written_value({.variant = ast::Symbol{"center"}, .pos = {}}), Value::Symbol("center"));
        CHECK_FALSE(written_value({.variant = ast::Var{"x"}, .pos = {}}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("unknown_image: suggests the notation of a file")
    {
        CHECK_EQ(unknown_image("logo"), "no image loaded under the name 'logo'");
        CHECK_NE(unknown_image("logo.png").find("write image(\"logo.png\")"), std::string::npos);
    }
}
