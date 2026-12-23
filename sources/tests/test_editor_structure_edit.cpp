// Nodes added, removed, moved and copied in the texts (structure_edit.hpp).
#include <structure_edit.hpp>

#include <sle/engine.hpp>
#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <list>
#include <map>
#include <string>
#include <vector>

using namespace editor;

namespace {

// --------------------------------------------------------------------------
// Files of a layout, "main" first; a node is given by the start of its statement, in the first file that has it.
// --------------------------------------------------------------------------
struct Files
{
    std::list<SourceText> texts;
    std::list<sle::ast::Document> trees;
    std::vector<ParsedSource> parsed;

    explicit Files(const std::string& main, const std::string& other = "")
    {
        for (const auto& [name, text] : {std::pair("main", main), std::pair("other", other)}) {
            std::vector<sle::Diagnostic> diagnostics;
            const SourceText& source = texts.emplace_back(name, text);
            REQUIRE(sle::parse_document(text, name, trees.emplace_back(), diagnostics));
            parsed.push_back({
                .text = &source,
                .tree = &trees.back(),
            });
        }
    }

    [[nodiscard]] std::pair<std::string, std::size_t> at(const std::string& start) const
    {
        for (const SourceText& source : texts) {
            if (const auto begin = source.text().find(start); begin != std::string::npos) {
                return {source.name(), begin};
            }
        }
        FAIL("not found: ", start);

        return {};
    }

    // Texts once edited, one after the other; `selected`: start of the statement to select.
    [[nodiscard]] std::string with(const StructureEdit& edit, const std::string& selected = "") const
    {
        std::string result;
        for (const SourceText& source : texts) {
            std::vector<TextEdit> edits;
            for (const FileEdit& file_edit : edit.edits) {
                if (file_edit.file == source.name()) {
                    edits.push_back(file_edit.edit);
                }
            }
            const std::string text = edited(source.text(), edits);
            if (!selected.empty() && edit.file == source.name()) {
                CHECK_EQ(text.substr(edit.node, selected.size()), selected);
            }
            result += text;
        }

        return result;
    }

