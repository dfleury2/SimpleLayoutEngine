// Unit tests of internal/program.hpp: load_program and check_data, without Engine.
#include "helpers.hpp"

#include <sle/internal/builder.hpp>
#include <sle/internal/program.hpp>

#include <doctest/doctest.h>

#include <string>
#include <unordered_map>
#include <vector>

using namespace sle;
using namespace sle::test;

TEST_SUITE("program")
{
    // ----------------------------------------------------------------------
    TEST_CASE("load_program: Overlay and Dialog not allowed as a root or in a Button")
    {
        Host host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            CHECK_FALSE(l.ok);
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_NE(l.diagnostics[0].message.find(message), std::string::npos);
        };
        ok("Row #m { Overlay { Column { } Overlay { Column { } } } }");
        ok("Row #m { Overlay #o; } Overlay #o { visible: $open; }");
        ok("component Popup() { Overlay { Column { } } } Row #m { Popup { visible: $open; } }");
        refused("Overlay #o { }", "cannot be a root");
        refused("component Popup() { Overlay { } } Popup #d { }", "cannot be a root");
        refused("Row #m { Button { Overlay { } } }", "not allowed in a Button");
        refused("Row #m { Button { if $open { Overlay { } } } }", "not allowed in a Button");
        refused("component A() { Overlay { } } component B() { A { } } Row #m { Button { B { } } }", "not allowed in a Button");
        refused("Row #m { Overlay { width: 10px; } }", "unknown property for Overlay: width");

        ok("Row #m { Dialog { } Dialog { title: \"a\"; Overlay { Dialog { } } Dialog { } } }");
        ok("Row #m { Dialog #d; } Dialog #d { visible: $open; on close: play(); }");
        refused("Dialog #d { }", "#d is a Dialog, it cannot be a root");
        refused("component Popup() { Dialog { } } Popup #d { }", "cannot be a root");
        refused("Row #m { Button { Dialog { } } }", "a Dialog is not allowed in a Button");
        refused("Row #m { Dialog { margin: 10px; } }", "unknown property for Dialog: margin");

        ok("Row #m { ContextMenu { MenuItem { text: \"a\"; on click: play(); } Separator { } Menu { MenuItem { } } } }");
        ok("Row #m { Label { ContextMenu { MenuItem { } } on right-click: play(); } }");
        ok("Row #m { Button { ContextMenu { MenuItem { } } } }");
        refused("ContextMenu #c { }", "cannot be a root");
        refused("Row #m { ContextMenu { } ContextMenu { } }", "two ContextMenu in the same node");
        refused("Row #m { ContextMenu { Label { } } }", "Label is not allowed in a ContextMenu");
        refused("Row #m { ContextMenu { Menu { Row { } } } }", "Row is not allowed in a Menu");
        refused("Row #m { ContextMenu { MenuItem { Label { } } } }", "which has no children");
        refused("Row #m { MenuItem { } }", "only written in a ContextMenu or a Menu");
        refused("Row #m { Overlay { ContextMenu { } } }", "a ContextMenu is not allowed in an Overlay");
        refused("Row #m { ContextMenu { MenuItem { :pressed { color: #ff0000; } } } }", "state :pressed not allowed in MenuItem");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: Tab only in a Tabs, which only contains Tab and floating nodes; :checked only in a Tab")
    {
        Host host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            CHECK_FALSE(l.ok);
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_NE(l.diagnostics[0].message.find(message), std::string::npos);
        };
        ok("Row #m { Tabs { value: 1; on change: select($value); Tab { title: \"a\"; Label { } } Tab { } } }");
        ok("Row #m { Tabs { Tab { ContextMenu { MenuItem { } } } ContextMenu { MenuItem { } } Dialog { } Overlay { } } }");
        ok("component Page($title) { Tab { title: $title; Label { } } } "
           "Row #m { Tabs { for $item in $items { Page { title: $item; } } if $more { Tab { } } } }");
        ok("Row #m { Tabs { Tab #t; } } Tab #t { title: \"a\"; }");
        ok("style pill { :checked { background: primary; } } Row #m { Tabs { Tab { use pill; :checked { color: #ffffff; } } } }");
        refused("Row #m { Tab { } }", "a Tab is only written in a Tabs");
        refused("Row #m { Tabs { Label { } } }", "Label is not allowed in a Tabs");
        refused("Row #m { Tabs { if $more { Row { } } } }", "Row is not allowed in a Tabs");
        refused("Tab #t { }", "#t is a Tab, it cannot be a root");
        refused("Row #m { Button { :checked { color: #ffffff; } } }",
                "state :checked not allowed in Button: only in a Tab, a TreeItem, a Toggle or a MenuItem");
        ok("Row #m { Toggle { :checked { color: #ffffff; } } ContextMenu { MenuItem { checked: true; :checked { color: #ffffff; } } } }");
        ok("Row #m { TextEdit { :focus { border: 2dpx primary; } } }");
        refused("Row #m { Button { :focus { color: #ffffff; } } }", "state :focus not allowed in Button: only in a TextEdit");
        refused("style pill { :checked { color: #ffffff; } } Row #m { Button { use pill; } }",
                "state :checked of style 'pill' not allowed in Button");
        refused("Row #m { Tabs { Tab { width: 10px; } } }", "unknown property for Tab: width");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: Tree of TreeItem nodes, recursive component in its root")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto loaded = load(source, host);
            INFO(source << "\n" << loaded.errors());
            CHECK(loaded.ok);
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto loaded = load(source, host);
            INFO(source << "\n" << loaded.errors());
            CHECK_FALSE(loaded.ok);
            REQUIRE_EQ(loaded.diagnostics.size(), 1);
            CHECK_NE(loaded.diagnostics[0].message.find(message), std::string::npos);
        };

        // Items, sub-items, children of the row, floating nodes.
        ok("Row #m { Tree { TreeItem { text: \"a\"; open: true; selected: false; on change: mute($value); "
           "Toggle { } TreeItem { } ContextMenu { MenuItem { } } } Dialog { } } }");
        ok("style chosen { :checked { background: primary; } } Row #m { Tree { TreeItem { use chosen; } } }");

        // A recursive component, stopped by the data.
        ok("component Folder($folder) { TreeItem { text: $folder.name; for $child in $folder.children { Folder { folder: $child; } } } } "
           "Row #m { Tree { for $folder in $items { Folder { folder: $folder; } } } }");

        // Places of Tree and TreeItem.
        refused("Row #m { TreeItem { } }", "a TreeItem is only written in a Tree or in another TreeItem");
        refused("Row #m { Tree { Label { } } }", "Label is not allowed in a Tree");
        refused("TreeItem #t { }", "#t is a TreeItem, it cannot be a root");
        refused("Row #m { Tree { TreeItem { width: 10px; } } }", "unknown property for TreeItem: width");
        refused("Row #m { Tree { TreeItem { on change: select($value); } } }", "select");

        // A component that is its own root, directly or through another one.
        refused("component A() { A { } } Row #m { A { } }", "component A is its own root");
        const auto loaded = load("component A() { B { } } component B() { A { } } Row #m { A { } }", host);
        CHECK_FALSE(loaded.ok);
        CHECK_NE(loaded.errors().find("component A is its own root"), std::string::npos);
        CHECK_NE(loaded.errors().find("component B is its own root"), std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: collects definitions and roots")
    {
        const auto host = make_host();
        const auto l = load(R"(
$pad = 4px;
style card { padding: $pad; }
style Button { background: control; }
component Badge($text) { Label { text: $text; } }
Column #main { Row #top; }
Row #top { Badge { text: "x"; } }
Row #other { }
)",
                            host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        CHECK(l.program.variables.contains("pad"));
        CHECK(l.program.styles.contains("card"));
        CHECK_NE(l.program.styles.find_type("Button"), nullptr);
        CHECK(l.program.components.contains("Badge"));
        CHECK(l.program.nodes.contains("main"));
        CHECK_EQ(l.program.roots, (std::vector<std::string>{"main", "other"}));
        // The reference is replaced by the defined node.
        const auto& ref = l.program.nodes.at("main").body.at(0);
        REQUIRE(ref.is<ast::Node>());
        CHECK_EQ(ref.get<ast::Node>()->id, "top");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: check errors")
    {
        const auto host = make_host();
        CHECK_FALSE(load("Row #a { colour: text; }", host).ok);
        CHECK_FALSE(load("Row #a { Button { on click: stop(); } }", host).ok);
        CHECK_FALSE(load("Row #a { Button { on click: pick(); } }", host).ok);   // arity
        CHECK_FALSE(load("Row #a { Column #b; }", host).ok);                     // missing reference
        CHECK_FALSE(load("Row #a { } Row #a { }", host).ok);                     // duplicate
        CHECK_FALSE(load("Row { }", host).ok);                                   // without identifier
        CHECK_FALSE(load("Row #a { gap: 4; }", host).ok);                        // missing unit
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: bind is an unknown property")
    {
        const auto host = make_host();

        // The layout never writes the data: no property for that.
        const auto toggle = load("Toggle #a { bind: $x; }", host);
        CHECK_FALSE(toggle.ok);
        CHECK_MESSAGE(toggle.errors().find("unknown property for Toggle: bind") != std::string::npos, toggle.errors());

        // A component parameter can have this name.
        const auto badge = load("component Badge($bind) { Label { text: $bind; } } Badge #a { bind: \"x\"; }", host);
        CHECK_MESSAGE(badge.ok, badge.errors());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: type styles, unknown types and properties")
    {
        const auto host = make_host();
        const auto check_error = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            CHECK_FALSE(l.ok);
            REQUIRE_MESSAGE(l.diagnostics.size() == 1, l.errors());
            CHECK_EQ(l.diagnostics[0].message, message);
            CHECK_EQ(l.diagnostics[0].line, 1);
        };
        check_error("style Labl { color: foreground; }", "unknown type: Labl");
        check_error("style Label { colr: text; }", "unknown property for Label: colr");
        check_error("style Label { padding: 2px; }", "unknown property for Label: padding");   // no decoration
        CHECK_FALSE(load("style Row { gap: 4; }", host).ok);                                   // missing unit

        // A component has no type style, even empty or declared after; that of its root remains allowed.
        const std::string badge = "component Badge($title) { Label { text: $title; } }";
        CHECK(load("style Label { color: foreground; }\n" + badge, host).ok);
        check_error("style Badge { color: foreground; }\n" + badge, "style Badge: a component cannot have a type style");
        check_error(badge + " style Badge {}", "style Badge: a component cannot have a type style");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: use in nodes and styles")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            CHECK_FALSE(l.ok);
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_NE(l.diagnostics[0].message.find(message), std::string::npos);
        };
        ok("Row #a { use t; } style t { use s; } style s { gap: 2px; }");   // free order
        ok("style a { use b c; } style b { use d; } style c { use d; } style d { gap: 2px; } Row #m { use a; }");
        ok("style s { icon-size: 2px; } Row #m { }");   // checked only where it is used
        ok("style s { icon-size: 2px; } $s = s; Row #m { use $s $data.style $list[0] ($x ?? $y) null; }");   // when drawing
        ok("style s { gap: 2px; } Row #a { use ($c ? s : null) ($x ?? s); }");

        refused("Row #a { use s; }", "unknown style 's'");
        refused("style t { gap: 1px; } Row #a { if $c { use t; } else { use s; } }", "unknown style 's'");
        refused("style t { gap: 1px; } Row #a { use ($c ? t : ($d ? t : s)); }", "unknown style 's'");
        refused("style t { gap: 1px; } Row #a { use ($x ?? s); }", "unknown style 's'");
        refused("style t { use s; } Row #a { }", "unknown style 's'");   // never used
        refused("style t { use s; } Row #a { use t; }", "unknown style 's'");
        refused("style Label { use s; }", "unknown style 's'");
        for (const char* value : {"1", "4px", "true", "#ff0000", "\"s\"", "($a + 1)", "!$a"}) {
            refused(std::string("Row #a { use ") + value + "; }", "use: style name expected");
            refused(std::string("style t { use ") + value + "; } Row #a { }", "use: style name expected");
        }

        refused("style s { icon-size: 2px; } style t { use s; } Row #m { use t; }",
                "property icon-size of style 't -> s' not applicable to Row (");
        refused("style s { icon-size: 2px; } Row #m { use ($c ? s : null); }", "property icon-size of style 's' not applicable to Row (");
        refused("style s { gap: 4; } style t { use s; } Row #m { use t; }", "gap:");
        refused("style s { padding: 2px; } style Label { use s; }", "property padding of style 's' not applicable to Label (");
        // Style reached through two paths: a single error.
        refused("style a { use b c; } style b { use d; } style c { use d; } style d { icon-size: 2px; } Row #m { use a; }",
                "'a -> b -> d'");
        // Instance: checked on the root of the component.
        refused("style s { gap: 2px; } component Badge($t) { Label { text: $t; } } Badge #a { use s; }", "not applicable to Label");

        refused("style a { use a; } Row #m { use a; }", "circular use of styles: a -> a");
        refused("style a { use b; } style b { use c; } style c { use ($x ? a : null); } Row #m { use b; }",
                "circular use of styles: a -> b -> c -> a");

        refused("style s { gap: 1px; gap: 2px; } Row #m { }", "property gap written twice in the same block");
        refused("style s { gap: 1px; } Row #m { gap: 1px; use s; gap: 2px; }", "property gap written twice in the same block");

        ok("Label #m { font-name: ui; font-size: 12px; }");
        refused("Label #m { font-name: nope; }", "font-name: invalid font family 'nope'");
        refused("Label #m { font-name: ui ui; }", "font-name: one value expected");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: errors in source order")
    {
        // Definitions from several tables (nodes, component, style), names out of order.
        const nlohmann::json data = {{"other", 1}};
        const auto l = load("Row #m { colour: text; }\n"
                            "component Zed($t) { Row { gap: 4; } }\n"
                            "Row #c { colour: text; }\n"
                            "style b { gap: $nope; }\n"
                            "Row #x { colour: text; }\n"
                            "Row #a { colour: text; }\n",
                            make_host(), std::cref(data));
        INFO(l.errors());
        REQUIRE_FALSE(l.ok);
        REQUIRE_GE(l.diagnostics.size(), 6);
        std::vector<int> lines;
        for (const auto& d : l.diagnostics) {
            lines.push_back(d.line);
        }
        CHECK(std::ranges::is_sorted(lines));
        CHECK_EQ(lines.front(), 1);
        CHECK_EQ(lines.back(), 6);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: variable types follow the reading order")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source) { CHECK_MESSAGE(!load(source, host).ok, source); };

        ok("Row #a { $x = 4px; gap: $x; $x = 2; grow: $x; }");
        refused("Row #a { $x = 4px; $x = 2; gap: $x; }");
        ok("Row #a { $x = 4px; $y = $x; $x = 2; gap: $y; }");   // type of $x where $y is written
        refused("Row #a { $x = 2; $y = $x; $x = 4px; gap: $y; }");
        // Before its declaration in the block, the name is the outer one.
        refused("$x = 2; Row #a { gap: $x; $x = 4px; }");
        ok("$x = 4px; Row #a { gap: $x; $x = 2; }");
        // `if` without a scope; unknown types if the branches differ.
        refused("Row #a { if $c { $x = 2; } else { $x = 3; } gap: $x; }");
        ok("Row #a { $x = 4px; if $c { $x = 2; } gap: $x; }");
        ok("Row #a { if $c { $x = 2; } gap: $x; }");
        // A file variable does not see the variables of a block.
        refused("$w = 2; $pad = $w; Row #a { $w = 4px; gap: $pad; }");
        ok("$w = 4px; $pad = $w; Row #a { $w = 2; gap: $pad; }");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: circular dependency between file variables")
    {
        const auto host = make_host();
        const auto l = load("$a = ($b + 1);\n$b = $c ?? 2;\n$c = \"{$a}\";\nRow #m {}", host);
        CHECK_FALSE(l.ok);
        REQUIRE_EQ(l.diagnostics.size(), 1);
        CHECK_NE(l.errors().find("circular dependency between variables: $a -> $b -> $c -> $a"), std::string::npos);
        CHECK(load("$x = $x ?? 1; $b = $a; $a = 2; $c = ($a + $b); Row #m {}", host).ok);
    }

    // ----------------------------------------------------------------------
    // Strict mode: errors of `source` with `data`, one per line, without the position.
    // ----------------------------------------------------------------------
    std::vector<std::string> strict_errors(const std::string& source, const nlohmann::json& data)
    {
        const auto l = load(source, make_host(), std::cref(data));
        std::vector<std::string> out;
        for (const auto& d : l.diagnostics) {
            out.push_back(d.message);
        }
        CHECK_EQ(l.ok, out.empty());
        return out;
    }

    using Errors = std::vector<std::string>;

    // ----------------------------------------------------------------------
    TEST_CASE("check_data: unknown names everywhere in the program")
    {
        const auto unknown = [](const std::string& name) {
            return "unknown variable $" + std::string(name) + " (neither declared nor in the data)";
        };
        const nlohmann::json data = {{"known", "k"}, {"list", {1}}};
        const auto one = [&](const std::string& source) {
            INFO(source);
            CHECK_EQ(strict_errors(source, data), Errors{unknown("no")});
        };
        one("Row #m { Label { text: $no; } }");
        one("Row #m { Label { text: \"a {$no}\"; } }");
        one("Row #m { Label { width: ($no * 2px); } }");
        one("Row #m { if $no { } }");
        one("Row #m { if false { Label { text: $no; } } }");
        one("Row #m { if $known { } else { Label { text: $no; } } }");
        one("Row #m { for $i in $no { } }");
        one("Row #m { for $i in $list { Label { text: $no; } } }");
        one("Row #m { Button { on click: pick($no); } }");
        one("component C($p) { Label { text: $no; } } Row #m { }");             // never instantiated
        one("component C($p) { Label { text: $no; } } Row #m { C {} C {} }");   // once per cause
        one("component C($p) { Label { text: $p; } } Row #m { C { p: $no; } }");
        one("style s { gap: $no; } Row #m { }");
        one("style Label { color: $no; } Row #m { }");
        one("Row #m { use $no; }");
        one("style s { use $no; } Row #m { }");
        one("$x = $no; Row #m { }");
        one("$x = $y; $y = $no; Row #m { Label { text: $x; } }");
        one("$no = $no; Row #m { Label { text: $no; } }");   // its own name: the document
        one("Row #m { $no = $no; Label { text: $no; } }");
        one("Row #m { } Row #other { Label { text: $no; } }");

        CHECK(strict_errors("Row #m { Label { text: $known; } }", data).empty());
        CHECK(strict_errors("Row #m { Label { text: $no ?? 1; } }", data).empty());
        CHECK(strict_errors("$no = $no ?? 1; Row #m { Label { text: $no; } }", data).empty());
        CHECK_EQ(strict_errors("Row #m { Label { text: $no ?? $no; } }", data), Errors{unknown("no")});   // on the right
        CHECK(strict_errors("Row #m { Slider { on change: volume(1, $value); } }", data).empty());
        CHECK(strict_errors("Row #m { for $v, $i in $list { Label { text: \"{$v} {$i}\"; } } }", data).empty());

        // An empty document is strict too; without a document, no check.
        CHECK_EQ(strict_errors("Row #m { Label { text: $no; } }", nlohmann::json::object()), Errors{unknown("no")});
        CHECK_EQ(strict_errors("Row #m { Label { text: $no; } }", nullptr), Errors{unknown("no")});
        CHECK(load("Row #m { Label { text: $no; } }", make_host()).ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_data: scopes")
    {
        const nlohmann::json data = {{"c", true}, {"list", {1}}, {"out", 1}};
        const auto ok = [&](const std::string& source) {
            INFO(source);
            CHECK(strict_errors(source, data).empty());
        };
        const auto refused = [&](const std::string& source) {
            INFO(source);
            CHECK_EQ(strict_errors(source, data).size(), 1);
        };
        // From top to bottom.
        ok("Row #m { $x = 1; Label { text: $x; } }");
        refused("Row #m { Label { text: $x; } $x = 1; }");
        refused("Row #m { $a = $b; $b = 1; }");
        // The scope of a node and that of an iteration are closed; a component does not see its instance.
        refused("Row #m { Row { $x = 1; } Label { text: $x; } }");
        refused("Row #m { for $i in $list { $x = 1; } Label { text: $x; } }");
        refused("component C() { Label { text: $x; } } Row #m { $x = 1; C {} }");
        ok("$x = 1; component C() { Label { text: $x; } } Row #m { C {} }");
        // `if` without a scope.
        ok("Row #m { if $c { $x = 1; } else { $x = 2; } Label { text: $x; } }");
        ok("Row #m { $x = 1; if $c { $x = 5; } Label { text: $x; } }");
        ok("Row #m { if $c { $out = 5; } Label { text: $out; } }");   // otherwise, that of the data
        ok("$x = 1; Row #m { if $c { $x = 5; } Label { text: $x; } }");
        ok("Row #m { $x = 1; Row { if $c { $x = 5; } Label { text: $x; } } }");
        CHECK_EQ(strict_errors("Row #m { if $c { $x = 1; } Label { text: $x; } }", data),
                 Errors{"variable $x may be undefined: only one branch of an if declares it"});
        ok("Row #m { if $c { $x = 1; Label { text: $x; } } }");
        refused("Row #m { if $c { $x = 1; } else if $out { } else { $x = 2; } Label { text: $x; } }");
        ok("Row #m { if $c { $x = 1; } else if $out { $x = 3; } else { $x = 2; } Label { text: $x; } }");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_data: fields at every level")
    {
        const nlohmann::json data = nlohmann::json::parse(R"({
            "song": { "title": "t", "author": { "name": "n" }, "cover": null },
            "tracks": [
                { "name": "a", "steps": [ { "on": true } ], "muted": true },
                { "name": "b", "steps": [] }
            ],
            "grid": [ [ { "v": 1 } ], [] ],
            "empty": [],
            "nothing": null,
            "count": 3
        })");
        const auto ok = [&](const std::string& expr) {
            const auto source = "Row #m { for $t in $tracks { for $s in $t.steps { Label { text: " + std::string(expr) + "; } } } }";
            INFO(source);
            CHECK(strict_errors(source, data).empty());
        };
        const auto refused = [&](const std::string& expr, const std::string& message) {
            const auto source = "Row #m { for $t in $tracks { for $s in $t.steps { Label { text: " + std::string(expr) + "; } } } }";
            INFO(source);
            CHECK_EQ(strict_errors(source, data), Errors{message});
        };
        ok("$song.title");
        ok("$song.author.name");
        ok("$song[\"title\"]");
        ok("$t.name");
        ok("$t.muted");   // at least one element has it
        ok("$s.on");
        ok("$tracks[0].name");
        ok("$tracks[$count].name");   // the length changes with the data
        ok("$grid[0][0].v");
        ok("$song.cover.url");   // null: nothing to check
        ok("$nothing.a.b");
        ok("$empty[0].a");
        ok("$song.titel ?? \"\"");
        ok("$song.titel.x ?? \"\"");
        ok("$nope.a ?? 1");
        ok("$song[$t.name]");   // computed key

        refused("$song.titel", "missing field in the data: $song.titel");
        refused("$song.author.nam", "missing field in the data: $song.author.nam");
        refused("$song[\"titel\"]", "missing field in the data: $song.titel");
        refused("$t.label", "missing field in the data: $t.label");
        refused("$s.off", "missing field in the data: $s.off");
        refused("$tracks[0].label", "missing field in the data: $tracks[…].label");
        refused("$grid[0][0].w", "missing field in the data: $grid[…][…].w");
        refused("$count.a", "$count is not an object in the data: no field .a");
        refused("$song.title.a", "$song.title is not an object in the data: no field .a");
        refused("$tracks.name", "$tracks is not an object in the data: no field .name");
        refused("$count[0]", "$count is neither an array nor an object in the data");
        refused("\"{$t.label}\"", "missing field in the data: $t.label");

        // Intermediate variables, parameters of nested components, union of two branches.
        CHECK_EQ(strict_errors("$s = $song; $a = $s.author; Row #m { Label { text: $a.nam; } }", data),
                 Errors{"missing field in the data: $a.nam"});
        CHECK_EQ(strict_errors("Row #m { for $t in $tracks { $first = $t.steps; for $x in $first { Label { text: $x.off; } } } }", data),
                 Errors{"missing field in the data: $x.off"});
        CHECK_EQ(strict_errors("component In($p) { Label { text: $p.label; } } component Out($q) { Row { In { p: $q; } } }"
                               "Row #m { for $t in $tracks { Out { q: $t; } } Out { } }",
                               data),
                 Errors{"missing field in the data: $p.label"});
        CHECK(strict_errors(
                  "component In($p) { Label { text: $p.name; } } Row #m { for $t in $tracks { In { p: $t; } } In { p: $song.author; } }",
                  data)
                  .empty());
        CHECK_EQ(strict_errors("component In($p) { Label { text: $p.name; } } Row #m { In { p: $song; } In { p: $song.author; } }", data),
                 Errors{"missing field in the data: $p.name"});
        CHECK(strict_errors("Row #m { $x = $song; if $count { $x = $song.author; } Label { text: $x.name; } }", data).empty());
        CHECK_EQ(strict_errors("Row #m { $x = $song; if $count { $x = $song.author; } Label { text: $x.nam; } }", data),
                 Errors{"missing field in the data: $x.nam"});

        // Array expected.
        CHECK_EQ(strict_errors("Row #m { for $x in $count { } }", data), Errors{"for: $count is not an array in the data"});
        CHECK(strict_errors("Row #m { for $x in $nothing { Label { text: $x.a; } } }", data).empty());
        CHECK(strict_errors("Row #m { for $x in $empty { Label { text: $x.a; } } }", data).empty());

        // Recursive instance in the root: checked once, without a loop.
        CHECK(strict_errors("component A($p) { Row { A { p: $p; } } } Row #m { A { p: $song; } }", data).empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: trigger passes one value")
    {
        const auto host = make_host();
        const auto c = [](const std::string& args) {
            return "component C(event go) { Button { on click: trigger go(" + args + "); } } Row #m { C { on go: play(); } }";
        };
        CHECK(load(c(""), host).ok);
        CHECK(load(c("1"), host).ok);
        const auto l = load(c("1, 2"), host);
        CHECK_FALSE(l.ok);
        CHECK_NE(l.errors().find("trigger go: at most 1 argument expected, 2 given"), std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_data: an action takes neither an array nor an object")
    {
        const nlohmann::json data = {{"song", {{"title", "t"}}}, {"tracks", {{{"name", "a"}}}}, {"nothing", nullptr}};
        const auto errors = [&](const std::string& call) {
            return strict_errors("Row #m { for $t, $i in $tracks { Button { on click: " + call + "; } } }", data);
        };
        CHECK_EQ(errors("rename($t)"), Errors{"action rename: argument 1: $t is an array or an object in the data"});
        CHECK_EQ(errors("rename($tracks)"), Errors{"action rename: argument 1: $tracks is an array or an object in the data"});
        CHECK_EQ(errors("rename($song)"), Errors{"action rename: argument 1: $song is an array or an object in the data"});
        CHECK(errors("rename($t.name)").empty());
        CHECK(errors("rename($nothing)").empty());
        CHECK(errors("select($i)").empty());
        CHECK(strict_errors("component C($o, event go) { Button { on click: trigger go($o); } }"
                            "Row #m { C { o: $song; on go: rename($value.title); } }",
                            data)
                  .empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("conditional expression: values checked at loading")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_NE(l.diagnostics[0].message.find(message), std::string::npos);
        };
        ok("Row #a { background: ($c ? control : $d ? border : #ff0000); }");
        ok("$accent = #4c8df6; Row #a { background: lighten($accent, 10%); border: 1px mix(control, darken(border, 5%), 50%); }");
        ok("Row #a { background: lighten(($c ? primary : muted), ($c ? 10% : 20%)); }");
        ok("Row #a { color: contrast(darken(primary, 20%)); }");
        refused("Row #a { color: contrast(amber); }", "contrast(): invalid color 'amber'");
        refused("Row #a { background: lighten(amber, 10%); }", "lighten(): invalid color 'amber'");
        refused("$c = darken(primry, 10%); Row #a { }", "darken(): invalid color 'primry'");
        refused("Row #a { background: mix(primary, 3, 10%); }", "mix(): color expected, not a number");
        refused("Row #a { background: darken(primary, 10px); }", "darken(): amount in % expected");
        refused("Row #a { background: darken(primary, 0.1); }", "darken(): amount in % expected");
        refused("Row #a { background: darken(primary, muted); }", "darken(): amount in % expected");
        refused("Row #a { background: ($c ? control : borderr); }", "invalid color 'borderr'");
        refused("Row #a { background: ($c ? ($d ? pannel : border) : control); }", "invalid color 'pannel'");
        refused("Row #a { align: ($c ? center : centre); }", "invalid value");
        refused("Row #a { width: ($c ? auto : large); }", "invalid number 'large'");
        ok("Row #a { width: ($c ? auto : 50%); }");
        ok("Row #a { gap: ($c ? 4px : 2dpx); }");
        ok("Row #a { gap: ($c ? 0 : 2px); }");
        ok("Row #a { gap: ($c ? $d : 2px); }");
        refused("Row #a { gap: ($c ? 4px : 2); }", "gap:");
        refused("Row #a { gap: ($c ? $d : 2); }", "gap:");
        refused("Row #a { padding: ($c ? $d : 2px) 4; }", "padding:");
        refused("$g = ($c ? 4 : 2); Row #a { gap: $g; }", "gap:");
        ok("$g = ($c ? 4px : 2px); Row #a { gap: ($g * 2); }");
        refused("Row #a { gap: (($c ? 4px : 2px) + 1); }", "incompatible units");
        refused("Row #a { gap: ($c ? (4px + 1) : 2px); }", "incompatible units");
        ok("style s { gap: 2px; } style t { gap: 4px; } Row #a { use ($c ? s : t); }");
        refused("style s { gap: 2px; } Row #a { use ($c ? s : u); }", "unknown style 'u'");
        ok("Button #a { on click: rename(($c ? \"a\" : \"b\")); on click: select(($c ? 1 : 2)); }");
        refused("Button #a { on click: rename(($c ? \"a\" : 2)); }", "argument 1: expected string");
        refused("Button #a { on click: select(($c ? \"a\" : 2)); }", "argument 1: expected integer");
        CHECK_FALSE(load("$a = ($c ? $b : 1); $b = $a; Row #m {}", host).ok);   // circular dependency

        // Strict mode: condition and both values.
        const nlohmann::json data =
            nlohmann::json::parse(R"({"c": true, "s": {"a": 1, "b": 2}, "t": {"a": 1}, "l": [{"k": 1}], "m": [{"j": 1}]})");
        const auto errors = [&](const std::string& expr) { return strict_errors("Row #m { Label { text: " + expr + "; } }", data); };
        CHECK_EQ(errors("($no ? 1 : 2)").size(), 1);
        CHECK_EQ(errors("($c ? $no : 2)").size(), 1);
        CHECK_EQ(errors("($c ? 1 : $no)").size(), 1);
        CHECK(errors("($c ? $s.a : $t.a)").empty());
        CHECK(strict_errors("$x = ($c ? $s : $t); Row #m { Label { text: $x.b; } }", data).empty());   // one of the two has it
        CHECK_EQ(strict_errors("$x = ($c ? $s : $t); Row #m { Label { text: $x.z; } }", data), Errors{"missing field in the data: $x.z"});
        CHECK_EQ(strict_errors("Row #m { for $i in ($c ? $l : $m) { Label { text: $i.z; } } }", data),
                 Errors{"missing field in the data: $i.z"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: argument types known at load time")
    {
        const auto host = make_host();

        auto ok = [&](const std::string& src) {
            const auto l = load(src, host);
            CHECK_MESSAGE(l.ok, src << "\n" << l.errors());
        };

        auto refused = [&](const std::string& src, const std::string& message) {
            const auto l = load(src, host);
            CHECK_MESSAGE(!l.ok, src);
            CHECK_MESSAGE(l.errors().find(message) != std::string::npos, l.errors());
        };

        ok("Row #a { Button { on click: select(2); } }");
        ok("Row #a { Button { on click: volume(1, 0.5); } }");
        ok("Row #a { Button { on click: rename(\"x\"); } }");
        ok("Row #a { Button { on click: rename(\"n{$items}\"); } }");   // interpolated string
        ok("Row #a { Button { on click: select($items); } }");          // global scope: on the call
        ok("Row #a { Toggle { on change: mute($value); } }");
        ok("Row #a { Combo { on change: select($value); } }");
        ok("Row #a { Combo { on change: volume($value, $value); } }");   // integer accepted as a number
        ok("$n = 3; Row #a { Button { on click: select($n); } }");

        refused("Row #a { Button { on click: select(2.5); } }",
                "action select: argument 1: expected integer from -2147483648 to 2147483647, given number 2.5");
        refused("Row #a { Button { on click: select(2px); } }", "given px");
        refused("Row #a { Button { on click: rename(center); } }", "expected string, given symbol 'center'");
        refused("Row #a { Button { on click: mute(1); } }", "expected boolean, given number 1");
        refused("Row #a { Button { on click: rename(#ff0000); } }", "expected string, given color");
        refused("Row #a { Slider { on change: select($value); } }", "given number");
        refused("Row #a { TextEdit { on submit: mute($value); } }", "expected boolean, given string");
        refused("Row #a { Button { on click: level(300); } }", "expected integer from 0 to 255, given number 300");
        refused("Row #a { Button { on click: level(-1); } }", "expected integer from 0 to 255, given number -1");
        ok("Row #a { Button { on click: level(255); } }");
        refused("$w = 4px; Row #a { Button { on click: volume(1, $w); } }", "argument 2: expected number, given px");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: tooltip property, type style Tooltip only")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            CHECK_FALSE(l.ok);
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_NE(l.diagnostics[0].message.find(message), std::string::npos);
        };
        ok("style Tooltip { background: control; padding: 2px 4px; max-width: 200px; letter-spacing: 0.1; text-align: center; } "
           "Row #m { tooltip: \"row\"; Label { tooltip: \"a\\nb\"; } }");
        ok("Row #m { Button { tooltip: \"x\"; :hover { tooltip: \"y\"; } } }");

        refused("Row #m { Tooltip { } }", "Tooltip is only written as a type style");
        refused("style Tooltip { :hover { color: foreground; } } Row #m { }", "state block not allowed in Tooltip");
        refused("style s { :hover { color: foreground; } } style Tooltip { use s; } Row #m { }", "not allowed in Tooltip");
        refused("style Tooltip { gap: 1px; } Row #m { }", "gap");
        refused("style Tooltip { tooltip: \"x\"; } Row #m { }", "tooltip");
        refused("Row #m { Overlay { tooltip: \"x\"; } }", "tooltip");
        refused("Row #m { Dialog { tooltip: \"x\"; } }", "tooltip");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: state blocks")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            CHECK_FALSE(l.ok);
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_NE(l.diagnostics[0].message.find(message), std::string::npos);
        };
        ok("style s { gap: 1px; :hover { gap: 2px; } :pressed { gap: 3px; } } Row #m { use s; }");
        ok("style s { gap: 1px; } Row #m { gap: 2px; :hover { use s; gap: 3px; visible: false; } }");
        ok("style Row { :hover { gap: 1px; } } component C($t) { Row { } } C #m { :hover { gap: 2px; } }");

        refused("Label #m { :hover { icon-size: 1px; } }", "unknown property for Label: icon-size");
        refused("Row #m { :hover { gap: 4; } }", "gap:");
        refused("Row #m { :hover { gap: 1px; gap: 2px; } }", "written twice in the same block");
        refused("Row #m { :hover { use s; } }", "unknown style 's'");
        refused("style s { :hover { use t; } } Row #m { }", "unknown style 't'");
        refused("style s { :hover { icon-size: 1px; } } Row #m { use s; }", "property icon-size of style 's' not applicable to Row");
        refused("style s { :hover { use t; } } style t { icon-size: 1px; } Row #m { use s; }", "style 's -> t' not applicable to Row");
        refused("style s { :hover { use s; } } Row #m { }", "circular use of styles: s -> s");
        refused("style s { :hover { gap: 1px; } } Row #m { :hover { use s; } }", "style 's' has a state block");
        refused("style s { :hover { gap: 1px; } } style t { :hover { use s; } } Row #m { use t; }", "style 't -> s' has a state block");
        refused("Row #m { Dialog { :hover { background: muted; } } }", "state block not allowed in Dialog");
        refused("style Overlay { :hover { background: muted; } } Row #m { }", "state block not allowed in Overlay");
        refused("style s { :hover { background: muted; } } Row #m { Overlay { use s; } }", "not allowed in Overlay");
        refused("component C($gap) { Row { } } C #m { :hover { gap: 2px; } }", "parameter gap not allowed in a state block");

        // Strict mode: names read in a state block.
        const nlohmann::json data = {{"x", 1}};
        const auto strict = load("style s { :hover { visible: $y; } } Row #m { :pressed { visible: $z; } }", host, std::cref(data));
        CHECK_FALSE(strict.ok);
        CHECK_EQ(strict.diagnostics.size(), 2);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("load_program: max - min of a Slider multiple of step, when they are known")
    {
        const auto host = make_host();
        const auto ok = [&](const std::string& source) {
            const auto l = load(source, host);
            CHECK_MESSAGE(l.ok, source << "\n" << l.errors());
        };
        const auto refused = [&](const std::string& source, const std::string& message) {
            const auto l = load(source, host);
            INFO(source << "\n" << l.errors());
            CHECK_FALSE(l.ok);
            REQUIRE_EQ(l.diagnostics.size(), 1);
            CHECK_EQ(l.diagnostics[0].message, message);
        };
        ok("Row #m { Slider { } }");
        ok("Row #m { Slider { min: -1; max: 20000; } }");
        ok("Row #m { Slider { min: 0.5; max: 10.5; } }");
        ok("Row #m { Slider { min: 0; max: 1; step: 0.01; } }");
        ok("Row #m { Slider { step: 5; } }");
        refused("Row #m { Slider { min: 0.5; max: 10; } }", "max: max - min (9.5) is not a multiple of step (1)");
        refused("Row #m { Slider { min: 0.5; } }", "min: max - min (99.5) is not a multiple of step (1)");
        refused("Row #m { Slider { step: 3; } }", "step: max - min (100) is not a multiple of step (3)");

        // step itself, in a node or a used style.
        refused("Row #m { Slider { step: 0; } }", "step: number > 0 expected, not 0");
        refused("Row #m { Slider { step: 0.0000001; } }", "step: at most 6 decimals expected");
        refused("style s { step: -1; } Row #m { Slider { use s; } }", "step: number > 0 expected, not -1");

        // Values possibly written elsewhere: checked when drawing.
        ok("style s { step: 0.5; } Row #m { Slider { use s; min: 0.5; } }");
        ok("style Slider { step: 0.5; } Row #m { Slider { min: 0.5; } }");
        ok("style s { step: 0.5; } style Slider { use s; } Row #m { Slider { min: 0.5; } }");
        ok("Row #m { Slider { min: 0.5; :hover { step: 0.5; } } }");
        ok("Row #m { Slider { min: 0.5; if true { max: 10.5; } } }");
        ok("$lo = 0.5; Row #m { Slider { min: $lo; } }");
        refused("style Slider { padding: 0; } Row #m { Slider { min: 0.5; } }", "min: max - min (99.5) is not a multiple of step (1)");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("data_path_text and either_shape: text of a data path, union of possible values")
    {
        const ast::Expr song{.variant = ast::Var{"song"}, .pos = {}};
        const ast::Expr title{.variant = ast::Field{.base = song, .name = "title"}, .pos = {}};
        const ast::Expr key{.variant = ast::Var{"i"}, .pos = {}};
        const ast::Expr bar{.variant = ast::Index{.base = title, .index = key}, .pos = {}};
        CHECK_EQ(data_path_text(song), "$song");
        CHECK_EQ(data_path_text(title), "$song.title");
        CHECK_EQ(data_path_text(bar), "$song.title[…]");
        CHECK_EQ(data_path_text(ast::Expr{.variant = ast::Literal{Value::Number(1)}, .pos = {}}), "(…)");

        // Union of both, unknown as soon as one of them is.
        const nlohmann::json first = 1;
        const nlohmann::json second = 2;
        const DataShape both = either_shape({std::cref(first)}, {std::cref(second)});
        REQUIRE_EQ(both.size(), 2);
        CHECK_EQ(&both[0].get(), &first);
        CHECK_EQ(&both[1].get(), &second);
        CHECK(either_shape({std::cref(first)}, {}).empty());
        CHECK(either_shape({}, {std::cref(second)}).empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("component_root_type and instance_type: the root followed through the components")
    {
        Host host = make_host();
        const auto loaded = load(R"(
component Popup() { Overlay { Column { } } }
component Wrapper() { Popup { } }
Row #main { Wrapper { } }
)",
                                 host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());

        CHECK_EQ(component_root_type(loaded.program.components.at("Popup")), "Overlay");
        CHECK_EQ(component_root_type(loaded.program.components.at("Wrapper")), "Popup");
        CHECK_FALSE(component_root_type(ast::Component{}).has_value());

        CHECK_EQ(instance_type(loaded.program, "Wrapper"), "Overlay");
        CHECK_EQ(instance_type(loaded.program, "Popup"), "Overlay");
        CHECK_EQ(instance_type(loaded.program, "Row"), "Row");
    }
}
