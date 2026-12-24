// Example data of a layout (data_template.hpp): variables found, their values by their use, then the examples of the project.
#include "recording_log.hpp"

#include <data_template.hpp>

#include <sle/engine.hpp>
#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

using nlohmann::json;

namespace {

// --------------------------------------------------------------------------
// Template of a single text, which the strict check of the engine then accepts.
// --------------------------------------------------------------------------
json template_of(const std::string& text)
{
    sle::ast::Document document;
    std::vector<sle::Diagnostic> diagnostics;
    REQUIRE(sle::parse_document(text, "main.layout", document, diagnostics));
    const std::vector<std::reference_wrapper<const sle::ast::Document>> documents{std::cref(document)};
    json data = json::parse(editor::data_template(documents));

    const auto log = std::make_shared<sle::test::RecordingLog>();
    sle::Engine engine({}, log);
    engine.on("select", [](int) {});
    const bool loaded = engine.load_text(text, data);
    CHECK_MESSAGE(loaded, log->take_text());

    return data;
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("data_template: values by their use")
{
    CHECK_EQ(template_of("Column #main {}"), json::object());
    CHECK_EQ(template_of("Column #main { Label { text: $title; } Label { text: \"{$count} songs\"; } }"),
             json({{"title", "title"}, {"count", "count"}}));
    CHECK_EQ(template_of("Column #main { background: $tint; zoom: $alpha; align: $side; Toggle { value: $on; } }"),
             json({{"tint", "#808080"}, {"alpha", 1}, {"side", "start"}, {"on", true}}));
    CHECK_EQ(template_of("Column #main { width: ($size * 1px); if $a && !$b { gap: 1px; } if $view == \"list\" { gap: 2px; } }"),
             json({{"size", 1}, {"a", true}, {"b", true}, {"view", "list"}}));
}

// --------------------------------------------------------------------------
TEST_CASE("data_template: objects and arrays, through the variables and the components")
{
    CHECK_EQ(template_of("$song = $current;\nColumn #main { Label { text: $song.title; } Label { text: $song.artist.name; } }"),
             json({{"current", {{"title", "title"}, {"artist", {{"name", "name"}}}}}}));
    CHECK_EQ(template_of("component Line($item) { Label { text: $item.name; color: $item.tint; } }\n"
                         "Column #main { for $track, $i in $tracks { Line { item: $track; } } }"),
             json({{"tracks", {{{"name", "name"}, {"tint", "#808080"}}}}}));
    CHECK_EQ(template_of("Column #main { for $file in $files { Label { text: $file; on click: select($value); } } }").size(), 1);
    CHECK_EQ(template_of("Column #main { Label { text: $songs[$chosen].title; } Combo { items: $keys; value: $key; } }"),
             json({{"songs", {{{"title", "title"}}}}, {"chosen", 0}, {"keys", {"keys"}}, {"key", 0}}));

    // Component inside itself: a tree without children.
    CHECK_EQ(template_of("component Folder($folder) { Column { Label { text: $folder.name; }\n"
                         "    for $child in $folder.children { Folder { folder: $child; } } } }\n"
                         "Column #main { for $top in $folders { Folder { folder: $top; } } }"),
             json({{"folders", {{{"name", "name"}, {"children", json::array()}}}}}));
}

// --------------------------------------------------------------------------
TEST_CASE("data_template: scopes")
{
    // Declared, hidden, or replaced by a `??`: not in the document.
    CHECK_EQ(template_of("$pad = 4px;\nColumn #main { $name = \"a\"; gap: $pad; Label { text: $name; } Label { text: $hint ?? \"b\"; } }"),
             json::object());
    CHECK_EQ(template_of("$zoom = $zoom ?? 1.5;\nColumn #main { zoom: $zoom; }"), json::object());
    CHECK_EQ(template_of("Column #main { Label { text: $hint ?? \"b\"; } Label { text: $hint; } }"), json({{"hint", "b"}}));

    // Node written apart: it sees the scope of its reference.
    CHECK_EQ(template_of("Column #main { for $item in $items { Row #line; } }\nRow #line { Label { text: $item.name; } }"),
             json({{"items", {{{"name", "name"}}}}}));
}

// --------------------------------------------------------------------------
TEST_CASE("data_template: examples of the project, accepted by the engine")
{
    for (const std::string name :
         {"01-flex", "03-text", "04-components", "05-conditions", "06-repeat", "08-controls", "09-import", "10-player", "11-scroll"}) {
        CAPTURE(name);
        const std::filesystem::path path = std::filesystem::path(SIMPLE_LAYOUT_EXAMPLES_DIR) / (name + ".layout");

        // Files read, whatever the diagnostics on the fonts, the icons and the actions of the demo.
        const auto log = std::make_shared<sle::test::RecordingLog>();
        sle::Engine engine({}, log);
        engine.load_file(path);
        std::vector<sle::ast::Document> trees;
        for (const auto& file : engine.files()) {
            if (file.kind == sle::LoadedFile::Kind::Layout) {
                std::vector<sle::Diagnostic> ignored;
                sle::parse_document(file.text, file.name, trees.emplace_back(), ignored);
            }
        }
        const std::vector<std::reference_wrapper<const sle::ast::Document>> documents(trees.begin(), trees.end());
        const json data = json::parse(editor::data_template(documents));
        CHECK_FALSE(data.empty());

        // No variable nor field is missing in it, nor has another structure.
        log->take();
        engine.load_file(path, data);
        for (const sle::Diagnostic& diagnostic : log->take()) {
            CHECK_MESSAGE(diagnostic.message.find("data") == std::string::npos, diagnostic.to_string());
        }
    }
}
