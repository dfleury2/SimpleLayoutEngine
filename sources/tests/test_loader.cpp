// Unit tests of internal/loader.hpp: the stages of the Loader called one by one (collect, resolve_references,
// check), and the types known on loading (infer).
#include "helpers.hpp"

#include <sle/internal/loader.hpp>

#include <doctest/doctest.h>

#include <string>
#include <variant>
#include <vector>

using namespace sle;
using namespace sle::test;

namespace {

// --------------------------------------------------------------------------
// Loader and the program it fills.
// --------------------------------------------------------------------------
struct Stage
{
    Host host = make_host();
    std::vector<Diagnostic> diagnostics;
    std::vector<ast::Document> docs;
    Program program;
    Loader loader{host.assets, host.actions, program, diagnostics};

    explicit Stage(const std::string& source) : docs(parse(source, diagnostics)) {}
};

// --------------------------------------------------------------------------
constexpr const char* kSource = R"(
$pad = 4px;
style card { padding: $pad; }
style Button { background: control; }
component Badge($text) { Label { text: $text; } }
Column #main { Row #top; }
Row #top { Badge { text: "x"; } }
Row #other { }
)";

// --------------------------------------------------------------------------
const ast::Expr& value_of(const Program& program, const std::string& variable)
{
    return program.variables.at(variable).values.at(0);
}

}   // namespace

TEST_SUITE("loader")
{
    // ----------------------------------------------------------------------
    TEST_CASE("collect: definitions gathered, references not resolved yet")
    {
        Stage s(kSource);
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);

        CHECK(s.loader.ok());
        CHECK(s.program.variables.contains("pad"));
        CHECK(s.program.styles.contains("card"));
        CHECK_NE(s.program.styles.find_type("Button"), nullptr);
        CHECK(s.program.components.contains("Badge"));
        CHECK_EQ(s.program.nodes.size(), 3);
        CHECK(s.program.roots.empty());
        CHECK(s.program.referenced.empty());
        CHECK(s.program.nodes.at("main").body.at(0).is<ast::NodeRef>());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("collect: a definition given twice, a file-level node without identifier")
    {
        Stage s("style card { } style card { } Row { }");
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);

        CHECK_FALSE(s.loader.ok());
        CHECK_EQ(s.diagnostics.size(), 2);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("resolve_references: references replaced by their node, roots of the main file")
    {
        Stage s(kSource);
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);
        s.loader.resolve_references();

        CHECK(s.loader.ok());
        CHECK(s.program.referenced.contains("top"));
        CHECK_EQ(s.program.roots, (std::vector<std::string>{"main", "other"}));
        const auto& ref = s.program.nodes.at("main").body.at(0);
        REQUIRE(ref.is<ast::Node>());
        CHECK_EQ(ref.get<ast::Node>()->id, "top");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("check: types and properties are only checked by this stage")
    {
        Stage s("Row #main { Label { colour: red; } Unknown { } }");
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);
        s.loader.resolve_references();
        REQUIRE(s.loader.ok());
        CHECK(s.diagnostics.empty());

        s.loader.check();
        CHECK_FALSE(s.loader.ok());
        CHECK_EQ(s.diagnostics.size(), 2);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("infer: units known on loading")
    {
        Stage s(R"(
$a = 4px;
$b = ($a + 2px);
$c = 50%;
$d = ($a > 1px);
$e = $missing;
$f = ($flag ? 4px : 8px);
$g = ($flag ? 4px : 50%);
)");
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);
        using Kind = Loader::StaticType::Kind;
        const Loader::Scopes none;

        const auto b = s.loader.infer(value_of(s.program, "b"), none);
        CHECK_EQ(b.kind, Kind::Number);
        CHECK(std::holds_alternative<Px>(b.unit));
        const auto c = s.loader.infer(value_of(s.program, "c"), none);
        CHECK_EQ(c.kind, Kind::Number);
        CHECK(std::holds_alternative<Percent>(c.unit));
        CHECK_EQ(s.loader.infer(value_of(s.program, "d"), none).kind, Kind::Other);
        CHECK_EQ(s.loader.infer(value_of(s.program, "e"), none).kind, Kind::Unknown);   // global scope
        CHECK_EQ(s.loader.infer(value_of(s.program, "f"), none), Loader::StaticType::number(Px{}));
        CHECK_EQ(s.loader.infer(value_of(s.program, "g"), none).kind, Kind::Other);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("infer: a variable of an inner scope hides the file-level one")
    {
        Stage s("$a = 4px; $b = $a;");
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);
        using Kind = Loader::StaticType::Kind;

        Loader::Scopes scopes(1);
        CHECK(std::holds_alternative<Px>(s.loader.infer(value_of(s.program, "b"), scopes).unit));
        scopes.back()["a"] = {Loader::StaticType::unknown()};   // parameter, loop variable
        CHECK_EQ(s.loader.infer(value_of(s.program, "b"), scopes).kind, Kind::Unknown);
        scopes.back()["a"] = {Loader::StaticType::number(Em{})};
        CHECK(std::holds_alternative<Em>(s.loader.infer(value_of(s.program, "b"), scopes).unit));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("may_write: a property written directly, in a state block, or through a used style")
    {
        Stage s(R"(
style base { min: 0; }
style direct { max: 10; }
style hovered { :hover { step: 2; } }
style through { use base; }
style dynamic { use $name; }
style none { use null; }
)");
        REQUIRE_MESSAGE(s.docs.size() == 1, errors(s.diagnostics));
        s.loader.collect(s.docs);
        const StyleSheet& sheet = s.program.styles;

        CHECK(may_write(sheet, sheet.find("direct"), "max"));
        CHECK_FALSE(may_write(sheet, sheet.find("direct"), "min"));
        CHECK(may_write(sheet, sheet.find("hovered"), "step"));
        CHECK(may_write(sheet, sheet.find("through"), "min"));
        CHECK_FALSE(may_write(sheet, sheet.find("through"), "max"));

        // A style named by a variable may write anything; `use null` nothing.
        CHECK(may_write(sheet, sheet.find("dynamic"), "max"));
        CHECK_FALSE(may_write(sheet, sheet.find("none"), "max"));
        CHECK_FALSE(may_write(sheet, nullptr, "max"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("merge_branches: unknown when only one branch creates the variable or when the types differ")
    {
        using Kind = Loader::StaticType::Kind;
        const Loader::StaticTypes pixels = {Loader::StaticType::number(Px{})};
        const Loader::StaticTypes ems = {Loader::StaticType::number(Em{})};

        Loader::ScopeTypes scope = {
            {"same", pixels},
            {"different", pixels},
            {"first_only", pixels},
        };
        const Loader::ScopeTypes other = {
            {"same", pixels},
            {"different", ems},
            {"second_only", ems},
        };
        Loader::merge_branches(scope, other);

        CHECK_EQ(scope.at("same"), pixels);
        CHECK_EQ(scope.at("different").front().kind, Kind::Unknown);
        CHECK_EQ(scope.at("first_only").front().kind, Kind::Unknown);
        CHECK_EQ(scope.at("second_only").front().kind, Kind::Unknown);
    }
}
