// Unit tests of internal/stylesheet.hpp: named and type styles, written names, cycles, styles used by a type, default
// style sheet of the engine.
#include <sle/internal/parser.hpp>
#include <sle/internal/program.hpp>
#include <sle/internal/stylesheet.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Style sheet of the `style` statements of `source`, without checks; `diagnostics`: those of add().
// --------------------------------------------------------------------------
struct Sheet
{
    ast::Document document;
    StyleSheet sheet;
    std::vector<Diagnostic> diagnostics;

    explicit Sheet(const std::string& source)
    {
        REQUIRE(parse_document(source, "t.layout", document, diagnostics));
        for (const auto& st : document.statements) {
            if (const auto* style = std::get_if<ast::Style>(&st)) {
                sheet.add(*style, diagnostics);
            }
        }
    }

    // `use` of the first node of the document.
    [[nodiscard]] const ast::Use& use() const
    {
        for (const auto& st : document.statements) {
            if (const auto* node = std::get_if<ast::Node>(&st)) {
                return *node->body.at(0).get<ast::Use>();
            }
        }
        FAIL("no node");
        throw;
    }

    // Messages of check_used for `use()` on `type`, the values accepted.
    [[nodiscard]] std::vector<std::string> used_errors(const std::string& type, bool in_state = false) const
    {
        std::vector<Diagnostic> d;
        const bool ok = sheet.check_used(use(), type, in_state, {}, d);
        CHECK_EQ(ok, d.empty());
        std::vector<std::string> messages;
        for (const auto& diagnostic : d) {
            messages.push_back(diagnostic.message);
        }
        return messages;
    }
};

}   // namespace

TEST_SUITE("stylesheet")
{
    // ----------------------------------------------------------------------
    TEST_CASE("is_type_style: uppercase initial")
    {
        CHECK(StyleSheet::is_type_style("Button"));
        CHECK_FALSE(StyleSheet::is_type_style("button"));
        CHECK_FALSE(StyleSheet::is_type_style("big-title"));
        CHECK_FALSE(StyleSheet::is_type_style(""));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("add, find and find_type: two separate tables")
    {
        Sheet s("style card { gap: 1px; } style Row { gap: 2px; } style Row { gap: 3px; } style card { gap: 4px; }");
        REQUIRE_EQ(s.diagnostics.size(), 2);
        CHECK_EQ(s.diagnostics[0].message, "style 'Row' already defined at t.layout:1:26");
        CHECK_EQ(s.diagnostics[1].message, "style 'card' already defined at t.layout:1:1");
        CHECK_EQ(s.sheet.named().size(), 1);
        CHECK_EQ(s.sheet.typed().size(), 1);
        REQUIRE(s.sheet.find("card"));
        CHECK_EQ(s.sheet.find("card")->pos.column, 1);   // the first definition stays
        CHECK_EQ(s.sheet.find("Row"), nullptr);
        CHECK_EQ(s.sheet.find_type("card"), nullptr);
        REQUIRE(s.sheet.find_type("Row"));
        CHECK(s.sheet.contains("card"));
        CHECK_FALSE(s.sheet.empty());
        CHECK(StyleSheet{}.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("for_each_style: written names, all branches, not the variables")
    {
        Sheet s("Row #m { use a ($yes ? b : ($no ? c : null)) ($x ?? d) $name; }");
        std::vector<std::string> names;
        StyleSheet::for_each_style(s.use(), [&](const std::string& name, const ast::Pos&) { names.push_back(name); });
        CHECK_EQ(names, (std::vector<std::string>{"a", "b", "c", "d"}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("for_each_use: those of the body and of the state blocks")
    {
        Sheet s("style a { use b; gap: 1px; :hover { use c; } }");
        int count = 0;
        StyleSheet::for_each_use(*s.sheet.find("a"), [&](const ast::Use&) { ++count; });
        CHECK_EQ(count, 2);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_cycles: one error per loop, through state blocks and conditions")
    {
        std::vector<Diagnostic> d;
        CHECK(Sheet("style a { use b; } style b { use c; } style c { gap: 1px; }").sheet.check_cycles(d));
        CHECK(d.empty());

        CHECK_FALSE(Sheet("style a { use b; } style b { :hover { use ($x ? a : null); } }").sheet.check_cycles(d));
        REQUIRE_EQ(d.size(), 1);
        CHECK_EQ(d[0].message, "circular use of styles: a -> b -> a");

        d.clear();
        CHECK_FALSE(Sheet("style a { use a; }").sheet.check_cycles(d));
        REQUIRE_EQ(d.size(), 1);
        CHECK_EQ(d[0].message, "circular use of styles: a -> a");

        d.clear();
        CHECK(Sheet("style a { use $name; }").sheet.check_cycles(d));   // not known on loading
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_used: properties applicable to the type of the node")
    {
        const Sheet s("style a { gap: 4px; use b; } style b { text: \"x\"; } Row #m { use a; }");
        CHECK_EQ(s.used_errors("Row"), std::vector<std::string>{"property text of style 'a -> b' not applicable to Row (t.layout:1:62)"});
        CHECK_EQ(s.used_errors("Label"), std::vector<std::string>{"property gap of style 'a' not applicable to Label (t.layout:1:62)"});
        CHECK(Sheet("style a { gap: 4px; } Row #m { use a unknown; }").used_errors("Row").empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_used: state blocks neither in a state block nor in an Overlay or a Dialog")
    {
        const Sheet s("style a { :hover { background: muted; } } Row #m { use a; }");
        CHECK(s.used_errors("Row").empty());
        CHECK_EQ(s.used_errors("Row", true), std::vector<std::string>{"style 'a' has a state block: not allowed in a state block"});
        CHECK_EQ(s.used_errors("Overlay"), std::vector<std::string>{"state block of style 'a' not allowed in Overlay (t.layout:1:52)"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check_used: values given to the check, with the property of the type, once per style")
    {
        const Sheet s("style a { gap: 4px; use b; } style b { background: control; } Row #m { use a b; }");
        std::vector<std::string> seen;
        std::vector<Diagnostic> d;
        const auto check = [&](const ast::Property& prop, const PropSpec& spec) {
            seen.push_back(prop.name);
            CHECK_EQ(spec.kind, (prop.name == "gap" ? PropKind::Length : PropKind::Background));
            return prop.name != "background";
        };
        CHECK_FALSE(s.sheet.check_used(s.use(), "Row", false, check, d));
        CHECK_EQ(seen, (std::vector<std::string>{"gap", "background"}));   // b reached twice, checked once
        CHECK(d.empty());                                                  // the check reports its own errors
    }
}
