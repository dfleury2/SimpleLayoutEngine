// Unit tests of internal/widget_type.hpp: builtin types, fallbacks, virtual root, table of the language.
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/widget_type.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Value as written in the language: `28px`, `0 8px`, `1dpx border`, `rgb(0, 0, 0, 0.5)`, `""`, `null`.
// --------------------------------------------------------------------------
std::string spec_text(const Value& v)
{
    if (v.is_null()) {
        return "null";
    }
    if (const auto* b = v.get<bool>()) {
        return *b ? "true" : "false";
    }
    if (v.is<Px>()) {
        return format_number(v.number()) + "px";
    }
    if (v.is<Dpx>()) {
        return format_number(v.number()) + "dpx";
    }
    if (v.is<Percent>()) {
        return format_number(v.number()) + "%";
    }
    if (v.is<double>()) {
        return format_number(v.number());
    }
    if (v.is<std::string>()) {
        return "\"" + v.text() + "\"";
    }
    if (v.is<Symbol>()) {
        return v.text();
    }
    if (const auto* c = v.get<Color>()) {
        // Fallback written with the name of a color of the engine, resolved by the registry.
        for (const EngineColor color : kEngineColors) {
            if (*c == ThemeOptions{}.get(color)) {
                return engine_color_name(color);
            }
        }
        return "rgb(" + std::to_string(c->r) + ", " + std::to_string(c->g) + ", " + std::to_string(c->b) + ", " +
               format_number(std::round(c->a / 2.55) / 100) + ")";
    }
    std::string out;
    for (const Value& item : v.items()) {
        out += (out.empty() ? "" : " ") + spec_text(item);
    }
    return out;
}

// --------------------------------------------------------------------------
// Cell of the table: fallback of `property` for `type`, empty if the type does not accept it.
// --------------------------------------------------------------------------
std::string cell(const WidgetType& type, const std::string& property)
{
    if (!type.accepts(property)) {
        return "";
    }
    const Fallback& f = type.property(property).fallback;
    switch (f.kind) {
        case Fallback::Kind::Own:
            return "`" + spec_text(f.value) + "`";
        case Fallback::Kind::Inherited:
            return "`inherited`";
        case Fallback::Kind::Default:
            return "`default`";
        default:
            return "?";
    }
}

// --------------------------------------------------------------------------
// Table of the chapter Fallbacks of the language: the properties that a node keeps, the virtual root, then the
// builtin types by name.
// --------------------------------------------------------------------------
std::string fallback_table(const std::string& property_header, const std::string& root_header)
{
    std::vector<const WidgetType*> types;
    for (const WidgetType& t : builtin_types()) {
        types.push_back(&t);
    }
    std::ranges::sort(types, {}, &WidgetType::name);

    std::set<std::string> properties;
    for (const auto& [name, value] : virtual_root().props) {
        properties.insert(name);
    }

    std::string out = "| " + property_header + " | " + root_header + " |";
    std::string rule = "|---|---|";
    for (const WidgetType* t : types) {
        out += " `" + t->name() + "` |";
        rule += "---|";
    }
    out += "\n" + rule + "\n";
    for (const std::string& p : properties) {
        out += "| `" + p + "` | `" + spec_text(virtual_root().props.at(p)) + "` |";
        for (const WidgetType* t : types) {
            out += " " + cell(*t, p) + " |";
        }
        out += "\n";
    }
    return out;
}

// --------------------------------------------------------------------------
// Table that follows `header` in the document `file` of docs/, lines ending with \n.
// --------------------------------------------------------------------------
std::string doc_table(const std::string& file, const std::string& header)
{
    std::ifstream in(std::string(SIMPLE_LAYOUT_DOCS_DIR) + "/" + file);
    REQUIRE_MESSAGE(in, file);
    std::string line, out;
    bool inside = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!inside && line.starts_with(header)) {
            inside = true;
        }
        if (inside) {
            if (!line.starts_with("|")) {
                break;
            }
            out += line + "\n";
        }
    }
    return out;
}

// --------------------------------------------------------------------------
// Node of type `type` with the properties written on it and its children, not linked.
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

}   // namespace

