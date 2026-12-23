// Edited files of the editor (document.hpp): loading, reading again, edits of the properties, undo, saving.
#include "editor_files.hpp"

#include <document.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using editor::Document;
using editor::EditedBlock;
using editor::test::Drawn;
using editor::test::Files;
using editor::test::options_of;

// --------------------------------------------------------------------------
TEST_CASE("Document: imports with the same name, files read again, drawing kept on an error")
{
    Files files("sle-test-editor-document");
    files.write("shared/main.layout", "Row #foot { height: 10px; }\n");
    const fs::path layout = files.write("main.layout", "import \"shared/main.layout\";\nColumn #main { Row #foot; }\n");
    const auto options = options_of(layout);
    demo::Host host(options, demo::load_fonts(options, {}));
    editor::Document document(host, options);
    REQUIRE(document.drawable());
    CHECK_FALSE(document.outdated());

    // Two files, two names.
    REQUIRE_EQ(document.sources().size(), 2);
    CHECK_EQ(document.sources()[0].name(), "main.layout");
    CHECK_NE(document.sources()[1].name(), "main.layout");
    CHECK(document.sources()[1].name().ends_with("shared/main.layout"));
    CHECK_FALSE(document.reload_if_changed());

    // Imported file changed, with an error: its new text, and still something to draw.
    files.write("shared/main.layout", "Row #foot { height: }\n");
    CHECK(document.reload_if_changed());
    CHECK(document.outdated());
    CHECK(document.drawable());
    CHECK_EQ(document.sources()[1].text(), "Row #foot { height: }\n");

    // Corrected.
    files.write("shared/main.layout", "Row #foot { height: 20px; }\n");
    CHECK(document.reload_if_changed());
    CHECK_FALSE(document.outdated());

    // Data document created, incorrect then correct.
    files.write("main.json", "{ oops");
    CHECK(document.reload_if_changed());
    CHECK_FALSE(document.data_error().empty());
    CHECK(document.outdated());
    files.write("main.json", "{}");
    CHECK(document.reload_if_changed());
    CHECK(document.data_error().empty());
    CHECK_FALSE(document.outdated());
}

