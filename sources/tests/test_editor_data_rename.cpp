// Key of the data document renamed there and in the layouts (data_rename.hpp).
#include <data_rename.hpp>

#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace editor;

namespace {

// --------------------------------------------------------------------------
struct Renamed
{
    std::string layout;
    std::string data;
    std::string error;
};

// --------------------------------------------------------------------------
// Value at a path, `songs[1].title`.
// --------------------------------------------------------------------------
const DataValue* value_at(const DataValue& value, const std::string& path)
{
    for (const DataValue& child : value.children) {
        if (child.path == path) {
            return &child;
        }
        if (const DataValue* found = value_at(child, path)) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
Renamed renamed(const std::string& layout, const std::string& data, const std::string& path, const std::string& key)
{
    const SourceText source("main.layout", layout);
    sle::ast::Document tree;
    std::vector<sle::Diagnostic> diagnostics;
    REQUIRE(sle::parse_document(layout, "main.layout", tree, diagnostics));
    const std::vector<ParsedSource> sources{{
        .text = &source,
        .tree = &tree,
    }};
    const DataValue root = parse_data(data).value();
    const DataValue* member = value_at(root, path);
    REQUIRE_NE(member, nullptr);

    const DataRename rename = rename_data(sources, root, *member, key);
    const auto edits = rename.layouts.find("main.layout");

    return {
        .layout = edits != rename.layouts.end() ? edited(layout, edits->second) : layout,
        .data = edited(data, rename.data),
        .error = rename.error,
    };
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("rename_data: a variable, wherever it is written")
{
    const Renamed result =
        renamed("$big = $size;   // $size\n"
                "Column #main { Label { text: \"\\\"{$size} px {$sizes}\"; font: ui ($size * 1px); } Label { text: $big; } }",
                R"({ "size": 1, "sizes": 2 })", "size", "height");
    CHECK_EQ(result.error, "");
    CHECK_EQ(result.layout,
             "$big = $height;   // $size\n"
             "Column #main { Label { text: \"\\\"{$height} px {$sizes}\"; font: ui ($height * 1px); } Label { text: $big; } }");
    CHECK_EQ(result.data, R"({ "height": 1, "sizes": 2 })");
}

// --------------------------------------------------------------------------
TEST_CASE("rename_data: a field through a loop and a component, in all the items")
{
    const Renamed result = renamed("component Line($item) { Label { text: $item.name; color: $item[\"tint\"]; } }\n"
                                   "Column #main { for $x in $xs { Line { item: $x; } } Label { text: $other.name; } }",
                                   R"({ "xs": [{ "name": 1, "tint": 2 }, { "name": 3 }], "other": { "name": 4 } })", "xs[1].name", "title");
    CHECK_EQ(result.error, "");
    CHECK_EQ(result.layout, "component Line($item) { Label { text: $item.title; color: $item[\"tint\"]; } }\n"
                            "Column #main { for $x in $xs { Line { item: $x; } } Label { text: $other.name; } }");
    CHECK_EQ(result.data, R"({ "xs": [{ "title": 1, "tint": 2 }, { "title": 3 }], "other": { "name": 4 } })");

    const Renamed quoted = renamed("Column #main { Label { text: $x[\"tint\"]; } }", R"({ "x": { "tint": 2 } })", "x.tint", "shade");
    CHECK_EQ(quoted.layout, "Column #main { Label { text: $x[\"shade\"]; } }");
}

// --------------------------------------------------------------------------
TEST_CASE("rename_data: a tree drawn by a component inside itself, at any depth")
{
    const std::string layout = "component F($f) { Column { Label { text: $f.name; } for $c in $f.items { F { f: $c; } } } }\n"
                               "Column #main { F { f: $root; } }";
    const std::string data = R"({ "root": { "name": 1, "items": [{ "name": 2, "items": [{ "name": 3, "items": [] }] }] } })";
    const Renamed name = renamed(layout, data, "root.items[0].items[0].name", "label");
    CHECK_EQ(name.error, "");
    CHECK_EQ(name.data, R"({ "root": { "label": 1, "items": [{ "label": 2, "items": [{ "label": 3, "items": [] }] }] } })");
    CHECK_NE(name.layout.find("$f.label"), std::string::npos);

    const Renamed items = renamed(layout, data, "root.items", "children");
    CHECK_EQ(items.error, "");
    CHECK_EQ(items.data, R"({ "root": { "name": 1, "children": [{ "name": 2, "children": [{ "name": 3, "children": [] }] }] } })");
}

// --------------------------------------------------------------------------
TEST_CASE("rename_data: a key that nothing reads changes alone")
{
    const Renamed result =
        renamed("Column #main { for $x in $xs { Spacer {} } }", R"({ "xs": [{ "a": 1 }, { "a": 2 }] })", "xs[0].a", "any name");
    CHECK_EQ(result.error, "");
    CHECK_EQ(result.data, R"({ "xs": [{ "any name": 1 }, { "a": 2 }] })");
}

// --------------------------------------------------------------------------
TEST_CASE("rename_data: refused, without any edit")
{
    const auto error_of = [](const std::string& layout, const std::string& data, const std::string& path, const std::string& key) {
        const Renamed result = renamed(layout, data, path, key);
        CHECK_EQ(result.layout, layout);
        CHECK_EQ(result.data, data);
        return result.error;
    };

    const std::string title = "Column #main { Label { text: $title; } }";
    CHECK_EQ(error_of(title, R"({ "title": 1, "name": 2 })", "title", "name"), "the document already has a key name");
    CHECK_EQ(error_of(title, R"({ "title": 1 })", "title", "the title"),
             "main.layout:1: $title is read by the layout: the title is not a correct name there");

    // Hidden by a declaration, or already read.
    CHECK_EQ(error_of("Column #main { $name = 1; Label { text: $title; } }", R"({ "title": 1 })", "title", "name"),
             "the layout already has another $name");
    CHECK_EQ(error_of("Column #main { Label { text: $title; } Label { text: $name ?? 1; } }", R"({ "title": 1 })", "title", "name"),
             "the layout already reads name");

    // Text shared with something else.
    CHECK_EQ(error_of("Column #main { if $on { $title = 1; } Label { text: $title; } }", R"({ "title": 1, "on": true })", "title", "name"),
             "main.layout:1: $title is also declared by the layout");
    CHECK_EQ(error_of("component C($p) { Label { text: $p.n; } } Row #a { C { p: $u; } C { p: $v; } }",
                      R"({ "u": { "n": 1 }, "v": { "n": 2 } })", "u.n", "m"),
             "main.layout:1: .n also reads v.n");
}

// --------------------------------------------------------------------------
TEST_CASE("is_layout_name")
{
    CHECK(is_layout_name("song_2", true));
    CHECK_FALSE(is_layout_name("Song", true));
    CHECK(is_layout_name("Song-2", false));
    CHECK_FALSE(is_layout_name("song-2", true));
    CHECK_FALSE(is_layout_name("2", false));
    CHECK_FALSE(is_layout_name("", false));
}
