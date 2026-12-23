// Properties of a node read and written in its text (property_edit.hpp).
#include <property_edit.hpp>

#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

using namespace editor;

namespace {

// --------------------------------------------------------------------------
// Text whose edited node is the first one that starts with `start`.
// --------------------------------------------------------------------------
struct Text
{
    SourceText source;
    sle::ast::Document document;
    std::optional<PropertyBlock> block;

    explicit Text(const std::string& text, const std::string& start = "Row") : source("test", text)
    {
        std::vector<sle::Diagnostic> diagnostics;
        REQUIRE(sle::parse_document(text, "test", document, diagnostics));
        block = block_at(document, source, {.begin = text.find(start)});
        REQUIRE(block.has_value());
    }

    [[nodiscard]] std::string set(const std::string& name, const std::string& value) const
    {
        return edited(source.text(), set_property(source, *block, name, value));
    }

    [[nodiscard]] std::string remove(const std::string& name) const
    {
        const auto edit = remove_property(source, *block, name);

        return edit ? edited(source.text(), *edit) : "not written";
    }
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("node_at: at any level, in the components, the loops and the conditions")
{
    const std::string text = "component Card() { Column { Label {} } }\n"
                             "Row #main { for $x in $list { Icon {} } if $a { Button {} } else { Toggle {} } }\n";
    const Text parsed(text);
    for (const std::string type : {"Label", "Row", "Icon", "Button", "Toggle"}) {
        const auto* node = node_at(parsed.document, parsed.source, text.find(type));
        REQUIRE_NE(node, nullptr);
        CHECK_EQ(node->type, type);
    }
    CHECK_EQ(node_at(parsed.document, parsed.source, 1), nullptr);
}

// --------------------------------------------------------------------------
TEST_CASE("block_properties: written ones in their order, then parameters and those of the type")
{
    const Text text("Row { width: 10px; gap: 1px 2px ; width: ($a * 2); Label { height: 3px; } if $a { zoom: 2; } title: \"a;}}\"; }");
    const auto properties = block_properties(*text.block, text.source, "Row", {"title", "subtitle"});
    REQUIRE_GT(properties.size(), 4);
    CHECK_EQ(properties[0].name, "gap");
    CHECK_EQ(properties[0].value, "1px 2px");
    CHECK_EQ(properties[1].name, "width");
    CHECK_EQ(properties[1].value, "($a * 2)");   // the one that counts
    CHECK_EQ(properties[2].value, "\"a;}}\"");
    CHECK(properties[2].parameter);
    CHECK_EQ(properties[3].name, "subtitle");
    CHECK_FALSE(properties[3].written);

    // Each once; neither those of the child nor those of the `if`.
    CHECK_EQ(std::ranges::count(properties, "width", &NodeProperty::name), 1);
    for (const std::string name : {"height", "zoom"}) {
        const auto property = std::ranges::find(properties, name, &NodeProperty::name);
        REQUIRE(property != properties.end());
        CHECK_FALSE(property->written);
    }
    const auto align = std::ranges::find(properties, "align", &NodeProperty::name);
    REQUIRE(align != properties.end());
    CHECK_EQ(align->kind, sle::PropKind::Enum);
    CHECK_NE(std::ranges::find(align->keywords, "center"), align->keywords.end());
}

// --------------------------------------------------------------------------
TEST_CASE("value_error: what would leave the property")
{
    for (const std::string value : {"12px", "\"a; {b} // c\"", "\"\\\"}\"", "($a / 2)", "image(\"a.png\") / cover"}) {
        CHECK_EQ(value_error(value), "");
    }
    for (const std::string value : {"1px; gap: 2px", "1px } Row {", "1px // width", "\"a", "\"a\\\""}) {
        CHECK_NE(value_error(value), "");
    }
}

// --------------------------------------------------------------------------
TEST_CASE("set_property: value replaced, comments and spaces kept")
{
    CHECK_EQ(Text("Row { width:  10px ;   // width\n}").set("width", "2px"), "Row { width:  2px ;   // width\n}");
    CHECK_EQ(Text("Row { width: 1px; width: 2px; }").set("width", "3px"), "Row { width: 1px; width: 3px; }");
}

// --------------------------------------------------------------------------
TEST_CASE("set_property: added in the style of the block")
{
    // After the last property or `use`, on its own line, after its comment.
    CHECK_EQ(Text("Row {\n    width: 1px;   // w\n    Label {}\n}").set("gap", "2px"),
             "Row {\n    width: 1px;   // w\n    gap: 2px;\n    Label {}\n}");
    CHECK_EQ(Text("Row {\n    width: 1px;\n    use panel;\n}").set("gap", "2px"),
             "Row {\n    width: 1px;\n    use panel;\n    gap: 2px;\n}");
    CHECK_EQ(Text("Row {\r\n  width: 1px;\r\n}").set("gap", "2px"), "Row {\r\n  width: 1px;\r\n  gap: 2px;\r\n}");

    // On the same line.
    CHECK_EQ(Text("Row { width: 1px; Label {} }").set("gap", "2px"), "Row { width: 1px; gap: 2px; Label {} }");
    CHECK_EQ(Text("Row { width: 1px; }").set("gap", "2px"), "Row { width: 1px; gap: 2px; }");

    // First property.
    CHECK_EQ(Text("Row {}").set("gap", "2px"), "Row { gap: 2px; }");
    CHECK_EQ(Text("Row { Label {} }").set("gap", "2px"), "Row { gap: 2px; Label {} }");
    CHECK_EQ(Text("  Row {   // r\n  }").set("gap", "2px"), "  Row {   // r\n      gap: 2px;\n  }");
    CHECK_EQ(Text("Row {\n\n  Label {}\n}").set("gap", "2px"), "Row {\n  gap: 2px;\n\n  Label {}\n}");
}

// --------------------------------------------------------------------------
TEST_CASE("remove_property: with its line if it is alone, the comments kept")
{
    CHECK_EQ(Text("Row {\n    width: 1px;\n    gap: 2px;\n}").remove("width"), "Row {\n    gap: 2px;\n}");
    CHECK_EQ(Text("Row {\n    gap: 1px\n        2px;\n}").remove("gap"), "Row {\n}");
    CHECK_EQ(Text("Row {\n    gap: 2px; // g\n}").remove("gap"), "Row {\n     // g\n}");
    CHECK_EQ(Text("Row { width: 1px; gap: 2px; }").remove("width"), "Row { gap: 2px; }");
    CHECK_EQ(Text("Row { gap: 2px; }").remove("gap"), "Row { }");
    CHECK_EQ(Text("Row { gap: 2px; }").remove("width"), "not written");
}

// --------------------------------------------------------------------------
TEST_CASE("with_number: unit kept, rounded")
{
    CHECK_EQ(with_number("12px", 14.6), "15px");
    CHECK_EQ(with_number("1dpx", 2.2), "2dpx");
    CHECK_EQ(with_number("50%", 12.4), "12%");
    CHECK_EQ(with_number("1.5em", 1.26), "1.3em");
    CHECK_EQ(with_number("-3", 0.5), "0.5");
    CHECK_EQ(with_number("auto", 1), "auto");
}

// --------------------------------------------------------------------------
TEST_CASE("allows_negative: positions, margins and plain numbers")
{
    const auto allowed = [](const std::string& name, const sle::PropKind kind) {
        NodeProperty property;
        property.name = name;
        property.kind = kind;
        return allows_negative(property);
    };
    CHECK(allowed("x", sle::PropKind::Length));
    CHECK(allowed("margin-left", sle::PropKind::Length));
    CHECK(allowed("value", sle::PropKind::Number));
    CHECK_FALSE(allowed("gap", sle::PropKind::Length));
    CHECK_FALSE(allowed("width", sle::PropKind::Size));
}

// --------------------------------------------------------------------------
TEST_CASE("block_at: styles and state blocks, several blocks of a state as a whole")
{
    const Text text("style dense { gap: 4px; :hover { gap: 5px; } }\nRow { use dense; padding: 2px; :hover { color: #ff0000; } :hover { "
                    "gap: 1px; } }\n");
    const std::size_t style = 0;
    const std::size_t row = text.source.text().find("Row");
    const auto count = [&](const std::size_t begin, const sle::NodeState state) {
        const auto block = block_at(text.document, text.source, {.begin = begin, .state = state});
        return block ? static_cast<int>(block->properties.size()) : -1;
    };
    CHECK_EQ(count(style, sle::NodeState::None), 1);
    CHECK_EQ(count(style, sle::NodeState::Hover), 1);
    CHECK_EQ(count(style, sle::NodeState::Pressed), -1);
    CHECK_EQ(count(row, sle::NodeState::None), 1);
    CHECK_EQ(count(row, sle::NodeState::Hover), 2);
    CHECK_EQ(count(5, sle::NodeState::None), -1);
}

// --------------------------------------------------------------------------
TEST_CASE("with_properties: state block added with its first property, removed with its last one")
{
    const auto with = [](const std::string& text, const std::string& name, const std::string& value) {
        return with_properties(SourceText("test", text), {.begin = 0, .state = sle::NodeState::Hover}, {{.name = name, .value = value}});
    };
    CHECK_EQ(with("Row { gap: 1px; }", "gap", "2px"), "Row { gap: 1px; :hover { gap: 2px; } }");
    CHECK_EQ(with("Row {}", "gap", "2px"), "Row { :hover { gap: 2px; } }");
    CHECK_EQ(with("Row {\n    gap: 1px;\n    Label {}\n}\n", "gap", "2px"),
             "Row {\n    gap: 1px;\n    :hover { gap: 2px; }\n    Label {}\n}\n");
    CHECK_EQ(with("Row { :hover { gap: 2px; } }", "gap", "3px"), "Row { :hover { gap: 3px; } }");
    CHECK_EQ(with("Row { :hover { gap: 2px; } }", "color", "#ffffff"), "Row { :hover { gap: 2px; color: #ffffff; } }");

    // Removed.
    CHECK_EQ(with("Row { gap: 1px; :hover { gap: 2px; } }", "gap", ""), "Row { gap: 1px; }");
    CHECK_EQ(with("Row { :hover { use a; gap: 2px; } }", "gap", ""), "Row { :hover { use a; } }");
    CHECK_EQ(with("Row { gap: 1px; }", "gap", ""), "Row { gap: 1px; }");
}
