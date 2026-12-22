// Unit tests of internal/builder.hpp: build_tree and apply_states, without Engine.
#include "helpers.hpp"

#include <sle/internal/background.hpp>
#include <sle/internal/builder.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/renderer.hpp>

#include <doctest/doctest.h>

#include <string>
#include <unordered_map>
#include <vector>

using namespace sle;
using namespace sle::test;

namespace {

// --------------------------------------------------------------------------
// Property `name` of the first child of #main, in the displayed text; "-" if it is absent.
// --------------------------------------------------------------------------
std::string built_prop(const std::string& source, const std::string& name, const nlohmann::json& data = {})
{
    const auto l = load(source, make_host());
    INFO(source);
    REQUIRE_MESSAGE(l.ok, l.errors());
    RuntimeLog log;
    const Widget root = build_tree(l.program, l.program.nodes.at("main"), data, log);
    for (const auto& d : log.take()) {
        CHECK_MESSAGE(false, d.to_string());
    }
    const auto& props = root.children.at(0).props;
    const Value* v = props.find(name);
    return v ? v->to_text() : "-";
}

// --------------------------------------------------------------------------
// Property of the first child of #main, with `sheet` as the default style sheet, in the displayed text (without
// unit); `-` if it is absent.
// --------------------------------------------------------------------------
struct Cascade
{
    Host host = make_host();

    [[nodiscard]] std::string prop(const std::string& source, const std::string& name) const
    {
        auto l = load(source, host);
        INFO(source);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        const Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        CHECK(log.take().empty());
        const auto& props = root.children.at(0).props;
        const Value* v = props.find(name);
        return v ? v->to_text() : "-";
    }
};

}   // namespace