    [[nodiscard]] std::string insert(const std::string& text, const std::string& target, const Place place) const
    {
        const auto [file, begin] = at(target);
        return with(Structure(parsed).insert(text, file, begin, place), text.substr(0, 3));
    }
    [[nodiscard]] std::string remove(const std::string& node) const
    {
        const auto [file, begin] = at(node);
        return with(Structure(parsed).remove(file, begin));
    }
    [[nodiscard]] std::string copy(const std::string& node) const
    {
        const auto [file, begin] = at(node);
        return Structure(parsed).copy(file, begin);
    }
    [[nodiscard]] std::string move(const std::string& node, const std::string& target, const Place place) const
    {
        const auto [file, begin] = at(node);
        const auto [target_file, target_begin] = at(target);
        return with(Structure(parsed).move(file, begin, target_file, target_begin, place), node);
    }
    [[nodiscard]] std::string wrap(const std::string& node, const std::string& type) const
    {
        const auto [file, begin] = at(node);
        return with(Structure(parsed).wrap(file, begin, type), type + " {");
    }
    [[nodiscard]] std::string extract(const std::string& node, const std::string& component) const
    {
        const auto [file, begin] = at(node);
        return with(Structure(parsed).extract(file, begin, component), component);
    }
    [[nodiscard]] std::string shift(const std::string& node, const Direction direction) const
    {
        const auto [file, begin] = at(node);
        return with(Structure(parsed).shift(file, begin, direction), node);
    }
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("member_range: an `if` with all its `else`")
{
    const std::string condition = "if ($a) { Icon {} } // c\n else if ($b) { } else { Label { text: \"else {{\"; } }";
    const Files files("Row #main { " + condition + " Icon {} }");
    const auto* row = std::get_if<sle::ast::Node>(&files.trees.front().statements.front());
    REQUIRE_NE(row, nullptr);
    const TextRange range = member_range(files.texts.front(), row->body.front());
    CHECK_EQ(files.texts.front().text().substr(range.begin, range.end - range.begin), condition);
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::insert: in a node, beside it, with a free identifier")
{
    const Files files("Row #main {\n    gap: 1px;\n    Icon #a {}\n    on click: go();\n}\n");
    CHECK_EQ(files.insert("Label {}", "Row", Place::Inside),
             "Row #main {\n    gap: 1px;\n    Icon #a {}\n    on click: go();\n    Label {}\n}\n");
    CHECK_EQ(files.insert("Label {}", "Icon", Place::Before),
             "Row #main {\n    gap: 1px;\n    Label {}\n    Icon #a {}\n    on click: go();\n}\n");
    CHECK_EQ(files.insert("Label #a {}\n", "Icon", Place::After),
             "Row #main {\n    gap: 1px;\n    Icon #a {}\n    Label #a-2 {}\n    on click: go();\n}\n");
    CHECK_EQ(files.insert("Label {}", "Icon", Place::Inside),
             "Row #main {\n    gap: 1px;\n    Icon #a {\n        Label {}\n    }\n    on click: go();\n}\n");

    // Nothing beside a root.
    CHECK_EQ(files.insert("Label {}", "Row", Place::After), files.texts.front().text());
}

// --------------------------------------------------------------------------
TEST_CASE("Structure: node written apart, in another file")
{
    const Files files("Row #main {\n    Icon {}\n    Column #bar;   // bar\n    Label {}\n}\n",
                      "$x = 1;\n\n// The bar.\nColumn #bar {\n    Row #sub;\n}\n\nRow #sub { Icon { size: 1px; } }\n");

    // Removed with all its definitions, copied in one piece, moved by its reference.
    CHECK_EQ(files.remove("Column #bar {"), "Row #main {\n    Icon {}\n    Label {}\n}\n$x = 1;\n\n");
    CHECK_EQ(files.copy("Column #bar {"), "Column #bar {\n    Row #sub { Icon { size: 1px; } }\n}");
    CHECK_EQ(files.shift("Column #bar {", Direction::Up),
             "Row #main {\n    Column #bar;   // bar\n    Icon {}\n    Label {}\n}\n" + files.texts.back().text());
    CHECK_EQ(files.insert("Spacer {}", "Column #bar {", Place::After),
             "Row #main {\n    Icon {}\n    Column #bar;   // bar\n    Spacer {}\n    Label {}\n}\n" + files.texts.back().text());

    // From a file to the other.
    CHECK_EQ(files.move("Label", "Row #sub {", Place::Before),
             "Row #main {\n    Icon {}\n    Column #bar;   // bar\n}\n"
             "$x = 1;\n\n// The bar.\nColumn #bar {\n    Label {}\n    Row #sub;\n}\n\nRow #sub { Icon { size: 1px; } }\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::move: with its comments and the indentation of its new place")
{
    const Files files(
        "Row #main {\n    // i\n    Icon {\n        size: 1px;\n    }\n    Column {\n        Label {}\n    }\n    Spacer {}\n}\n");
    CHECK_EQ(files.move("Icon", "Label", Place::After), "Row #main {\n    Column {\n        Label {}\n        // i\n        Icon {\n       "
                                                        "     size: 1px;\n        }\n    }\n    Spacer {}\n}\n");
    CHECK_EQ(files.move("Label", "Icon", Place::Before),
             "Row #main {\n    Label {}\n    // i\n    Icon {\n        size: 1px;\n    }\n    Column {\n    }\n    Spacer {}\n}\n");
    CHECK_EQ(files.move("Spacer", "Row", Place::Inside), files.texts.front().text());   // already there
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::shift: past the nodes and the conditions, not the properties")
{
    const std::string text = "Row #main {\n    Icon {}\n    if ($a) {\n        Label {}\n    } else {\n        Button {}\n    }\n    gap: "
                             "1px;\n    Spacer {}\n}\n";
    const Files files(text);
    CHECK_EQ(files.shift("Spacer", Direction::Up), "Row #main {\n    Icon {}\n    Spacer {}\n    if ($a) {\n        Label {}\n    } else "
                                                   "{\n        Button {}\n    }\n    gap: 1px;\n}\n");
    CHECK_EQ(files.shift("Icon", Direction::Down), "Row #main {\n    if ($a) {\n        Label {}\n    } else {\n        Button {}\n    }\n "
                                                   "   Icon {}\n    gap: 1px;\n    Spacer {}\n}\n");

    // Ends of a block: a node does not leave its condition.
    CHECK_EQ(files.shift("Icon", Direction::Up), text);
    CHECK_EQ(files.shift("Spacer", Direction::Down), text);
    CHECK_EQ(files.shift("Label", Direction::Down), text);
}

// --------------------------------------------------------------------------
TEST_CASE("has_only_nodes: what can be pasted")
{
    CHECK(has_only_nodes("Label {}"));
    CHECK(has_only_nodes("// two\nLabel #a { text: \"a\"; }\nRow { Icon {} }"));
    for (const std::string text : {"", "hello", "gap: 1px;", "Label {", "$a = 1;", "Label {} style x { gap: 1px; }"}) {
        CHECK_FALSE(has_only_nodes(text));
    }
}

// --------------------------------------------------------------------------
TEST_CASE("free_id: first free number")
{
    const std::vector<std::string> used{"bar", "bar-2", "a-b"};
    CHECK_EQ(free_id("foo", used), "foo");
    CHECK_EQ(free_id("bar", used), "bar-3");
    CHECK_EQ(free_id("bar-2", used), "bar-3");
    CHECK_EQ(free_id("a-b", used), "a-b-2");
}

// --------------------------------------------------------------------------
// The engine has the last word: a node that it accepts is offered, and the new nodes are correct.
// --------------------------------------------------------------------------
TEST_CASE("allows_child, new_node: same rules as the engine")
{
    // Where each type can be written.
    const std::map<std::string, std::string> around = {
        {"Tab", "Tabs"},
        {"TreeItem", "Tree"},
        {"Menu", "ContextMenu"},
    };
    for (const std::string& parent : new_node_types()) {
        if (!takes_children(parent)) {
            continue;
        }
        for (const std::string& type : new_node_types()) {
            const std::string node = parent + " { " + new_node(type) + " }";
            const auto place = around.find(parent);
            const std::string placed = place != around.end() ? place->second + " { " + node + " }" : node;
            sle::Engine engine;
            const bool accepted = engine.load_text("Row #main { " + placed + " }");
            CHECK_MESSAGE(accepted == allows_child(parent, type), parent, " > ", type);
        }
    }
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::wrap: in the style of the node, a reference too")
{
    const Files files(
        "Column #main {\n    // Bar.\n    Row #bar {\n        gap: 1px;\n    }\n    Row #apart;\n    Row { Label #a {} Label #b {} }\n}\n"
        "Row #apart {}\n");
    CHECK_EQ(files.wrap("Row #bar", "Stack"),
             "Column #main {\n    // Bar.\n    Stack {\n        Row #bar {\n            gap: 1px;\n        }\n    }\n    Row #apart;\n"
             "    Row { Label #a {} Label #b {} }\n}\nRow #apart {}\n");
    CHECK_NE(files.wrap("Label #a", "Scroll").find("Row { Scroll { Label #a {} } Label #b {} }"), std::string::npos);
    CHECK_NE(files.wrap("Row #apart {", "Column").find("    Column {\n        Row #apart;\n    }\n"), std::string::npos);
    CHECK(Structure(files.parsed).wrap("main", 0, "Row").edits.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::extract: local variables and events become parameters")
{
    const Files files(
        "Column #main {\n    for $song, $i in $songs {\n        Row #line {\n            Label { text: \"{$i} {$song.title} {$total}\"; }\n"
        "        }\n    }\n}\n");
    CHECK_EQ(files.extract("Row #line", "Line"),
             "component Line($song, $i) {\n    Row {\n        Label { text: \"{$i} {$song.title} {$total}\"; }\n    }\n}\n\n"
             "Column #main {\n    for $song, $i in $songs {\n        Line #line { song: $song; i: $i; }\n    }\n}\n");

    // Event of the component around it.
    const Files nested(
        "component Bar($a, $b, event change) {\n    Row { Slider { value: $a; on change: trigger change($value); } }\n}\nRow { Bar {} }\n");
    CHECK_EQ(nested.extract("Slider", "Level"),
             "component Level($a, event change) {\n    Slider { value: $a; on change: trigger change($value); }\n}\n\n"
             "component Bar($a, $b, event change) {\n    Row { Level { a: $a; on change: trigger change($value); } }\n}\nRow { Bar {} }\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::extract: what is written apart goes into the component")
{
    const Files files("Column #main {\n    $pad = 2px;\n    Row #bar;\n}\n",
                      "Row #bar {\n    padding: $pad;\n    Label #title;\n}\n\nLabel #title {}\n");
    CHECK_EQ(files.extract("Row #bar {", "Bar"),
             "component Bar($pad) {\n    Row {\n        padding: $pad;\n        Label #title {}\n    }\n}\n\n"
             "Column #main {\n    $pad = 2px;\n    Bar #bar { pad: $pad; }\n}\n");
    CHECK(Structure(files.parsed).extract("main", 0, "Page").edits.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("Structure::locals: what is declared before, in the blocks around")
{
    const Files files(
        "Column #main {\n    $a = 1;\n    if $c { $b = 1; }\n    for $x in $xs { Label {} }\n    Row #bar {}\n    $z = 1;\n}\n");
    const auto [file, begin] = files.at("Row #bar");
    CHECK_EQ(Structure(files.parsed).locals(file, begin), std::vector<std::string>{"a", "b"});
    const auto [label_file, label] = files.at("Label");
    CHECK_EQ(Structure(files.parsed).locals(label_file, label), std::vector<std::string>{"a", "b", "x"});
}