TEST_SUITE("widget_type")
{
    // ----------------------------------------------------------------------
    TEST_CASE("builtin_types: 26 types, each property once, the shorthands and the sides without a fallback of their own")
    {
        const std::set<std::string> shorthands = {Property::font, Property::flex, Property::grow, Property::background,
                                                  Property::background_position};
        std::set<std::string> sides;
        for (const auto* list : {&Property::margin_sides, &Property::padding_sides, &Property::border_sides}) {
            sides.insert(list->begin(), list->end());
        }

        CHECK_EQ(builtin_types().size(), 26);
        for (const WidgetType& t : builtin_types()) {
            CAPTURE(t.name());
            std::set<std::string> seen;
            for (const PropertyDef& d : t.properties()) {
                CAPTURE(d.name);
                CHECK(seen.insert(d.name).second);
                CHECK_EQ(d.fallback.kind == Fallback::Kind::Shorthand, shorthands.contains(d.name));
                CHECK_EQ(d.fallback.kind == Fallback::Kind::Side, sides.contains(d.name));
                if (d.fallback.kind == Fallback::Kind::Own) {
                    CHECK_FALSE(d.fallback.value.is_null());
                }
                else {
                    CHECK(d.fallback.value.is_null());
                }
            }
            CHECK_EQ(&builtin_type(t.name()), &t);
        }
        CHECK(builtin_type("Overlay").floating());
        CHECK(builtin_type("Dialog").floating());
        CHECK(builtin_type("ContextMenu").floating());
        CHECK_FALSE(builtin_type("Menu").floating());
        CHECK_FALSE(builtin_type("MenuItem").floating());
        CHECK_FALSE(builtin_type("Row").floating());
        CHECK_FALSE(builtin_type("Tooltip").floating());
        CHECK(builtin_type("Tooltip").events().empty());
        CHECK_FALSE(builtin_type("Tooltip").accepts(Property::tooltip));
        CHECK_FALSE(builtin_type("Overlay").accepts(Property::tooltip));
        CHECK_FALSE(builtin_type("Dialog").accepts(Property::tooltip));
        for (const char* type : {"ContextMenu", "Menu", "MenuItem"}) {
            CAPTURE(type);
            CHECK_FALSE(builtin_type(type).accepts(Property::tooltip));
            CHECK_FALSE(builtin_type(type).accepts(Property::margin));
            CHECK_FALSE(builtin_type(type).accepts(Property::zoom));
        }
        CHECK_EQ(builtin_type("ContextMenu").events(), std::vector<std::string>{"change"});
        CHECK(builtin_type("ContextMenu").accepts(Property::open_on));
        CHECK(builtin_type("ContextMenu").accepts(Property::open));
        CHECK(builtin_type("Menu").events().empty());
        CHECK_EQ(builtin_type("MenuItem").events(), std::vector<std::string>{"click"});
        CHECK(builtin_type("MenuItem").accepts(Property::shortcut));
        CHECK_FALSE(builtin_type("Menu").accepts(Property::shortcut));
        CHECK_EQ(builtin_type("ContextMenu").property(Property::font_name).fallback.kind, Fallback::Kind::Default);
        CHECK_EQ(builtin_type("MenuItem").property(Property::font_name).fallback.kind, Fallback::Kind::Inherited);
        CHECK_EQ(builtin_type("MenuItem").property(Property::height).fallback.value, Value::Px(24));
        CHECK(builtin_type("Label").accepts(Property::tooltip));
        CHECK_THROWS_AS(static_cast<void>(builtin_type("Badge")), std::out_of_range);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("virtual_root: a value for each property kept by a node of any type, and only for them")
    {
        std::set<std::string> kept;
        for (const WidgetType& t : builtin_types()) {
            for (const PropertyDef& d : t.properties()) {
                if (d.fallback.kind != Fallback::Kind::Shorthand && d.fallback.kind != Fallback::Kind::Side) {
                    kept.insert(d.name);
                }
            }
        }
        std::set<std::string> root;
        for (const auto& [name, value] : virtual_root().props) {
            root.insert(name);
        }
        CHECK_EQ(root, kept);
        CHECK(virtual_root().is_root());
        CHECK(virtual_root().children.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("VirtualRootScope: virtual root of get() during its lifetime, nested, then the default one again")
    {
        Widget themed = default_virtual_root();
        themed.props[Property::color] = Value::Symbol("amber");
        Widget other = default_virtual_root();
        other.props[Property::color] = Value::Symbol("teal");
        Widget label;
        label.type = "Label";
        link_parents(label);
        CHECK_EQ(get(label, Property::color), Value::Symbol("foreground"));
        {
            const VirtualRootScope scope(themed);
            CHECK_EQ(&virtual_root(), &themed);
            CHECK_EQ(get(label, Property::color), Value::Symbol("amber"));   // inherited by the root
            {
                const VirtualRootScope inner(other);
                CHECK_EQ(get(label, Property::color), Value::Symbol("teal"));
            }
            CHECK_EQ(get(label, Property::color), Value::Symbol("amber"));
        }
        CHECK_EQ(&virtual_root(), &default_virtual_root());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("WidgetType: properties and events of a type")
    {
        const WidgetType& button = builtin_type("Button");
        CHECK(button.accepts(Property::icon_size));
        CHECK_FALSE(button.accepts(Property::multiline));
        CHECK_EQ(button.property(Property::height).fallback.value, Value::Px(28));
        CHECK_EQ(button.property(Property::color).fallback.kind, Fallback::Kind::Default);   // that of the theme, as in CSS
        CHECK_EQ(button.property(Property::text_align).fallback.kind, Fallback::Kind::Inherited);
        for (const char* type : {"Button", "Toggle", "Combo", "Slider", "TextEdit"}) {
            CAPTURE(type);
            for (const std::string* name : {&Property::color, &Property::font_name, &Property::font_size}) {
                CHECK_EQ(builtin_type(type).property(*name).fallback.kind, Fallback::Kind::Default);
            }
        }
        CHECK_EQ(builtin_type("Label").property(Property::color).fallback.kind, Fallback::Kind::Inherited);
        CHECK_EQ(builtin_type("Dialog").property(Property::color).fallback.kind, Fallback::Kind::Inherited);
        CHECK_THROWS_AS(static_cast<void>(button.property(Property::multiline)), std::out_of_range);
        CHECK(button.has_event("click"));
        CHECK_FALSE(button.has_event("change"));
        CHECK(builtin_type("Slider").has_event("release"));
        CHECK(builtin_type("TextEdit").has_event("submit"));
        CHECK_EQ(builtin_type("Dialog").events(), std::vector<std::string>{"close"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("fallback table: the one of the language, in English and in French")
    {
        CHECK_EQ(doc_table("language.md", "| Property | virtual root |"), fallback_table("Property", "virtual root"));
        CHECK_EQ(doc_table("langage.md", "| Propriété | racine virtuelle |"), fallback_table("Propriété", "racine virtuelle"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: value written on the node, otherwise the fallback of its type")
    {
        Widget root =
            node("Column", {{Property::height, Value::Px(40)}}, {node("Button"), node("Button", {{Property::height, Value::Px(30)}})});
        link_parents(root);
        CHECK_EQ(get(root, Property::height), Value::Px(40));               // written
        CHECK_EQ(get(root.children[1], Property::height), Value::Px(30));   // written
        CHECK_EQ(get(root.children[0], Property::height), Value::Px(28));   // own value of Button
        CHECK_EQ(get(root.children[0], Property::background_color), Value::Color(ThemeOptions{}.control));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: default, value of the virtual root, whatever the parent")
    {
        Widget root = node("Column", {{Property::height, Value::Px(40)}, {Property::gap, Value::Px(3)}}, {node("Row")});
        link_parents(root);
        const Widget& row = root.children[0];
        CHECK_EQ(get(row, Property::height), Value::Symbol("auto"));   // not inherited
        CHECK_EQ(get(row, Property::gap), Value::Number(0));
        CHECK_EQ(get(row, Property::visible), Value::Bool(true));
        CHECK_EQ(&get(row, Property::height), &virtual_root().props.at(Property::height));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: inherited, through the nodes that write nothing, from the virtual root for the root")
    {
        Widget root = node("Column", {},
                           {
                               node("Row", {{Property::color, Value::Symbol("amber")}}, {node("Row", {}, {node("Label")})}),
                               node("Label"),
                           });
        link_parents(root);
        CHECK_EQ(get(root, Property::color), Value::Symbol("foreground"));   // root: virtual root
        CHECK_EQ(get(root.children[1], Property::color), Value::Symbol("foreground"));
        const Widget& label = root.children[0].children[0].children[0];
        CHECK_EQ(get(label, Property::color), Value::Symbol("amber"));   // written two levels above
        CHECK_EQ(get(label, Property::font_size), Value::Px(14));
        CHECK_EQ(get(label, Property::text_align), Value::Symbol("left"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: the value of a type wins over the inherited one, and is inherited in turn")
    {
        // A Separator has no children in a layout: the tree is built by hand to show the chain.
        Widget root = node("Column", {{Property::color, Value::Symbol("amber")}}, {node("Separator", {}, {node("Label")})});
        link_parents(root);
        const Widget& separator = root.children[0];
        CHECK_EQ(get(separator, Property::color), Value::Color(ThemeOptions{}.border));
        CHECK_EQ(get(separator.children[0], Property::color), Value::Color(ThemeOptions{}.border));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: a floating node inherits from the node in which it is written")
    {
        Widget root = node("Column", {}, {node("Row", {{Property::font_size, Value::Px(20)}})});
        root.children[0].floating.push_back(node("Dialog", {}, {node("Label")}));
        link_parents(root);
        const Widget& dialog = root.children[0].floating[0];
        CHECK_EQ(get(dialog, Property::font_size), Value::Px(20));
        CHECK_EQ(get(dialog.children[0], Property::font_size), Value::Px(20));
        CHECK_EQ(get(dialog, Property::anchor), Value::Symbol("center"));   // own value of Dialog
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: a side takes its part of the shorthand, the whole value for border")
    {
        Widget root = node("Column",
                           {
                               {Property::padding, Value::List({Value::Px(1), Value::Px(2), Value::Px(3), Value::Px(4)})},
                               {Property::margin_top, Value::Px(9)},
                           },
                           {node("Button"), node("Row", {{Property::margin, Value::List({Value::Px(1), Value::Px(2), Value::Px(3)})}})});
        link_parents(root);
        const std::vector<Value> padding = {Value::Px(1), Value::Px(2), Value::Px(3), Value::Px(4)};
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK_EQ(get(root, Property::padding_sides[i]), padding[i]);
        }
        CHECK_EQ(get(root, Property::margin_top), Value::Px(9));        // written
        CHECK_EQ(get(root, Property::margin_left), Value::Number(0));   // margin of the virtual root

        const Widget& button = root.children[0];   // padding: 0 8px
        CHECK_EQ(get(button, Property::padding_top), Value::Number(0));
        CHECK_EQ(get(button, Property::padding_bottom), Value::Number(0));
        CHECK_EQ(get(button, Property::padding_left), Value::Px(8));
        CHECK_EQ(get(button, Property::padding_right), Value::Px(8));
        CHECK_EQ(get(button, Property::border_top), Value::List({Value::Dpx(1), Value::Color(ThemeOptions{}.border)}));

        const Widget& row = root.children[1];   // margin: 1px 2px 3px
        CHECK_EQ(get(row, Property::margin_left), Value::Px(2));
        CHECK_EQ(get(row, Property::margin_bottom), Value::Px(3));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("get: a property that the type does not accept, a shorthand")
    {
        Widget root = node("Column");
        link_parents(root);
        CHECK_THROWS_AS(static_cast<void>(get(root, Property::multiline)), std::out_of_range);
        CHECK_THROWS_AS(static_cast<void>(get(root, Property::font)), std::invalid_argument);
        CHECK_THROWS_AS(static_cast<void>(get(root, Property::flex)), std::invalid_argument);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TypeRegistry: the builtin types, then those of the host, checked when added")
    {
        TypeRegistry types;
        CHECK_EQ(types.types().size(), builtin_types().size());
        for (std::size_t i = 0; i < builtin_types().size(); ++i) {
            CHECK_EQ(types.types()[i].get().name(), builtin_types()[i].get().name());
        }
        // Own instances, of the same classes as those of builtin_registry().
        CHECK_NE(&types.at("Button"), &builtin_type("Button"));
        CHECK(dynamic_cast<const ButtonType*>(&types.at("Button")));
        CHECK(types.at("Dialog").floating());
        CHECK_EQ(types.find("Knob"), nullptr);
        CHECK_THROWS_AS((void)types.at("Knob"), std::out_of_range);

        const auto make = [](std::string name, std::vector<PropertyDef> extra = {}, const bool floating = false) {
            std::vector<PropertyDef> defs = common_properties();
            defs.insert(defs.end(), extra.begin(), extra.end());
            return std::make_unique<WidgetType>(std::move(name), std::move(defs), std::vector<std::string>{"change"}, floating);
        };
        types.add(make("Knob", {{"angle", PropKind::Number, {}, Fallback::Own(Value::Number(90))}}));
        REQUIRE(types.contains("Knob"));
        CHECK_EQ(types.types().back().get().name(), "Knob");
        CHECK_FALSE(is_floating("Knob", types));
        CHECK(property_spec("Knob", "angle", types).has_value());
        CHECK_FALSE(property_spec("Knob", "angle").has_value());   // builtin types only: a component
        CHECK(type_has_event("Knob", "change", types));
        CHECK_FALSE(builtin_registry().contains("Knob"));

        CHECK_THROWS_AS(types.add(nullptr), std::invalid_argument);
        CHECK_THROWS_AS(types.add(make("Knob")), std::invalid_argument);     // already known
        CHECK_THROWS_AS(types.add(make("Button")), std::invalid_argument);   // builtin
        CHECK_THROWS_AS(types.add(make("knob")), std::invalid_argument);     // lowercase
        CHECK_THROWS_AS(types.add(make("Panel", {}, true)), std::invalid_argument);
        // Unknown to the language: an own fallback is needed.
        CHECK_THROWS_AS(types.add(make("Dial", {{"angle", PropKind::Number, {}, Fallback::Default()}})), std::invalid_argument);
        CHECK_THROWS_AS(types.add(make("Dial", {{"angle", PropKind::Number, {}, Fallback::Side()}})), std::invalid_argument);
        types.add(make("Dial", {{Property::gap, PropKind::Length, {}, Fallback::Default()}}));   // known: the virtual root
    }

    // ----------------------------------------------------------------------
    TEST_CASE("link_parents: a node linked to the type of the registry, none for a type that is not there")
    {
        TypeRegistry types;
        types.add(std::make_unique<WidgetType>("Knob", common_properties(), std::vector<std::string>{}));
        Widget root;
        root.type = "Column";
        Widget knob;
        knob.type = "Knob";
        root.children.push_back(knob);
        link_parents(root, types);
        CHECK_EQ(&root.children[0].widget_type(), &types.at("Knob"));
        CHECK(get(root.children[0], Property::visible).truthy());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("spacing_side: 1, 2, 3 or 4 values, as in CSS")
    {
        const Value one = Value::Px(1);
        const Value two = Value::List({Value::Px(1), Value::Px(2)});
        const Value three = Value::List({Value::Px(1), Value::Px(2), Value::Px(3)});
        const Value four = Value::List({Value::Px(1), Value::Px(2), Value::Px(3), Value::Px(4)});
        const auto sides = [](const Value& shorthand) {
            return std::vector<double>{
                spacing_side(shorthand, Box::Top).number(),
                spacing_side(shorthand, Box::Right).number(),
                spacing_side(shorthand, Box::Bottom).number(),
                spacing_side(shorthand, Box::Left).number(),
            };
        };

        CHECK_EQ(sides(one), std::vector<double>{1, 1, 1, 1});
        CHECK_EQ(sides(two), std::vector<double>{1, 2, 1, 2});
        CHECK_EQ(sides(three), std::vector<double>{1, 2, 3, 2});
        CHECK_EQ(sides(four), std::vector<double>{1, 2, 3, 4});

        // Another number of values: the whole value.
        const Value five = Value::List({one, one, one, one, one});
        CHECK_EQ(&spacing_side(five, Box::Left), &five);
    }
}