TEST_SUITE("builder")
{
    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: a block is applied from top to bottom")
    {
        const std::string styles = "style s { gap: 1px; } style t { gap: 2px; } style u { gap: 3px; use s; } style v { use s; gap: 3px; }";
        const nlohmann::json data = {{"yes", true}, {"no", false}, {"name", "t"}};
        const auto gap = [&](const std::string& body) { return built_prop(styles + "Row #main { Row { " + body + " } }", "gap", data); };
        const auto px = [](int n) { return Value::Px(n).to_text(); };
        CHECK_EQ(gap("use s;"), px(1));
        CHECK_EQ(gap("use s t;"), px(2));
        CHECK_EQ(gap("use t; use s;"), px(1));
        CHECK_EQ(gap("use u;"), px(1));
        CHECK_EQ(gap("use v;"), px(3));
        CHECK_EQ(gap("use s; gap: 9px;"), px(9));
        CHECK_EQ(gap("gap: 9px; use s;"), px(1));
        CHECK_EQ(gap("gap: 9px; if $yes { use s; }"), px(1));
        CHECK_EQ(gap("if $yes { use s; } gap: 9px;"), px(9));
        CHECK_EQ(gap("if $yes { gap: 8px; } gap: 9px;"), px(9));
        CHECK_EQ(gap("gap: 9px; if $yes { gap: 8px; }"), px(8));
        CHECK_EQ(gap("gap: 9px; if $yes { gap: 8px; use s; }"), px(1));
        CHECK_EQ(gap("use s; if $no { use t; } else { use v; }"), px(3));
        CHECK_EQ(gap("if $yes { if $yes { gap: 8px; } gap: 7px; }"), px(7));

        // Values: `? :`, variables, data, lists, null.
        CHECK_EQ(gap("use s ($yes ? t : null);"), px(2));
        CHECK_EQ(gap("use s ($no ? t : null);"), px(1));
        CHECK_EQ(gap("use $name;"), px(2));
        CHECK_EQ(gap("$l = s t; use $l;"), px(2));
        CHECK_EQ(gap("$l = t s; use u $l;"), px(1));
        CHECK_EQ(gap("use s ($missing ?? null);"), px(1));
        CHECK_EQ(built_prop("style a { use ($yes ? b : null); } style b { gap: 4px; } Row #main { Row { use a; } }", "gap", data), px(4));
        CHECK_EQ(built_prop("$mine = b; style a { use $mine; } style b { gap: 4px; } Row #main { Row { use a; } }", "gap", data), px(4));
        CHECK_EQ(built_prop("style Row { use b; } style b { gap: 4px; } Row #main { Row { } }", "gap"), px(4));
        CHECK_EQ(built_prop("style Row { use b; } style b { gap: 4px; } style c { gap: 5px; } Row #main { Row { use c; } }", "gap"), px(5));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: the instance of a component is applied after its root")
    {
        const std::string head = "style s { gap: 1px; } style t { gap: 2px; }"
                                 "component Box($gap_size, $look) { Row { gap: 9px; use $look; } }"
                                 "component Outer($look) { Box { look: $look; } }"
                                 "component Named($gap) { Row { use t; } }";
        const auto gap = [&](const std::string& body) { return built_prop(head + "Row #main { " + body + " }", "gap", {{"yes", true}}); };
        const auto px = [](int n) { return Value::Px(n).to_text(); };
        CHECK_EQ(gap("Box { }"), px(9));
        CHECK_EQ(gap("Box { use s; }"), px(1));
        CHECK_EQ(gap("Box { gap: 7px; }"), px(7));
        CHECK_EQ(gap("Box { gap: 7px; use s; }"), px(1));
        CHECK_EQ(gap("Box { use s; gap: 7px; }"), px(7));
        CHECK_EQ(gap("Box { if $yes { use s; } gap: 7px; }"), px(7));
        CHECK_EQ(gap("Box { look: t; }"), px(2));
        CHECK_EQ(gap("Box { look: t; use s; }"), px(1));
        CHECK_EQ(gap("Box { use s; look: t; }"), px(1));
        CHECK_EQ(gap("Outer { look: t; }"), px(2));
        CHECK_EQ(gap("Outer { look: t; use s; }"), px(1));
        CHECK_EQ(gap("Named { gap: 7px; }"), px(2));          // parameter
        CHECK_EQ(gap("Named { gap: 7px; use s; }"), px(1));   // the style only applies to the root
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: a shorthand is worth the properties it covers")
    {
        const std::string styles = "style wide { padding: 16px; margin: 16px; border: 2px border; } style f { flex: 1 1 0; }";
        const auto prop = [&](const std::string& body, const std::string& name) {
            return built_prop(styles + "Row #main { Row { " + body + " } }", name);
        };
        const auto px = [](int n) { return Value::Px(n).to_text(); };
        CHECK_EQ(prop("padding: 16px; padding-left: 4px;", "padding-left"), px(4));
        CHECK_EQ(prop("padding-left: 4px; padding: 16px;", "padding-left"), "-");
        CHECK_EQ(prop("padding-left: 4px; use wide;", "padding-left"), "-");
        CHECK_EQ(prop("use wide; padding-left: 4px;", "padding-left"), px(4));
        CHECK_EQ(prop("margin-top: 4px; use wide;", "margin-top"), "-");
        CHECK_EQ(prop("border-bottom: 4px border; use wide;", "border-bottom"), "-");

        // `flex` and `grow`: split into flex-grow, flex-shrink and flex-basis.
        const auto flex = [&](const std::string& body) {
            return prop(body, "flex-grow") + " " + prop(body, "flex-shrink") + " " + prop(body, "flex-basis");
        };
        const std::string px120 = px(120);
        CHECK_EQ(flex(""), "- - -");
        CHECK_EQ(flex("flex: 1 2 120px;"), "1 2 " + px120);
        CHECK_EQ(prop("flex: 1 2 120px;", "flex"), "-");
        CHECK_EQ(flex("flex: 3;"), "3 0 auto");
        CHECK_EQ(flex("grow: 3;"), "3 0 auto");
        CHECK_EQ(prop("grow: 3;", "grow"), "-");
        CHECK_EQ(flex("flex: 1 2 120px; flex-shrink: 10;"), "1 10 " + px120);
        CHECK_EQ(flex("flex: 1 2 120px; flex-grow: 4; flex-basis: auto;"), "4 2 auto");
        CHECK_EQ(flex("grow: 3; flex-shrink: 10; flex-basis: 120px;"), "3 10 " + px120);
        CHECK_EQ(flex("flex-shrink: 10; flex: 1 2 120px;"), "1 2 " + px120);
        CHECK_EQ(flex("flex-shrink: 10; flex-basis: 120px; grow: 3;"), "3 0 auto");
        CHECK_EQ(flex("flex: 1 2 120px; grow: 3;"), "3 0 auto");
        CHECK_EQ(flex("grow: 2; use f;"), "1 1 0");
        CHECK_EQ(flex("use f; grow: 2;"), "2 0 auto");
        CHECK_EQ(flex("use f; flex-shrink: 10;"), "1 10 0");
        CHECK_EQ(flex("flex-shrink: 10; use f;"), "1 1 0");
        CHECK_EQ(flex("$n = 5; flex: $n 1 120px;"), "5 1 " + px120);
        CHECK_EQ(flex("flex: 1 2 120px; if true { flex-shrink: 10; }"), "1 10 " + px120);

        CHECK_EQ(prop("font: ui 16px;", "font-name"), "ui");
        CHECK_EQ(prop("font: ui 16px;", "font-size"), px(16));
        CHECK_EQ(prop("font: ui 16px;", "font"), "-");
        CHECK_EQ(prop("font: ui 16px; font-size: 15px;", "font-size"), px(15));
        CHECK_EQ(prop("font-size: 15px; font: ui 16px;", "font-size"), px(16));
        CHECK_EQ(prop("font-size: 15px; font: ui;", "font-size"), px(15));
        CHECK_EQ(prop("font: ui 16px; if true { font: ui; }", "font-size"), px(16));
        CHECK_EQ(prop("$f = ui 14px; font: $f;", "font-size"), px(14));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: styles named by a variable, warnings")
    {
        const std::string source = "style s { gap: 1px; icon-size: 2px; } style loop { gap: 3px; use $next; }"
                                   "component Box() { Row { } }"
                                   "Row #main { Row { gap: 9px; use $x; } Box { use $x; } }";
        const auto l = load(source, make_host());
        REQUIRE_MESSAGE(l.ok, l.errors());
        const auto check = [&](const nlohmann::json& data, int gap, const std::string& message) {
            RuntimeLog log;
            const Widget root = build_tree(l.program, l.program.nodes.at("main"), data, log);
            CHECK_EQ(root.children.at(0).props.at("gap").number(), gap);
            CHECK_FALSE(root.children.at(0).props.contains("icon-size"));
            CHECK_FALSE(root.children.at(1).props.contains("icon-size"));
            const auto warnings = log.take();
            REQUIRE_EQ(warnings.size(), (message.empty() ? 0 : 2));   // the node and the instance
            for (const auto& d : warnings) {
                CHECK_MESSAGE(d.message.find(message) != std::string::npos, d.message);
            }
        };
        check({{"x", "s"}}, 1, "property icon-size of style 's' not applicable to Row (");
        check({{"x", "nope"}}, 9, "unknown style 'nope'");
        check({{"x", 4}}, 9, "use: style name expected, not number");
        check({{"x", nlohmann::json::array({"s"})}}, 9, "use: style name expected, not array");
        check({{"x", nullptr}}, 9, "");

        RuntimeLog log;
        const Widget root = build_tree(l.program, l.program.nodes.at("main"), {{"x", "loop"}, {"next", "loop"}}, log);
        CHECK_EQ(root.children.at(0).props.at("gap").number(), 3);
        const auto warnings = log.take();
        REQUIRE_EQ(warnings.size(), 1);
        CHECK_EQ(warnings[0].message, "circular use of styles: loop -> loop");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: variables read from top to bottom, if without scope")
    {
        // Texts of the Label nodes of `source`, in tree order.
        const auto texts = [](const std::string& source, const nlohmann::json& data) {
            const auto l = load(source, make_host());
            REQUIRE_MESSAGE(l.ok, l.errors());
            RuntimeLog log;
            const Widget root = build_tree(l.program, l.program.nodes.at("main"), data, log);
            std::vector<std::string> out;
            const auto visit = [&](const Widget& w, const auto& self) -> void {
                if (w.type == "Label") {
                    out.push_back(w.props.at("text").to_text());
                }
                for (const auto& c : w.children) {
                    self(c, self);
                }
            };
            visit(root, visit);
            return out;
        };
        using Texts = std::vector<std::string>;
        const std::string x = "Label { text: \"{$x}\"; } ";

        CHECK_EQ(texts("$x = 10; component Foot() { " + x + "} Column #main { " + x + "Column { " + x + "$x = 1; " + x + "$x = 2; " + x +
                           "Row { " + x + "} Foot {} } " + x + "}",
                       {}),
                 (Texts{"10", "10", "1", "2", "2", "10", "10"}));
        CHECK_EQ(texts("Column #main { " + x + "$x = 1; " + x + "}", {{"x", 7}}), (Texts{"7", "1"}));
        CHECK_EQ(texts("Column #main { $a = $x; $x = 2; Label { text: \"{$a}\"; } }", {{"x", 7}}), Texts{"7"});
        CHECK_EQ(texts("Column #main { $x = 1; $x = ($x + 1); " + x + "}", {}), Texts{"2"});

        const std::string branch = "Column #main { $x = 1; if $c { $x = 5; " + x + "} " + x + "}";
        CHECK_EQ(texts(branch, {{"c", true}}), (Texts{"5", "5"}));
        CHECK_EQ(texts(branch, {{"c", false}}), Texts{"1"});
        // The node has its scope: the variable of the file does not change.
        const std::string outer = "$x = 1; Column #main { Row { if $c { $x = 5; } " + x + "} " + x + "}";
        CHECK_EQ(texts(outer, {{"c", true}}), (Texts{"5", "1"}));
        CHECK_EQ(texts(outer, {{"c", false}}), (Texts{"1", "1"}));
        // Each iteration starts again from the scope around it.
        CHECK_EQ(texts("$x = 1; Column #main { for $i in $l { if $i == 0 { $x = 5; } " + x + "} " + x + "}", {{"l", {0, 1}}}),
                 (Texts{"5", "1", "1"}));
        // A handler sees the variable where it is written.
        const auto l = load("Column #main { $x = 1; Button { on click: select($x); } on click: select($x); $x = 2; on click: select($x); }",
                            make_host());
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        const Widget root = build_tree(l.program, l.program.nodes.at("main"), {}, log);
        REQUIRE_EQ(root.handlers.size(), 2);
        CHECK_EQ(root.children[0].handlers[0].args[0], 1);
        CHECK_EQ(root.handlers[0].args[0], 1);
        CHECK_EQ(root.handlers[1].args[0], 2);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: arguments computed from $value at the event")
    {
        // Arguments of the call of the `event` handler of the only node of #main, `$value` being `value`.
        const auto args = [](const std::string& source, const nlohmann::json& value, const nlohmann::json& data = {}) {
            INFO(source);
            const auto l = load(source, make_host());
            REQUIRE_MESSAGE(l.ok, l.errors());
            RuntimeLog log;
            const Widget root = build_tree(l.program, l.program.nodes.at("main"), data, log);
            CHECK(log.take().empty());   // nothing is evaluated with `$value` at null
            REQUIRE_EQ(root.children.size(), 1);
            REQUIRE_EQ(root.children[0].handlers.size(), 1);
            std::vector<QueuedEvent> out;
            queue_event(root.children[0], root.children[0].handlers[0].event, value, out);
            REQUIRE_EQ(out.size(), 1);
            CHECK(log.take().empty());
            return out[0].args;
        };
        using Args = std::vector<nlohmann::json>;
        const auto slider = [](const std::string& call) { return "Row #main { Slider { on change: " + call + "; } }"; };
        CHECK_EQ(args(slider("volume(1, $value)"), 3), (Args{1, 3}));
        CHECK_EQ(args(slider("volume(1, ($value * 2))"), 3), (Args{1, 6}));
        CHECK_EQ(args(slider("volume(($value + 1), $value)"), 3), (Args{4, 3}));
        CHECK_EQ(args(slider("mute(!$value)"), false), Args{true});
        CHECK_EQ(args(slider("mute($value > 2)"), 3), Args{true});
        CHECK_EQ(args(slider("volume(1, $value ?? 4)"), nullptr), (Args{1, 4}));
        CHECK_EQ(args("Row #main { TextEdit { on change: rename(\"{$value}!\"); } }", "a"), Args{"a!"});

        // With the variables where the handler is written, and those of the loop.
        CHECK_EQ(args("$k = 10; Row #main { $x = 2; Slider { $y = $x; on change: volume(1, (($value * $y) + $k)); $y = 5; } $x = 7; }", 3),
                 (Args{1, 16}));
        CHECK_EQ(args("Row #main { for $t, $i in $l { Slider { on change: volume($i, ($value * $t.k)); } } }", 3, {{"l", {{{"k", 4}}}}}),
                 (Args{0, 12}));

        // Through `trigger`: value as is, computed, computed twice, known.
        const std::string in = "component In(event go) { Slider { on change: trigger go(($value * 2)); } }\n";
        CHECK_EQ(args(in + "Row #main { In { on go: volume(1, $value); } }", 3), (Args{1, 6}));
        CHECK_EQ(args(in + "Row #main { In { on go: volume(1, ($value + 1)); } }", 3), (Args{1, 7}));
        CHECK_EQ(args(in + "component Out(event up) { In { on go: trigger up(($value + 1)); } }\n"
                           "Row #main { Out { on up: rename(\"v{$value}\"); } }",
                      3),
                 Args{"v7"});
        CHECK_EQ(args("component C(event go) { Slider { on change: trigger go($value); } }\n"
                      "Row #main { C { on go: volume(1, ($value * 2)); } }",
                      3),
                 (Args{1, 6}));
        CHECK_EQ(args("component C($k, event go) { Button { on click: trigger go($k); } }\n"
                      "Row #main { C { k: 4; on go: volume(1, ($value * 2)); } }",
                      nullptr),
                 (Args{1, 8}));
        // An object passed by `trigger`, the action receives one of its fields.
        CHECK_EQ(args("component C($o, event go) { Button { on click: trigger go($o); } }\n"
                      "Row #main { C { o: $song; on go: rename($value.title); } }",
                      nullptr, {{"song", {{"title", "t"}}}}),
                 Args{"t"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("conditional expression: only the chosen value is evaluated")
    {
        const auto l = load("$t = ($c ? border : control); Column #main {\n"
                            "Label { text: ($c ? \"yes\" : $missing); color: $t; }\n"
                            "Label { text: \"{$n == 0 ? \\\"none\\\" : $n == 1 ? \\\"one\\\" : $n}\"; }\n"
                            "Slider { on change: volume(1, ($value > 5 ? 5 : $value)); } }",
                            make_host());
        REQUIRE_MESSAGE(l.ok, l.errors());
        const auto build = [&](const nlohmann::json& data, RuntimeLog& log) {
            return build_tree(l.program, l.program.nodes.at("main"), data, log);
        };
        const nlohmann::json yes = {{"c", true}, {"n", 0}};
        RuntimeLog log;
        const Widget root = build(yes, log);
        CHECK(log.take().empty());
        CHECK_EQ(root.children[0].props.at("text").text(), "yes");
        CHECK_EQ(root.children[0].props.at("color").text(), "border");
        CHECK_EQ(root.children[1].props.at("text").to_text(), "none");
        std::vector<QueuedEvent> out;
        queue_event(root.children[2], "change", 9, out);
        queue_event(root.children[2], "change", 3, out);
        REQUIRE_EQ(out.size(), 2);
        CHECK_EQ(out[0].args[1], 5);
        CHECK_EQ(out[1].args[1], 3);

        for (const auto& [n, text] : {std::pair{1, "one"}, {2, "2"}}) {
            const nlohmann::json no = {{"c", false}, {"n", n}};
            RuntimeLog warnings;
            const Widget w = build(no, warnings);
            CHECK_EQ(warnings.take().size(), 1);   // $missing
            CHECK_EQ(w.children[0].props.at("color").text(), "control");
            CHECK_EQ(w.children[1].props.at("text").to_text(), text);
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: paths, properties, repetitions, handlers")
    {
        const auto host = make_host();
        const auto l = load(R"(
Column #main {
    gap: 2px;
    for $item in $items {
        Button { text: $item; on click: pick($item); }
    }
}
)",
                            host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        const nlohmann::json data = {{"items", {"a", "b"}}};
        const Widget root = build_tree(l.program, l.program.nodes.at("main"), data, log);
        CHECK(log.take().empty());
        CHECK_EQ(root.type, "Column");
        CHECK_EQ(root.path, "main");
        REQUIRE(root.props.contains("gap"));
        CHECK_EQ(root.props.at("gap").number(), 2);
        CHECK(root.props.at("gap").is<Px>());
        REQUIRE_EQ(root.children.size(), 2);
        CHECK_EQ(root.children[1].props.at("text").text(), "b");
        REQUIRE_EQ(root.children[0].handlers.size(), 1);
        CHECK_EQ(root.children[0].handlers[0].action, "pick");
        CHECK_EQ(root.children[0].handlers[0].args, std::vector<nlohmann::json>{"a"});
        CHECK_FALSE(root.children[0].props.contains("height"));   // not written: the fallback of Button, read by get()
    }

    // ----------------------------------------------------------------------
    TEST_CASE("link_parents: each child points to its parent, a floating node to the node where it is written")
    {
        const auto l = load(R"(
Column #main {
    Row { Label { text: "a"; } Label { text: "b"; } }
    Overlay { Column { Dialog { title: "d"; Label { text: "c"; } } } }
}
)",
                            make_host());
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        CHECK(log.take().empty());
        link_parents(root);

        CHECK(root.is_root());
        CHECK_EQ(root.parent(), nullptr);
        REQUIRE_EQ(root.children.size(), 1);
        const Widget& row = root.children[0];
        CHECK_FALSE(row.is_root());
        CHECK_EQ(row.parent(), &root);
        REQUIRE_EQ(row.children.size(), 2);
        for (const Widget& label : row.children) {
            CHECK_EQ(label.parent(), &row);
        }

        REQUIRE_EQ(root.floating.size(), 1);
        const Widget& overlay = root.floating[0];
        CHECK_EQ(overlay.type, "Overlay");
        CHECK_EQ(overlay.parent(), &root);
        REQUIRE_EQ(overlay.children.size(), 1);
        const Widget& column = overlay.children[0];
        CHECK_EQ(column.parent(), &overlay);
        REQUIRE_EQ(column.floating.size(), 1);
        const Widget& dialog = column.floating[0];
        CHECK_EQ(dialog.type, "Dialog");
        CHECK_EQ(dialog.parent(), &column);
        REQUIRE_EQ(dialog.children.size(), 1);
        CHECK_EQ(dialog.children[0].parent(), &dialog);

        // Up to the root.
        const Widget* w = &dialog.children[0];
        int depth = 0;
        while (!w->is_root()) {
            w = w->parent();
            ++depth;
        }
        CHECK_EQ(w, &root);
        CHECK_EQ(depth, 4);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: missing global name, single warning")
    {
        auto host = make_host();
        const auto l = load("Column #main { Label { text: $nope; } Label { text: $nope; } }", host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        const auto d = log.take();
        CHECK_EQ(d.size(), 2);   // two different positions
        for (const auto& w : d)
            CHECK_EQ(w.severity, Diagnostic::Severity::Warning);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("apply_states: states win over the block, the strictest one property by property")
    {
        const auto host = make_host();
        const std::string head = "style s { gap: 1px; :hover { gap: 2px; rounding: 2px; } :pressed { gap: 3px; } }"
                                 "style t { gap: 5px; :hover { gap: 6px; } }"
                                 "style g { gap: 8px; }"
                                 "component C($x) { Row { use s; } }";
        RuntimeLog log;
        const auto prop = [&](const std::string& body, const char* name, const std::string& hovered, const std::string& pressed = "") {
            const auto l = load(head + "Row #m { " + body + " }", host);
            REQUIRE_MESSAGE(l.ok, l.errors());
            const nlohmann::json data = {{"yes", true}, {"no", false}, {"style", "s"}, {"five", 5}};
            Widget tree = build_tree(l.program, l.program.nodes.at("m"), data, log);
            apply_states(tree, std::vector{std::string(hovered)}, pressed);
            const auto& props = tree.children.at(0).props;
            const Value* v = props.find(name);
            return v ? v->to_text() : std::string("none");
        };
        const auto px = [](int n) { return Value::Px(n).to_text(); };
        const char* row = "m/row0";
        CHECK_EQ(prop("Row { use s; }", "gap", ""), px(1));
        CHECK_EQ(prop("Row { use s; }", "gap", row), px(2));
        CHECK_EQ(prop("Row { use s; }", "gap", row, row), px(3));
        CHECK_EQ(prop("Row { use s; }", "rounding", row, row), px(2));   // kept from :hover
        CHECK_EQ(prop("Row { use s; }", "rounding", ""), "none");
        CHECK_EQ(prop("Row { use s; gap: 9px; }", "gap", row), px(2));   // the state wins
        CHECK_EQ(prop("Row { use s t; }", "gap", row), px(6));
        CHECK_EQ(prop("Row { use t s; }", "gap", row), px(2));
        CHECK_EQ(prop("Row { :hover { gap: 7px; } use s; }", "gap", row), px(2));   // writing order within a state
        CHECK_EQ(prop("Row { use s; :hover { gap: 7px; } }", "gap", row), px(7));
        CHECK_EQ(prop("Row { use s; :hover { gap: 7px; } }", "gap", row, row), px(3));
        CHECK_EQ(prop("Row { :hover { use g; } }", "gap", row), px(8));
        CHECK_EQ(prop("Row { use $style; }", "gap", row), px(2));
        CHECK_EQ(prop("Row { if $yes { :hover { gap: 7px; } } }", "gap", row), px(7));
        CHECK_EQ(prop("Row { if $no { :hover { gap: 7px; } } }", "gap", row), "none");
        CHECK_EQ(prop("Row { border-left: 1px border; :hover { border: 0; } }", "border-left", row), "none");   // shorthand
        CHECK_EQ(prop("C { }", "gap", "m/c0"), px(2));
        CHECK_EQ(prop("C { gap: 9px; }", "gap", "m/c0"), px(2));
        CHECK_EQ(prop("C { :hover { gap: 7px; } }", "gap", "m/c0"), px(7));
        CHECK(log.take().empty());

        // Only checked when drawing: ignored, with a warning.
        CHECK_EQ(prop("Row { :hover { use $style; } }", "gap", row), px(1));
        auto warnings = log.take();
        REQUIRE_EQ(warnings.size(), 2);   // both state blocks of the style
        CHECK_NE(warnings[0].message.find("not allowed in a state block"), std::string::npos);
        CHECK_EQ(prop("Row { gap: 1px; :hover { gap: $five; } }", "gap", row), px(1));   // unit
        CHECK_EQ(log.take().size(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("apply_states: :disabled alone in a node that is not enabled, or in such a node")
    {
        const auto host = make_host();
        const std::string head = "style s { gap: 1px; :hover { gap: 2px; } :pressed { gap: 3px; } :disabled { gap: 4px; } }";
        RuntimeLog log;
        const auto gap = [&](const std::string& body, const char* path, const std::string& hovered = "", const std::string& pressed = "") {
            const auto l = load(head + "Row #m { " + body + " }", host);
            REQUIRE_MESSAGE(l.ok, l.errors());
            const nlohmann::json data = {{"yes", true}, {"no", false}};
            Widget tree = build_tree(l.program, l.program.nodes.at("m"), data, log);
            apply_states(tree, std::vector{std::string(hovered)}, pressed);
            const Widget* w = &tree;
            for (const std::size_t i : std::string_view(path) == "m/row0" ? std::vector<std::size_t>{0} : std::vector<std::size_t>{0, 0}) {
                w = &w->children.at(i);
            }
            const Value* v = w->props.find("gap");
            return v ? v->to_text() : std::string("none");
        };
        const auto px = [](int n) { return Value::Px(n).to_text(); };
        CHECK_EQ(gap("Row { use s; }", "m/row0"), px(1));
        CHECK_EQ(gap("Row { use s; enabled: $yes; }", "m/row0", "m/row0", "m/row0"), px(3));
        CHECK_EQ(gap("Row { use s; enabled: $no; }", "m/row0"), px(4));
        CHECK_EQ(gap("Row { use s; enabled: $no; }", "m/row0", "m/row0", "m/row0"), px(4));   // neither hovered nor pressed
        CHECK_EQ(gap("Row { use s; enabled: $nope; }", "m/row0"), px(4));                     // null: disabled
        CHECK_EQ(gap("Row { enabled: false; Row { use s; } }", "m/row0/row0"), px(4));        // inherited
        CHECK_EQ(gap("Row { enabled: false; Row { use s; enabled: true; } }", "m/row0/row0"), px(4));
        CHECK_EQ(gap("Row { enabled: false; gap: 9px; :hover { gap: 2px; } }", "m/row0", "m/row0"), px(9));
        log.take();

        // Neither in a state block of the node, checked on loading, nor in one of a style given by a variable.
        CHECK_FALSE(load("Row #m { Row { :hover { enabled: false; } } }", host).ok);
        CHECK_FALSE(load("style d { :disabled { enabled: true; } } Row #m { }", host).ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("apply_states: back to the initial properties, layout redone")
    {
        const auto host = make_host();
        const auto l =
            load("Row #m { align: start; Button { width: 20px; height: 10px; :hover { width: 50px; margin: 4px; } } Button { } }", host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        const nlohmann::json data = nlohmann::json::object();
        const DrawOptions options;
        const FrameContext frame{.assets = host.assets, .options = options, .log = log};
        Widget tree = build_tree(l.program, l.program.nodes.at("m"), data, log);
        link_parents(tree);
        const Rect area{0, 0, 200, 50};
        const Rect& button = tree.children.at(0).rect;
        const auto hover = [&](const char* path) { return apply_states(tree, std::vector<std::string>{"m", path}, ""); };
        CHECK_FALSE(hover(""));
        layout_tree(tree, area, frame);
        CHECK_EQ(button.w, 20);
        CHECK(hover("m/button0"));
        CHECK_FALSE(hover("m/button0"));
        layout_tree(tree, area, frame);
        CHECK_EQ(button.w, 50);
        CHECK_EQ(button.x, 4);
        CHECK(hover("m/button1"));
        layout_tree(tree, area, frame);
        CHECK_EQ(button.w, 20);
        CHECK_EQ(button.x, 0);    // margin of the state forgotten
        CHECK_FALSE(hover(""));   // button1 has no state block
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Builder::eval: scope, layout variables, then data")
    {
        const auto host = make_host();
        const auto l = load(R"(
$pad = 4px;
$e1 = ($w * 2 + $pad);
$e2 = "{$name}: {$count}";
$e3 = ($missing ?? 3);
$e4 = $missing;
$e5 = ($count > 1 ? $w : $pad);
)",
                            host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        const auto data = nlohmann::json{{"name", "tracks"}, {"count", 2}};
        RuntimeLog log;
        const auto builder = std::make_shared<Builder>(l.program, data, log);
        Builder::Scope scope;
        scope.variables["w"] = Value::Px(10);
        const auto eval = [&](const std::string& name) { return builder->eval(l.program.variables.at(name).values.at(0), scope); };

        CHECK_EQ(eval("e1"), Value::Px(24));
        CHECK_EQ(eval("e2").to_text(), "tracks: 2");
        CHECK_EQ(eval("e3"), Value::Number(3.0));
        CHECK(log.take().empty());   // `??` expects a missing value

        CHECK(eval("e4").is_null());
        CHECK_EQ(log.take().size(), 1);
        CHECK_EQ(eval("e5"), Value::Px(10));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Builder::eval: a component does not see the scope of its instance")
    {
        const auto host = make_host();
        const auto l = load("$e = $outer;", host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        const auto builder = std::make_shared<Builder>(l.program, nlohmann::json::object(), log);
        Builder::Scope outer;
        outer.variables["outer"] = Value::Number(1);
        const Builder::Scope child{.variables = {}, .parent = outer};
        const Builder::Scope component;   // no parent
        const auto& e = l.program.variables.at("e").values.at(0);

        CHECK_EQ(builder->eval(e, child), Value::Number(1.0));
        CHECK(builder->eval(e, component).is_null());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("cascade: type style, then block of the node")
    {
        Cascade c;
        const std::string row = "Row #main { Row { } }";
        CHECK_EQ(c.prop(row, "gap"), "-");   // nothing written: the fallback of the type, read by get()
        CHECK_EQ(c.prop("style Row { gap: 2px; padding: 2px; } " + row, "gap"), "2");
        CHECK_EQ(c.prop("style Row { gap: 2px; padding: 2px; } Row #main { Row { gap: 3px; } }", "gap"), "3");
        CHECK_EQ(c.prop("style Row { gap: 2px; padding: 2px; } Row #main { Row { gap: 3px; } }", "padding"), "2");
        // A named style used by the block is part of the block: it wins over the type style.
        CHECK_EQ(c.prop("style Row { gap: 2px; } style s { gap: 4px; } Row #main { Row { use s; } }", "gap"), "4");
        // The type style applies to the type of the node, not to its style.
        CHECK_EQ(c.prop("style Column { gap: 5px; } Row #main { Row { } }", "gap"), "-");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("cascade: in the block, the last one written wins, a use in its place")
    {
        Cascade c;
        const std::string styles = "style s { gap: 4px; } style t { gap: 5px; use s; } ";
        CHECK_EQ(c.prop(styles + "Row #main { Row { gap: 3px; use s; } }", "gap"), "4");
        CHECK_EQ(c.prop(styles + "Row #main { Row { use s; gap: 3px; } }", "gap"), "3");
        CHECK_EQ(c.prop(styles + "Row #main { Row { use s; use t; } }", "gap"), "4");   // t then its use of s
        CHECK_EQ(c.prop(styles + "Row #main { Row { use t s; } }", "gap"), "4");
        CHECK_EQ(c.prop(styles + "Row #main { Row { use null; } }", "gap"), "-");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("cascade: a shorthand stands for its properties, across the levels")
    {
        Cascade c;
        const std::string row_style = "style Row { padding: 1px; flex: 1 0 auto; } ";
        // A side written after the shorthand keeps it.
        CHECK_EQ(c.prop(row_style + "Row #main { Row { padding-top: 2px; } }", "padding"), "1");
        CHECK_EQ(c.prop(row_style + "Row #main { Row { padding-top: 2px; } }", "padding-top"), "2");
        // The shorthand erases the sides written before it, whatever the level.
        CHECK_EQ(c.prop("style Row { padding-top: 2px; } Row #main { Row { padding: 3px; } }", "padding-top"), "-");
        CHECK_EQ(c.prop("style Row { padding-top: 2px; } Row #main { Row { padding: 3px; } }", "padding"), "3");
        // `flex` is split; `grow` alone resets the other two.
        CHECK_EQ(c.prop(row_style + "Row #main { Row { } }", "flex-grow"), "1");
        CHECK_EQ(c.prop(row_style + "Row #main { Row { flex-shrink: 1; } }", "flex-grow"), "1");
        CHECK_EQ(c.prop("Row #main { Row { grow: 2; } }", "flex-grow"), "2");
        CHECK_EQ(c.prop("Row #main { Row { grow: 2; } }", "flex-basis"), "auto");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("cascade: nothing but what is written, the fallbacks are read by get()")
    {
        Cascade c;
        CHECK_EQ(c.prop("Row #main { Button { } }", "height"), "-");
        CHECK_EQ(c.prop("style Button { height: 30px; } Row #main { Button { } }", "height"), "30");
        CHECK_EQ(c.prop("Row #main { Button { height: 30px; } }", "height"), "30");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("build_tree: max - min of a Slider multiple of step; step ignored first, then the bounds")
    {
        const auto check = [](const std::string& source, const std::vector<std::string>& messages, const std::vector<std::string>& kept) {
            const auto l = load(source, make_host());
            REQUIRE_MESSAGE(l.ok, l.errors());
            RuntimeLog log;
            const Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
            const Widget& slider = root.children.at(0);
            std::vector<std::string> warnings;
            for (const auto& d : log.take()) {
                warnings.push_back(d.message);
            }
            CHECK_EQ(warnings, messages);
            for (const char* name : {"min", "max", "step"}) {
                CHECK_MESSAGE(slider.props.contains(name) == (std::ranges::find(kept, name) != kept.end()), source, " ", name);
            }
        };
        check("$s = 0.5; Row #main { Slider { min: 0; max: 2.5; step: $s; } }", {}, {"min", "max", "step"});
        check("$s = 0; Row #main { Slider { min: 0; max: 10; step: $s; } }", {"step: number > 0 expected, not 0; ignored"}, {"min", "max"});
        check("$s = 3; Row #main { Slider { min: 0; max: 10; step: $s; } }",
              {"step: max - min (10) is not a multiple of step (3); ignored"}, {"min", "max"});
        check(
            "$lo = 0.5; Row #main { Slider { min: $lo; max: 10; } }",
            {"min: max - min (9.5) is not a multiple of step (1); ignored", "max: max - min (9.5) is not a multiple of step (1); ignored"},
            {});
        check("$s = 4; Row #main { Slider { min: 0.5; max: 10; step: $s; } }",
              {"step: max - min (9.5) is not a multiple of step (4); ignored",
               "min: max - min (9.5) is not a multiple of step (1); ignored",
               "max: max - min (9.5) is not a multiple of step (1); ignored"},
              {});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("node_state: disabled first, then pressed, then hovered")
    {
        CHECK_EQ(node_state(false, true, true), ast::State::Disabled);
        CHECK_EQ(node_state(true, true, true), ast::State::Pressed);
        CHECK_EQ(node_state(true, false, true), ast::State::Hover);
        CHECK_EQ(node_state(true, false, false), ast::State::None);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("set_font: parts known by their value, weight and style set back, null for the four")
    {
        Properties properties;
        set_font(properties, Value::List({Value::Symbol("mono"), Value::Symbol("bold"), Value::Px(12)}));
        CHECK_EQ(properties[Property::font_name], Value::Symbol("mono"));
        CHECK_EQ(properties[Property::font_weight], Value::Symbol("bold"));
        CHECK_EQ(properties[Property::font_style], Value::Symbol("normal"));
        CHECK_EQ(properties[Property::font_size], Value::Px(12));

        // A size alone: the family kept, weight and style set back.
        set_font(properties, Value::Px(16));
        CHECK_EQ(properties[Property::font_name], Value::Symbol("mono"));
        CHECK_EQ(properties[Property::font_weight], Value::Symbol("regular"));
        CHECK_EQ(properties[Property::font_size], Value::Px(16));

        // null: the four set to null.
        set_font(properties, Value::Null());
        CHECK(properties[Property::font_name].is_null());
        CHECK(properties[Property::font_weight].is_null());
        CHECK(properties[Property::font_style].is_null());
        CHECK(properties[Property::font_size].is_null());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("set_property: flex and grow split, sides erased by their shorthand")
    {
        Properties properties;
        set_property(properties, Property::flex, Value::List({Value::Number(2), Value::Number(1), Value::Px(10)}));
        CHECK_EQ(properties[Property::flex_grow], Value::Number(2));
        CHECK_EQ(properties[Property::flex_shrink], Value::Number(1));
        CHECK_EQ(properties[Property::flex_basis], Value::Px(10));
        CHECK_FALSE(properties.contains(Property::flex));

        // `grow N`: N 0 auto.
        set_property(properties, Property::grow, Value::Number(3));
        CHECK_EQ(properties[Property::flex_grow], Value::Number(3));
        CHECK_EQ(properties[Property::flex_shrink], Value::Number(0));
        CHECK_EQ(properties[Property::flex_basis], Value::Symbol("auto"));

        // `padding` erases `padding-left` written before it; another property is written as it is.
        set_property(properties, Property::padding_left, Value::Px(4));
        set_property(properties, Property::padding, Value::Px(8));
        CHECK_FALSE(properties.contains(Property::padding_left));
        CHECK_EQ(properties[Property::padding], Value::Px(8));
    }
    // ----------------------------------------------------------------------
    TEST_CASE("choose_tabs and apply_states: the Tab shown is checked, :checked applied under the other states")
    {
        const auto host = make_host();
        const std::string head = "style t { rounding: 1px; :checked { rounding: 2px; padding: 2px; } :hover { rounding: 3px; } }";
        RuntimeLog log;
        const auto prop = [&](const std::string& block, const std::size_t tab, const char* name, const std::string& hovered = "",
                              const std::unordered_map<std::string, std::size_t>& kept = {}) {
            const auto l = load(head + "Tabs #m { " + block + " Tab { use t; } Tab { use t; } Tab { use t; } }", host);
            REQUIRE_MESSAGE(l.ok, l.errors());
            const nlohmann::json data = {{"no", false}};
            Widget tree = build_tree(l.program, l.program.nodes.at("m"), data, log);
            link_parents(tree);
            choose_tabs(tree, kept);
            apply_states(tree, std::vector{hovered}, "");
            const Value* v = tree.children.at(tab).props.find(name);
            return v ? v->to_text() : std::string("none");
        };
        const auto px = [](int n) { return Value::Px(n).to_text(); };

        // The first tab at first, then the one kept by the engine; `value` wins.
        CHECK_EQ(prop("", 0, "rounding"), px(2));
        CHECK_EQ(prop("", 1, "rounding"), px(1));
        CHECK_EQ(prop("", 1, "rounding", "", {{"m", 1}}), px(2));
        CHECK_EQ(prop("", 0, "rounding", "", {{"m", 1}}), px(1));
        CHECK_EQ(prop("value: 2;", 2, "rounding", "", {{"m", 1}}), px(2));
        CHECK_EQ(prop("value: 7;", 2, "rounding"), px(2));   // within the bounds
        CHECK_EQ(prop("", 2, "rounding", "", {{"other", 2}}), px(1));

        // :hover over :checked, what it does not write kept from :checked.
        CHECK_EQ(prop("", 0, "rounding", "m/tab0"), px(3));
        CHECK_EQ(prop("", 0, "padding", "m/tab0"), px(2));
        CHECK_EQ(prop("", 1, "rounding", "m/tab1"), px(3));
        CHECK_EQ(prop("", 1, "padding", "m/tab1"), "none");
        CHECK(log.take().empty());

        // A hidden tab is not shown: the first visible one.
        const auto l = load("Tabs #m { value: 0; Tab { visible: $no; } Tab { } }", host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        const nlohmann::json data = {{"no", false}};
        Widget tree = build_tree(l.program, l.program.nodes.at("m"), data, log);
        link_parents(tree);
        choose_tabs(tree, {});
        CHECK_FALSE(tree.children.at(0).checked);
        CHECK(tree.children.at(1).checked);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("open_tree_items: open from `open` or the kept state, checked when selected, :checked applied")
    {
        const auto host = make_host();
        const auto loaded = load("Tree #m { TreeItem { selected: true; :checked { rounding: 2px; } TreeItem { } } "
                                 "TreeItem { open: true; TreeItem { } } TreeItem { } }",
                                 host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        Widget tree = build_tree(loaded.program, loaded.program.nodes.at("m"), {}, log);
        link_parents(tree);

        // Closed at first, then the state kept by the engine; `open` written by the host.
        open_tree_items(tree, {});
        CHECK_FALSE(tree.children.at(0).open);
        CHECK(tree.children.at(1).open);
        open_tree_items(tree, {{"m/treeitem0", true}, {"m/treeitem1", false}});
        CHECK(tree.children.at(0).open);
        CHECK(tree.children.at(1).open);
        CHECK_FALSE(tree.children.at(2).open);

        // Selected: checked, its :checked block applied.
        CHECK(tree.children.at(0).checked);
        CHECK_FALSE(tree.children.at(1).checked);
        apply_states(tree, std::vector<std::string>{}, "");
        const Value* rounding = tree.children.at(0).props.find("rounding");
        REQUIRE(rounding);
        CHECK_EQ(rounding->to_text(), Value::Px(2).to_text());
        CHECK(log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("apply_states: Toggle and MenuItem checked by their value, :focus after :checked and before :hover")
    {
        const auto host = make_host();
        const auto loaded =
            load("Column #m { "
                 "Toggle { value: true; :checked { color: #ff0000; } } "
                 "Toggle { value: false; :checked { color: #ff0000; } } "
                 "TextEdit { rounding: 1px; :focus { rounding: 2px; padding: 2px; } :hover { rounding: 3px; } } "
                 "TextEdit { enabled: false; rounding: 1px; :focus { rounding: 2px; } } "
                 "ContextMenu { MenuItem { checked: true; :checked { rounding: 2px; } } MenuItem { :checked { rounding: 2px; } } } }",
                 host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        Widget tree = build_tree(loaded.program, loaded.program.nodes.at("m"), {}, log);
        link_parents(tree);
        const auto rounding = [&](const Widget& widget) {
            const Value* value = widget.props.find("rounding");
            return value ? value->to_text() : std::string("none");
        };
        const auto px = [](const int count) { return Value::Px(count).to_text(); };

        // Toggle: checked while its value is true.
        apply_states(tree, std::vector<std::string>{}, "");
        CHECK(tree.children.at(0).checked);
        CHECK(tree.children.at(0).props.find("color"));
        CHECK_FALSE(tree.children.at(1).checked);
        CHECK_FALSE(tree.children.at(1).props.find("color"));

        // MenuItem: checked while its `checked` is true.
        const Widget& menu = tree.floating.at(0);
        CHECK(menu.children.at(0).checked);
        CHECK_EQ(rounding(menu.children.at(0)), px(2));
        CHECK_FALSE(menu.children.at(1).checked);
        CHECK_EQ(rounding(menu.children.at(1)), "none");

        // TextEdit: :focus with the focus, :hover over it, what :hover does not write kept from :focus.
        const std::string edit = tree.children.at(2).path;
        CHECK_EQ(rounding(tree.children.at(2)), px(1));
        CHECK(apply_states(tree, std::vector<std::string>{}, "", edit));
        CHECK(tree.children.at(2).focused);
        CHECK_EQ(rounding(tree.children.at(2)), px(2));
        apply_states(tree, std::vector{edit}, "", edit);
        CHECK_EQ(rounding(tree.children.at(2)), px(3));
        CHECK_EQ(tree.children.at(2).props.find("padding")->to_text(), px(2));
        apply_states(tree, std::vector<std::string>{}, "");
        CHECK_FALSE(tree.children.at(2).focused);
        CHECK_EQ(rounding(tree.children.at(2)), px(1));

        // A disabled TextEdit with the focus: no :focus.
        const std::string disabled = tree.children.at(3).path;
        apply_states(tree, std::vector<std::string>{}, "", disabled);
        CHECK_FALSE(tree.children.at(3).focused);
        CHECK_EQ(rounding(tree.children.at(3)), px(1));
        CHECK(log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("set_property: background and background-position written in the properties that they cover")
    {
        Properties properties;
        const auto text = [&](const std::string& name) { return properties.at(name).to_text(); };

        // Color alone: the images removed.
        properties[Property::background_image] = Value::String("old");
        set_property(properties, "background", Value::Symbol("primary"));
        CHECK_EQ(text(Property::background_color), "primary");
        CHECK(properties.at(Property::background_image).is_null());
        CHECK_FALSE(properties.contains("background"));

        // Two layers: the color removed, one value per layer.
        const Value image = Value::Image();
        set_property(properties, "background",
                     Value::Layers({
                         {.values = {image, Value::Symbol("right")}, .after_slash = {Value::Px(8)}},
                         {.values = {image, Value::Symbol("no-repeat")}, .after_slash = {}},
                     }));
        CHECK_EQ(properties.at(Property::background_color).get<Color>()->a, 0);
        const auto repeats = background_layers(properties.at(Property::background_repeat));
        REQUIRE_EQ(repeats.size(), 2);
        CHECK_EQ(repeats[0].values[0].text(), "repeat");
        CHECK_EQ(repeats[1].values[0].text(), "no-repeat");
        CHECK_EQ(background_layers(properties.at(Property::background_size))[0].values[0], Value::Px(8));

        // Position on its two axes.
        set_property(properties, "background-position", Value::List({Value::Symbol("top"), Value::Symbol("left")}));
        CHECK_EQ(text(Property::background_position_x), "left");
        CHECK_EQ(text(Property::background_position_y), "top");
        set_property(properties, "background-position", Value::Null());
        CHECK_EQ(properties.at(Property::background_position_x), Value::Percent(0));

        // A wrong value: kept for the check of the units, the others unchanged.
        set_property(properties, "background-position", Value::Em(1));
        CHECK(properties.contains("background-position"));
        CHECK_EQ(properties.at(Property::background_position_x), Value::Percent(0));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("background from the data: a wrong value is a warning, the fallback of the type is kept")
    {
        const Host host = make_host();
        const Loaded loaded = load("Row #main { Button { background: $wrong; gap: $image; } }", host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        const Widget root = build_tree(loaded.program, loaded.program.nodes.at("main"), {{"wrong", 12}, {"image", nullptr}}, log);
        const std::vector<Diagnostic> warnings = log.take();
        REQUIRE_EQ(warnings.size(), 1);
        CHECK_NE(warnings[0].message.find("background: "), std::string::npos);
        CHECK_FALSE(root.children.at(0).props.contains("background"));
        CHECK_FALSE(root.children.at(0).props.contains("background-color"));
    }
}
