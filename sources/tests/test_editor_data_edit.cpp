// Values of a JSON document edited in its text (data_edit.hpp).
#include <data_edit.hpp>

#include <doctest/doctest.h>

#include <string>

using namespace editor;

// --------------------------------------------------------------------------
TEST_CASE("parse_data: kinds, paths and ranges")
{
    const std::string text = "{ \"a\\\"b\" : [ 1.5e3, \"x, \\\\\", {} ],\n  \"c\": { \"d\": null, \"e\": true } }";
    const auto root = parse_data(text);
    REQUIRE(root.has_value());
    REQUIRE_EQ(root->children.size(), 2);
    const DataValue& array = root->children[0];
    CHECK_EQ(array.name, "a\"b");
    REQUIRE_EQ(array.children.size(), 3);
    const auto written = [&](const DataValue& value) { return text.substr(value.range.begin, value.range.end - value.range.begin); };
    CHECK_EQ(written(array.children[0]), "1.5e3");
    CHECK_EQ(array.children[0].kind, DataValue::Kind::Number);
    CHECK_EQ(json_content(written(array.children[1])), "x, \\");
    CHECK_EQ(array.children[2].path, "a\"b[2]");
    const DataValue& object = root->children[1];
    CHECK_EQ(written(object), "{ \"d\": null, \"e\": true }");
    CHECK_EQ(object.children[1].path, "c.e");
    CHECK_EQ(text.substr(object.children[1].member.begin, 4), "\"e\":");
    CHECK_EQ(object.children[0].kind, DataValue::Kind::Null);

    CHECK_FALSE(parse_data("{ \"a\": }").has_value());
    CHECK_FALSE(parse_data("").has_value());
    CHECK_EQ(parse_data("\xEF\xBB\xBF[1]").value().children.size(), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("json_string: what a string needs")
{
    CHECK_EQ(json_string("a \"b\"\n\\"), "\"a \\\"b\\\"\\n\\\\\"");
    CHECK_EQ(json_content(json_string("caf\xC3\xA9")), "caf\xC3\xA9");
}

// --------------------------------------------------------------------------
TEST_CASE("with_member, without_member: written like the others")
{
    const auto add = [](const std::string& text) { return with_member(text, parse_data(text).value(), "k", "0"); };
    CHECK_EQ(add("[1, 2]"), "[1, 2, 0]");
    CHECK_EQ(add("[1,2]"), "[1,2,0]");
    CHECK_EQ(add("[1]"), "[1, 0]");
    CHECK_EQ(add("[]"), "[0]");
    CHECK_EQ(add("{}"), "{ \"k\": 0 }");
    CHECK_EQ(add("{\r\n  \"a\": 1\r\n}"), "{\r\n  \"a\": 1,\r\n  \"k\": 0\r\n}");

    const auto remove = [](const std::string& text, const std::size_t index) {
        return without_member(text, parse_data(text).value(), index);
    };
    CHECK_EQ(remove("[1, 2, 3]", 0), "[2, 3]");
    CHECK_EQ(remove("[1, 2, 3]", 1), "[1, 3]");
    CHECK_EQ(remove("[1, 2, 3]", 2), "[1, 2]");
    CHECK_EQ(remove("{\n  \"a\": 1,\n  \"b\": 2\n}", 1), "{\n  \"a\": 1\n}");
    CHECK_EQ(remove("[ 1 ]", 0), "[]");
}