// --------------------------------------------------------------------------
TEST_CASE("Document: property written, rejected, removed, undone")
{
    Files files("sle-test-editor-document");
    const std::string text = "Column #main {\n    // kept\n    gap: 2px;\n    Label { text: \"a\"; }\n}\n";
    Drawn drawn(files.write("main.layout", text));
    editor::Document& document = drawn.document;
    CHECK(document.selected_properties().empty());
    CHECK_NE(document.set_property("gap", "4px"), "");   // no node

    document.select("main");
    REQUIRE_FALSE(document.selected_properties().empty());
    CHECK_EQ(document.selected_properties()[0].value, "2px");
    CHECK_EQ(document.set_property("gap", "4px"), "");
    CHECK_EQ(document.selected_properties()[0].value, "4px");
    CHECK(document.unsaved());
    CHECK_EQ(files.read("main.layout"), text);   // not before save()

    // Rejected by the engine, or by its syntax: nothing changes.
    CHECK_NE(document.set_property("gap", "red"), "");
    CHECK_NE(document.set_property("gap", "1px; width: 2px"), "");
    CHECK_FALSE(document.outdated());
    CHECK_EQ(document.selected_properties()[0].value, "4px");

    // Removed, in another frame.
    document.seal_history();
    CHECK_EQ(document.set_property("gap", ""), "");
    CHECK_EQ(document.sources()[0].text(), "Column #main {\n    // kept\n    Label { text: \"a\"; }\n}\n");

    // Undone up to the text of the file.
    document.undo();
    document.undo();
    CHECK_FALSE(document.history().can_undo());
    CHECK_EQ(document.sources()[0].text(), text);
    CHECK_FALSE(document.unsaved());
    document.redo();
    CHECK_EQ(document.selected_properties()[0].value, "4px");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: node of an imported file, parameters of a component, saving")
{
    Files files("sle-test-editor-document");
    const std::string shared = "component Card($title) { Row { Label { text: $title; } } }\nRow #foot { Card { title: \"a\"; } }\n";
    files.write("shared/cards.layout", shared);
    const std::string main = "import \"shared/cards.layout\";\nColumn #main { Row #foot; }\n";
    Drawn drawn(files.write("main.layout", main));
    editor::Document& document = drawn.document;

    // The parameter is that of the instance, the other properties those of its root.
    document.select("main/foot/card0");
    const auto properties = document.selected_properties();
    REQUIRE_FALSE(properties.empty());
    CHECK_EQ(properties[0].name, "title");
    CHECK(properties[0].parameter);
    CHECK_NE(std::ranges::find(properties, "gap", &editor::NodeProperty::name), properties.end());
    CHECK_EQ(document.set_property("title", "\"b\""), "");
    CHECK_FALSE(document.unsaved(document.sources()[0]));
    CHECK(document.unsaved(document.sources()[1]));

    CHECK(document.save());
    CHECK_FALSE(document.unsaved());
    CHECK_EQ(files.read("main.layout"), main);
    CHECK_NE(files.read("shared/cards.layout").find("title: \"b\""), std::string::npos);

    // Undone after the saving: to be saved again.
    document.undo();
    CHECK(document.unsaved());
    CHECK_EQ(document.sources()[1].text(), shared);
}

// --------------------------------------------------------------------------
TEST_CASE("Document: file changed on disk with an edit not saved, nothing is lost")
{
    Files files("sle-test-editor-document");
    Drawn drawn(files.write("main.layout", "Column #main { gap: 2px; }\n"));
    editor::Document& document = drawn.document;
    document.select("main");
    REQUIRE_EQ(document.set_property("gap", "4px"), "");

    // The saving does not overwrite the other change, which replaces the edit.
    const std::string other = "Column #main { gap: 8px; }\n";
    files.write("main.layout", other);
    CHECK_FALSE(document.save());
    CHECK_FALSE(document.message().empty());
    CHECK_EQ(files.read("main.layout"), other);
    CHECK_EQ(document.sources()[0].text(), other);

    // The edit is one undo away.
    document.undo();
    CHECK_EQ(document.sources()[0].text(), "Column #main { gap: 4px; }\n");
    CHECK(document.unsaved());
    CHECK(document.save());
    CHECK_EQ(files.read("main.layout"), "Column #main { gap: 4px; }\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: nodes added, moved, duplicated and removed, the selection follows them")
{
    Files files("sle-test-editor-document");
    const std::string text = "Column #main {\n    Label { text: \"a\"; }\n    Row #bar;\n}\n\nRow #bar {\n}\n";
    Drawn drawn(files.write("main.layout", text));
    editor::Document& document = drawn.document;
    const auto selected = [&] {
        drawn.draw();
        return document.selected() ? document.selected()->box.path : std::string();
    };

    CHECK(document.add("Label { text: \"b\"; }", "main/label0", editor::Place::Before));
    CHECK_FALSE(document.nodes_current());
    CHECK_FALSE(document.remove("main/label0"));   // not drawn again yet
    CHECK_EQ(selected(), "main/label0");
    CHECK(document.move("main/label0", "main/bar", editor::Place::Inside));
    CHECK_EQ(selected(), "main/bar/label0");
    CHECK_EQ(document.sources()[0].text(),
             "Column #main {\n    Label { text: \"a\"; }\n    Row #bar;\n}\n\nRow #bar {\n    Label { text: \"b\"; }\n}\n");

    // A node written apart is copied in place.
    CHECK(document.duplicate("main/bar"));
    CHECK_EQ(selected(), "main/bar-2");
    CHECK(document.shift("main/bar-2", editor::Direction::Up));
    CHECK_EQ(selected(), "main/bar-2");
    CHECK(document.remove("main/bar"));
    CHECK_EQ(selected(), "main");
    CHECK_EQ(document.sources()[0].text(),
             "Column #main {\n    Label { text: \"a\"; }\n    Row #bar-2 {\n        Label { text: \"b\"; }\n    }\n}\n\n");

    // Each one undone alone, with its selection.
    document.undo();
    CHECK_EQ(selected(), "main/bar-2");
    for (int count = 0; count < 4; ++count) {
        document.undo();
    }
    CHECK_EQ(document.sources()[0].text(), text);
    CHECK_FALSE(document.history().can_undo());
    CHECK_FALSE(document.unsaved());
    selected();
    document.redo();
    CHECK_EQ(selected(), "main/label0");
    document.redo();
    CHECK_EQ(selected(), "main/bar/label0");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: structure refused, nothing changes")
{
    Files files("sle-test-editor-document");
    const std::string text = "component Card($title) {\n    Row {\n        Label { text: $title; }\n    }\n}\n"
                             "Column #main {\n    Card { title: \"a\"; }\n    Row #bar { Icon {} }\n}\n";
    Drawn drawn(files.write("main.layout", text));
    editor::Document& document = drawn.document;
    const auto refused = [&](const bool done) {
        CHECK_FALSE(done);
        CHECK_FALSE(document.message().empty());
        CHECK_EQ(document.sources()[0].text(), text);
        drawn.draw();
    };
    CHECK_EQ(document.components(), std::vector<std::string>{"Card"});

    refused(document.remove("main"));
    refused(document.duplicate("main"));
    refused(document.add("Label {}", "main", editor::Place::After));
    refused(document.add("Label {}", "main/card0", editor::Place::Inside));       // written in the component
    refused(document.add("Label {}", "main/bar/icon0", editor::Place::Inside));   // no children
    refused(document.add("MenuItem {}", "main/bar", editor::Place::Inside));
    refused(document.add("hello", "main/bar", editor::Place::Inside));
    refused(document.add("Unknown {}", "main/bar", editor::Place::Inside));           // by the engine
    CHECK_FALSE(document.move("main/bar", "main/bar/icon0", editor::Place::After));   // in itself
    CHECK_FALSE(document.history().can_undo());

    // A component is added like a type.
    CHECK(document.add("Card {}", "main/bar", editor::Place::Inside));
}

// --------------------------------------------------------------------------
TEST_CASE("Document: node moved from a file to another, undone at once")
{
    Files files("sle-test-editor-document");
    const std::string shared = "Row #foot {}\n";
    files.write("shared/foot.layout", shared);
    const std::string main = "import \"shared/foot.layout\";\nColumn #main {\n    Icon {}\n    Row #foot;\n}\n";
    Drawn drawn(files.write("main.layout", main));
    editor::Document& document = drawn.document;

    CHECK(document.move("main/icon0", "main/foot", editor::Place::Inside));
    drawn.draw();
    REQUIRE_NE(document.selected(), nullptr);
    CHECK_EQ(document.selected()->box.path, "main/foot/icon0");
    CHECK(document.save());
    CHECK_EQ(files.read("main.layout"), "import \"shared/foot.layout\";\nColumn #main {\n    Row #foot;\n}\n");
    CHECK_EQ(files.read("shared/foot.layout"), "Row #foot {\n    Icon {}\n}\n");

    document.undo();
    CHECK_EQ(document.sources()[0].text(), main);
    CHECK_EQ(document.sources()[1].text(), shared);
}

// --------------------------------------------------------------------------
TEST_CASE("Document: states and styles edited through the selected node")
{
    Files files("sle-test-editor-document");
    const std::string start = "style dense { gap: 4px; }\nstyle Label { color: #ff0000; }\n"
                              "Column #main { Row #bar { use dense; padding: 2px; Label #text { text: \"t\"; } } }\n";
    Drawn drawn(files.write("main.layout", start));
    Document& document = drawn.document;
    const auto text = [&] { return document.sources()[0].text(); };
    document.select("main/bar");
    CHECK_EQ(document.styles(), std::vector<std::string>{"dense"});
    CHECK_EQ(document.selected_styles(), std::vector<std::string>{"dense"});
    CHECK_FALSE(document.has_type_style());

    // State of the node, then property of its style.
    const EditedBlock hover{.style = {}, .state = sle::NodeState::Hover};
    CHECK_FALSE(document.selected_states("").front().written);
    CHECK_FALSE(document.selected_properties(hover).front().written);
    CHECK_EQ(document.set_property("background", "#00ff00", hover), "");
    CHECK_NE(text().find("padding: 2px; :hover { background: #00ff00; } Label"), std::string::npos);
    CHECK_EQ(document.history().undo_label(), "bar:hover: background");
    CHECK(document.selected_states("").front().written);
    CHECK_EQ(document.set_property("gap", "6px", {.style = "dense"}), "");
    CHECK(text().starts_with("style dense { gap: 6px; }"));
    CHECK_NE(document.set_property("text", "\"no\"", {.style = "dense"}), "");
    drawn.draw();

    // Use removed, unknown style of the block.
    CHECK_EQ(document.use_style("dense", false), "");
    CHECK_NE(text().find("Row #bar { padding: 2px;"), std::string::npos);
    CHECK(document.selected_properties({.style = "absent"}).empty());
    drawn.draw();
    document.select("main/bar/text");
    CHECK(document.has_type_style());
    CHECK_EQ(document.selected_properties({.style = "Label"}).front().value, "#ff0000");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: new style and new component, undone at once")
{
    Files files("sle-test-editor-document");
    Drawn drawn(files.write(
        "main.layout",
        "Column #main {\n    $n = 4px;\n    Row #bar { gap: 3px; padding: $n; tooltip: \"t\"; Label { text: \"{$n}\"; } }\n}\n"));
    Document& document = drawn.document;
    const std::string before = document.sources()[0].text();
    document.select("main/bar");

    // Neither what reads a local variable nor, by default, the content.
    const auto properties = document.style_properties();
    REQUIRE_EQ(properties.size(), 2);
    CHECK_EQ(properties[0].name, "gap");
    CHECK(properties[0].chosen);
    CHECK_EQ(properties[1].name, "tooltip");
    CHECK_FALSE(properties[1].chosen);
    CHECK(document.can_name_style("dense"));
    CHECK(document.extract_style("dense", {"gap"}));
    CHECK_FALSE(document.can_name_style("dense"));
    drawn.draw();
    CHECK_EQ(document.style_place("dense").value().line, 1);
    REQUIRE_NE(document.selected(), nullptr);
    CHECK_EQ(document.selected()->box.path, "main/bar");
    CHECK_EQ(document.selected_styles(), std::vector<std::string>{"dense"});
    document.undo();
    drawn.draw();
    CHECK_EQ(document.sources()[0].text(), before);

    // Component: same drawing, instance selected.
    const sle::Rect rect = document.selected()->box.rect;
    CHECK(document.extract_component("main/bar", "Bar"));
    drawn.draw();
    REQUIRE_NE(document.selected(), nullptr);
    CHECK_EQ(document.selected()->box.path, "main/bar");
    CHECK_EQ(document.selected()->box.rect.h, rect.h);
    CHECK(document.is_instance(*document.selected()));
    CHECK_EQ(document.component_place(*document.selected()).value().line, 1);
    CHECK_FALSE(document.can_name_component("Bar"));

    // Wrapped.
    CHECK(document.wrap("main/bar", "Stack"));
    drawn.draw();
    CHECK_EQ(document.selected()->box.type, "Stack");
    CHECK_FALSE(document.wrap("main", "Row"));
    document.undo();
    document.undo();
    CHECK_EQ(document.sources()[0].text(), before);
}

// --------------------------------------------------------------------------
TEST_CASE("Document: data edited, refused, undone, saved, read again")
{
    Files files("sle-test-editor-document");
    files.write("main.json", "{ \"title\": \"One\" }\n");
    Drawn drawn(files.write("main.layout", "Column #main { Label { text: $title; } }\n"));
    Document& document = drawn.document;
    CHECK_EQ(document.data_text(), "{ \"title\": \"One\" }\n");
    CHECK_EQ(document.set_data("{ \"title\": \"Two\" }\n", "data title"), "");
    CHECK_EQ(drawn.host.data()["title"], "Two");
    CHECK(document.unsaved_data());
    CHECK(document.unsaved());

    // A missing variable, then an incorrect text.
    CHECK_NE(document.set_data("{}", "remove title"), "");
    CHECK_NE(document.set_data("{", "typed"), "");
    CHECK_EQ(drawn.host.data()["title"], "Two");
    document.undo();
    CHECK_EQ(drawn.host.data()["title"], "One");
    CHECK_FALSE(document.unsaved());
    document.redo();
    CHECK(document.save());
    CHECK_EQ(files.read("main.json"), "{ \"title\": \"Two\" }\n");
    CHECK_FALSE(document.unsaved_data());

    // Changed by another program.
    files.write("main.json", "{ \"title\": \"Three\" }\n");
    document.reload();
    CHECK_EQ(document.data_text(), "{ \"title\": \"Three\" }\n");
    CHECK_EQ(drawn.host.data()["title"], "Three");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: no data document")
{
    Files files("sle-test-editor-document");
    Drawn drawn(files.write("main.layout", "Column #main {}\n"));
    CHECK(drawn.document.data_text().empty());
    CHECK_FALSE(drawn.document.unsaved_data());

    // Created later.
    files.write("main.json", "{ \"a\": 1 }");
    CHECK(drawn.document.reload_if_changed());
    CHECK_EQ(drawn.document.data_text(), "{ \"a\": 1 }");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: data document created, undone, saved, then its file removed")
{
    Files files("sle-test-editor-document");
    const auto layout = files.write("main.layout", "Column #main { Label { text: $title; } }\n");
    const auto data = layout.parent_path() / "main.json";
    Drawn drawn(layout);
    Document& document = drawn.document;
    CHECK_EQ(document.create_data(), "");
    CHECK_EQ(document.data_text(), "{\n  \"title\": \"title\"\n}\n");
    CHECK_EQ(drawn.host.data()["title"], "title");
    CHECK(document.unsaved_data());
    CHECK_FALSE(std::filesystem::exists(data));

    // Undone before the saving: nothing is written.
    document.undo();
    CHECK(document.data_text().empty());
    CHECK_FALSE(document.unsaved());
    CHECK(document.save());
    CHECK_FALSE(std::filesystem::exists(data));

    // Edited, saved, then all undone: the layout is loaded without data, and the file goes at the next saving.
    document.redo();
    CHECK_EQ(document.set_data("{ \"title\": \"One\" }\n", "data title"), "");
    CHECK_NE(document.set_data("", "typed"), "");
    CHECK(document.save());
    CHECK_EQ(files.read("main.json"), "{ \"title\": \"One\" }\n");
    CHECK_FALSE(document.unsaved());
    document.undo();
    document.undo();
    CHECK(document.data_text().empty());
    CHECK_FALSE(document.outdated());
    CHECK(document.unsaved());
    CHECK(std::filesystem::exists(data));
    CHECK(document.save());
    CHECK_FALSE(std::filesystem::exists(data));
    CHECK_FALSE(document.unsaved());
    document.redo();
    CHECK_FALSE(document.data_text().empty());
}

// --------------------------------------------------------------------------
TEST_CASE("Document: data document created here, and by another program before the saving")
{
    Files files("sle-test-editor-document");
    Drawn drawn(files.write("main.layout", "Column #main { Label { text: $title; } }\n"));
    REQUIRE_EQ(drawn.document.create_data(), "");
    files.write("main.json", "{ \"title\": \"Other\" }\n");
    CHECK_FALSE(drawn.document.save());
    CHECK_EQ(files.read("main.json"), "{ \"title\": \"Other\" }\n");
    CHECK_EQ(drawn.document.data_text(), "{ \"title\": \"Other\" }\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: key renamed in the data and in the layouts, in one edit")
{
    Files files("sle-test-editor-document");
    files.write("main.json", "{ \"title\": \"One\" }\n");
    files.write("part.layout", "component Head() { Label { text: $title; } }\n");
    Drawn drawn(files.write("main.layout", "import \"part.layout\";\nColumn #main { Head {} Label { text: \"{$title}\"; } }\n"));
    Document& document = drawn.document;
    const auto rename = [&](const std::string& key) {
        return document.rename_data(editor::parse_data(document.data_text()).value().children.front(), key);
    };
    CHECK_EQ(rename("name"), "");
    CHECK_EQ(drawn.host.data()["name"], "One");
    CHECK_EQ(document.history().undo_label(), "rename title");
    CHECK_FALSE(document.outdated());

    // Undone at once, then written.
    document.undo();
    CHECK_EQ(drawn.host.data()["title"], "One");
    CHECK_FALSE(document.unsaved());
    document.redo();
    CHECK(document.save());
    CHECK_EQ(files.read("main.json"), "{ \"name\": \"One\" }\n");
    CHECK_EQ(files.read("part.layout"), "component Head() { Label { text: $name; } }\n");
    CHECK_EQ(files.read("main.layout"), "import \"part.layout\";\nColumn #main { Head {} Label { text: \"{$name}\"; } }\n");
    CHECK_NE(rename("the name"), "");
}

// --------------------------------------------------------------------------
TEST_CASE("Document: each key of the examples of the project renamed, the layout still loaded with its data")
{
    // Copy of the examples: nothing is saved, but the project is not at stake.
    Files files("sle-test-editor-document");
    const std::filesystem::path folder = files.write("copy.txt", "").parent_path();
    std::filesystem::copy(SIMPLE_LAYOUT_EXAMPLES_DIR, folder, std::filesystem::copy_options::recursive);

    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() != ".json") {
            continue;
        }
        const std::string name = entry.path().stem().string();
        CAPTURE(name);
        Drawn drawn(folder / (name + ".layout"));
        Document& document = drawn.document;
        const std::string before = document.data_text();
        std::vector<editor::DataValue> values{editor::parse_data(before).value()};
        while (!values.empty()) {
            const editor::DataValue value = std::move(values.back());
            values.pop_back();
            values.insert(values.end(), value.children.begin(), value.children.end());
            if (value.key == editor::TextRange{}) {
                continue;
            }
            CAPTURE(value.path);
            CHECK_EQ(document.rename_data(value, "renamed_key"), "");
            CHECK_NE(document.data_text(), before);
            document.undo();
            CHECK_EQ(document.data_text(), before);
            ++count;
        }
    }
    CHECK_GT(count, 50);
}
