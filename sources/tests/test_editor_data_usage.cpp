// Values of the data document read by the layouts (data_usage.hpp): places and paths.
#include <data_usage.hpp>

#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

using namespace editor;

namespace {

// --------------------------------------------------------------------------
// Paths of the document read in a text, sorted: "column: path", for a text on one line.
// --------------------------------------------------------------------------
std::vector<std::string> readings_of(const std::string& text)
{
    sle::ast::Document document;
    std::vector<sle::Diagnostic> diagnostics;
    REQUIRE(sle::parse_document(text, "main.layout", document, diagnostics));
    const std::vector<std::reference_wrapper<const sle::ast::Document>> documents{std::cref(document)};
    const DataUsage usage = data_usage(documents);

    std::vector<std::string> paths;
    for (const DataReading& reading : usage.readings) {
        for (const DataSlot* slot : reading.slots) {
            paths.push_back(std::to_string(reading.pos.column) + ": " + slot->path);
        }
    }
    std::ranges::sort(paths);

    return paths;
}

using Paths = std::vector<std::string>;

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("data_usage: places of the variables, of the fields and in the strings")
{
    CHECK_EQ(readings_of("Row #a { Label { text: $song.title; } }"), Paths{"24: song", "29: song.title"});
    CHECK_EQ(readings_of("Row #a { Label { text: \"a {$b.c}\"; } }"), Paths{"28: b", "30: b.c"});
    CHECK_EQ(readings_of("Row #a { $b = 1; Label { text: $b; } }"), Paths{});
}

// --------------------------------------------------------------------------
TEST_CASE("data_usage: through loops, components and events")
{
    CHECK_EQ(readings_of("Row #a { for $x in $xs { Label { text: $x.name; } } }"), Paths{"20: xs", "42: xs[].name"});
    CHECK_EQ(readings_of("component C($p) { Label { text: $p.n; } } Row #a { C { p: $u; } C { p: $v; } }"),
             Paths{"35: u.n", "35: v.n", "59: u", "72: v"});

    // Value passed by an event.
    CHECK_EQ(readings_of("component C($p, event e) { Button { on click: trigger e($p); } } Row #a { C { p: $u; on e: pick($value.id); } }"),
             Paths{"103: u.id", "82: u"});
}

// --------------------------------------------------------------------------
TEST_CASE("data_usage: component inside itself")
{
    sle::ast::Document document;
    std::vector<sle::Diagnostic> diagnostics;
    REQUIRE(sle::parse_document("component F($f) { Column { Label { text: $f.name; } for $c in $f.items { F { f: $c; } } } }\n"
                                "Column #main { F { f: $root; } }",
                                "main.layout", document, diagnostics));
    const std::vector<std::reference_wrapper<const sle::ast::Document>> documents{std::cref(document)};
    const DataUsage usage = data_usage(documents);
    const DataSlot* top = usage.root->find("root");
    REQUIRE_NE(top, nullptr);
    const DataSlot* items = top->find("items");
    REQUIRE_NE(items, nullptr);
    REQUIRE(items->element);
    CHECK(items->element->is_recursive);
    CHECK_EQ(items->element->same_as, std::vector<const DataSlot*>{top});
    CHECK_EQ(usage.root->find("other"), nullptr);
}
