// Unit tests of internal/parser.hpp: parse_document and the syntax tree it produces.
#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>

#include <string>
#include <variant>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
struct Parsed
{
    bool ok = false;
    ast::Document doc;
    std::vector<Diagnostic> diagnostics;
};

// --------------------------------------------------------------------------
Parsed parse(const std::string& source)
{
    Parsed p;
    p.ok = parse_document(source, "t.layout", p.doc, p.diagnostics);
    return p;
}

// --------------------------------------------------------------------------
// Alternative T of a statement, a member or an expression; exception if it is another one.
// --------------------------------------------------------------------------
template <class T>
const T& as(const ast::Statement& statement)
{
    return std::get<T>(statement);
}

// --------------------------------------------------------------------------
template <class T>
const T& as(const ast::Member& member)
{
    return std::get<T>(member.variant);
}

// --------------------------------------------------------------------------
template <class T>
const T& as(const ast::Expr& expr)
{
    return std::get<T>(expr.variant);
}

// --------------------------------------------------------------------------
// Body of the first node.
// --------------------------------------------------------------------------
const std::vector<ast::Member>& first_body(const Parsed& p)
{
    return as<ast::Node>(p.doc.statements.at(0)).body;
}

// --------------------------------------------------------------------------
// First value of the first property of the first node.
// --------------------------------------------------------------------------
const ast::Expr& first_value(const Parsed& p)
{
    return as<ast::Property>(first_body(p).at(0)).values.at(0);
}

// --------------------------------------------------------------------------
// Same, as a literal.
// --------------------------------------------------------------------------
const Value& first_literal(const Parsed& p)
{
    return as<ast::Literal>(first_value(p)).value;
}

}   // namespace

TEST_SUITE("parser")
{
    // ----------------------------------------------------------------------
    TEST_CASE("empty document")
    {
        const auto p = parse("");
        CHECK(p.ok);
        CHECK_EQ(p.doc.file, "t.layout");
        CHECK(p.doc.statements.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("file-level statements")
    {
        const auto p = parse(R"(
import "shared/theme.layout";
$pad = 4px;
style card { padding: $pad; }
style Button { color: text; }
component Badge($text, event change) { Label { text: $text; } }
Column #main { Row #top; }
)");
        REQUIRE(p.ok);
        REQUIRE_EQ(p.doc.statements.size(), 6);
        const auto& statements = p.doc.statements;
        CHECK_EQ(as<ast::Import>(statements[0]).path, "shared/theme.layout");
        CHECK_EQ(as<ast::Declaration>(statements[1]).name, "pad");
        const auto& card = as<ast::Style>(statements[2]);
        CHECK_EQ(card.name, "card");
        REQUIRE_EQ(card.body.size(), 1);
        const auto& padding = std::get<ast::Property>(card.body[0]);
        CHECK_EQ(padding.name, "padding");
        CHECK_EQ(as<ast::Var>(padding.values.at(0)).name, "pad");
        CHECK_EQ(as<ast::Style>(statements[3]).name, "Button");

        const auto& comp = as<ast::Component>(statements[4]);
        CHECK_EQ(comp.name, "Badge");
        CHECK_EQ(comp.params, std::vector<std::string>{"text"});
        CHECK_EQ(comp.events, std::vector<std::string>{"change"});

        const auto& node = as<ast::Node>(statements[5]);
        CHECK_EQ(node.type, "Column");
        CHECK_EQ(node.id, "main");
        REQUIRE_EQ(node.body.size(), 1);
        CHECK_EQ(as<ast::NodeRef>(node.body[0]).type, "Row");
        CHECK_EQ(as<ast::NodeRef>(node.body[0]).id, "top");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("import: anywhere at file level")
    {
        const auto p = parse("// é « » §\nimport \"a.layout\";\nimport \"shared/b.layout\";\nRow #a {}\nimport \"../c.layout\";");
        REQUIRE(p.ok);
        REQUIRE_EQ(p.doc.statements.size(), 4);
        CHECK_EQ(as<ast::Import>(p.doc.statements[0]).path, "a.layout");
        CHECK_EQ(as<ast::Import>(p.doc.statements[0]).pos.line, 2);
        CHECK_EQ(as<ast::Import>(p.doc.statements[0]).pos.column, 1);
        CHECK_EQ(as<ast::Import>(p.doc.statements[1]).path, "shared/b.layout");
        CHECK_EQ(as<ast::Import>(p.doc.statements[3]).path, "../c.layout");

        CHECK_FALSE(parse("import \"a.layout\"").ok);               // missing ";"
        CHECK_FALSE(parse("import a;").ok);                         // string expected
        CHECK_FALSE(parse("Row #a { import \"a.layout\"; }").ok);   // file level only
        CHECK_FALSE(parse("style s { import \"a.layout\"; }").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("positions: line and column")
    {
        const auto p = parse("\n  Row #a {\n    gap: 2px;\n  }");
        REQUIRE(p.ok);
        const auto& node = as<ast::Node>(p.doc.statements[0]);
        CHECK_EQ(node.pos.line, 2);
        CHECK_EQ(node.pos.column, 3);
        CHECK_EQ(node.pos.file, "t.layout");
        CHECK_EQ(as<ast::Property>(node.body[0]).pos.line, 3);
        CHECK_EQ(first_value(p).pos.line, 3);
        CHECK_EQ(first_value(p).pos.column, 10);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("numbers and units")
    {
        const auto p = parse("Row #a { margin: 1px 2dpx 50% 3; }");
        REQUIRE(p.ok);
        const auto& values = as<ast::Property>(first_body(p)[0]).values;
        REQUIRE_EQ(values.size(), 4);
        CHECK(as<ast::Literal>(values[0]).value.is<Px>());
        CHECK(as<ast::Literal>(values[1]).value.is<Dpx>());
        CHECK(as<ast::Literal>(values[2]).value.is<Percent>());
        CHECK_EQ(as<ast::Literal>(values[2]).value.number(), 50);
        CHECK(as<ast::Literal>(values[3]).value.is<double>());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("number out of range: error, not a silent 0")
    {
        const auto p = parse("Row #a { width: 1" + std::string(400, '0') + "px; }");
        CHECK_FALSE(p.ok);
        REQUIRE_EQ(p.diagnostics.size(), 1);
        CHECK_NE(p.diagnostics[0].message.find("invalid number"), std::string::npos);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("em unit")
    {
        const auto p = parse("Row #a { font-size: 1.5em; }");
        REQUIRE(p.ok);
        CHECK_EQ(first_literal(p), Value::Em(1.5));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("hexadecimal colors and rgb()")
    {
        auto p = parse("Row #a { background: #102030; }");
        REQUIRE(p.ok);
        CHECK_EQ(*first_literal(p).get<Color>(), Color::rgb(0x102030));

        p = parse("Row #a { background: #10203040; }");
        REQUIRE(p.ok);
        CHECK_EQ(*first_literal(p).get<Color>(), Color::rgb(0x102030, 0x40));

        p = parse("Row #a { background: rgb(1, 2, 3, 0.5); }");
        REQUIRE(p.ok);
        CHECK_EQ(as<ast::Rgb>(first_value(p)).args.size(), 4);

        p = parse("Row #a { background: #12345; }");
        CHECK_FALSE(p.ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("color functions: lighten, darken and mix, arguments as between parentheses, reserved names")
    {
        auto p = parse("Row #a { background: lighten($accent, 10%); border: 1px darken(control, ($k * 2)); }");
        REQUIRE(p.ok);
        const auto& lighten = as<ast::ColorFunction>(first_value(p));
        CHECK(lighten.kind == ast::ColorFunction::Kind::Lighten);
        CHECK_EQ(lighten.args.size(), 2);
        CHECK_EQ(std::string(lighten.name()), "lighten");

        p = parse("Row #a { background: mix(#ff0000, ($c ? primary : muted), 25%); }");
        REQUIRE(p.ok);
        const auto& mix = as<ast::ColorFunction>(first_value(p));
        CHECK(mix.kind == ast::ColorFunction::Kind::Mix);
        CHECK_EQ(mix.args.size(), 3);
        CHECK(mix.args[1].is<ast::Conditional>());

        CHECK_FALSE(parse("Row #a { background: mix(#ff0000, 25%); }").ok);   // two colors and an amount
        CHECK_FALSE(parse("Row #a { background: lighten(#ff0000); }").ok);
        const auto c = parse("Row #a { color: contrast($accent); }");
        REQUIRE(c.ok);
        CHECK(as<ast::ColorFunction>(first_value(c)).kind == ast::ColorFunction::Kind::Contrast);
        CHECK_EQ(as<ast::ColorFunction>(first_value(c)).colors(), 1);
        CHECK_FALSE(parse("Row #a { color: contrast(#ffffff, 10%); }").ok);
        CHECK_FALSE(parse("style mix { gap: 2px; }").ok);   // reserved name
        CHECK_FALSE(parse("style contrast { gap: 2px; }").ok);
        CHECK(parse("style mixer { gap: 2px; } Row #a { background: darken(darkened, 1%); }").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("strings: escapes and interpolation")
    {
        auto p = parse(R"(Label #a { text: "a\"b"; })");
        REQUIRE(p.ok);
        CHECK_EQ(first_literal(p).text(), "a\"b");

        p = parse(R"(Label #a { text: "x {$n} {{y}}"; })");
        REQUIRE(p.ok);
        const auto& parts = as<ast::Interp>(first_value(p)).parts;
        REQUIRE_EQ(parts.size(), 3);
        CHECK_EQ(as<ast::Literal>(parts[0]).value.text(), "x ");
        CHECK_EQ(as<ast::Var>(parts[1]).name, "n");
        CHECK_EQ(as<ast::Literal>(parts[2]).value.text(), " {y}");

        // Expressions placed in the file, after an escape and an accent.
        p = parse("Label #a {\n  text: \"\\\"\xC3\xA9\\\" { $song.title }\"; }");
        REQUIRE(p.ok);
        const auto& placed = as<ast::Interp>(first_value(p)).parts;
        REQUIRE_EQ(placed.size(), 2);
        CHECK_EQ(placed[1].pos.line, 2);
        CHECK_EQ(placed[1].pos.column, 23);
        CHECK_EQ(as<ast::Field>(placed[1]).base->pos.column, 18);

        CHECK_FALSE(parse(R"(Label #a { text: "x {"; })").ok);
        CHECK_FALSE(parse(R"(Label #a { text: "x }"; })").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("expressions: variables, fields, indexes, operators")
    {
        auto p = parse("Label #a { text: $song.bars[$i]; }");
        REQUIRE(p.ok);
        const auto& index = as<ast::Index>(first_value(p));
        const auto& bars = as<ast::Field>(*index.base);
        CHECK_EQ(bars.name, "bars");
        CHECK_EQ(as<ast::Var>(*bars.base).name, "song");
        CHECK_EQ(as<ast::Var>(*index.index).name, "i");

        p = parse("Row #a { gap: ($a + 2px * 3); }");
        REQUIRE(p.ok);
        const auto& sum = as<ast::Arithmetic>(first_value(p));
        CHECK_EQ(op_text(sum.op), "+");
        CHECK_EQ(as<ast::Var>(*sum.left).name, "a");
        CHECK_EQ(op_text(as<ast::Arithmetic>(*sum.right).op), "*");

        p = parse("Row #a { visible: !$x && $y ?? true; }");
        REQUIRE(p.ok);
        const auto& coalesce = as<ast::Coalesce>(first_value(p));
        const auto& both = as<ast::Logical>(*coalesce.left);
        CHECK_EQ(op_text(both.op), "&&");
        CHECK(as<ast::Not>(*both.left).operand->is<ast::Var>());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("conditional expression, only inside parentheses")
    {
        auto p = parse("Row #a { color: ($x ?? $y == 1 && $z ? amber : muted); }");
        REQUIRE(p.ok);
        const auto& c = as<ast::Conditional>(first_value(p));
        CHECK(c.condition->is<ast::Coalesce>());
        CHECK_EQ(as<ast::Symbol>(*c.then_value).name, "amber");
        CHECK_EQ(as<ast::Symbol>(*c.else_value).name, "muted");

        // To the right, and in the first value.
        p = parse("Row #a { gap: ($a ? 1px : $b ? 2px : 3px); }");
        REQUIRE(p.ok);
        CHECK(as<ast::Conditional>(first_value(p)).else_value->is<ast::Conditional>());
        p = parse("Row #a { gap: ($a ? $b ? 1px : 2px : 3px); }");
        REQUIRE(p.ok);
        CHECK(as<ast::Conditional>(first_value(p)).then_value->is<ast::Conditional>());

        for (const char* ok :
             {"gap: ($a ? -1 : $b - 2);", "gap: ($a?1px:2px);", "padding: 0 ($a ? 1px : 2px);", "gap: (($a ? 1 : 2) * 4px);",
              "gap: ($a ? (1px) : 2px);", "$x = ($a ? \"b\" : null);", "on click: f(($a ? 1 : 2), 3);", "color: rgb($a ? 1 : 2, 3, 4);",
              "if ($a ? $b : $c) { }", "for $i in ($a ? $b : $c) { }", "text: \"{$a ? 1 : 2}\";", "text: \"{$a ? \\\"x\\\" : $b}\";",
              "gap: $l[($a ? 0 : 1)];"}) {
            CHECK_MESSAGE(parse("Row #a { " + std::string(ok) + " }").ok, ok);
        }
        for (const char* bad : {"gap: $a ? 1px : 2px;", "gap: ($a ? 1px);", "gap: ($a ? : 2px);", "gap: ($a : 2px);",
                                "gap: ($a ? 1px 2px : 3px);", "gap: ($a ?? 1px : 2px);"}) {
            CHECK_MESSAGE(!parse("Row #a { " + std::string(bad) + " }").ok, bad);
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("every operator has its type")
    {
        const auto value = [](const std::string& op) { return first_value(parse("Row #a { gap: ($a " + op + " $b); }")); };
        for (const char* op : {"+", "-", "*", "/"}) {
            CHECK_MESSAGE(op_text(as<ast::Arithmetic>(value(op)).op) == op, op);
        }
        for (const char* op : {"<", "<=", ">", ">="}) {
            CHECK_MESSAGE(op_text(as<ast::Comparison>(value(op)).op) == op, op);
        }
        for (const char* op : {"==", "!="}) {
            CHECK_MESSAGE(op_text(as<ast::Equality>(value(op)).op) == op, op);
        }
        for (const char* op : {"&&", "||"}) {
            CHECK_MESSAGE(op_text(as<ast::Logical>(value(op)).op) == op, op);
        }
        CHECK(value("??").is<ast::Coalesce>());

        const auto p = parse("Row #a { gap: (-$a); visible: !$b; }");
        REQUIRE(p.ok);
        CHECK(first_value(p).is<ast::Negate>());
        CHECK(as<ast::Property>(first_body(p)[1]).values.at(0).is<ast::Not>());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("arithmetic only inside parentheses")
    {
        CHECK_FALSE(parse("Row #a { gap: $a + 2px; }").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("handlers: action call and trigger")
    {
        const auto p = parse(R"(
Button #a { on click: pick($i, 2); }
component C(event change) { Button { on click: trigger change(1); } }
)");
        REQUIRE(p.ok);
        const auto& h = as<ast::Handler>(first_body(p)[0]);
        CHECK_EQ(h.event, "click");
        CHECK_EQ(h.action, "pick");
        CHECK_FALSE(h.trigger);
        CHECK_EQ(h.args.size(), 2);

        const auto& button = as<ast::Node>(as<ast::Component>(p.doc.statements[1]).body[0]);
        const auto& t = as<ast::Handler>(button.body[0]);
        CHECK(t.trigger);
        CHECK_EQ(t.action, "change");

        CHECK_FALSE(parse("Button #a { on click: bad-name(); }").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("if / else if / else and for")
    {
        const auto p = parse(R"(
Column #a {
    if $x { Label { text: "1"; } } else if $y { Spacer {} } else { Spacer {} }
    for $item, $i in $items { Label { text: $item; } }
}
)");
        REQUIRE(p.ok);
        const auto& body = first_body(p);
        REQUIRE_EQ(body.size(), 2);
        const auto& first = as<ast::If>(body[0]);
        CHECK_EQ(as<ast::Var>(first.condition).name, "x");
        CHECK(first.has_else);
        REQUIRE_EQ(first.else_body.size(), 1);
        CHECK(as<ast::If>(first.else_body[0]).has_else);

        const auto& loop = as<ast::For>(body[1]);
        CHECK_EQ(loop.variable, "item");
        CHECK_EQ(loop.index, "i");
        CHECK_EQ(as<ast::Var>(loop.array).name, "items");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("use: list of values, like a property")
    {
        const auto p = parse("Row #a {\n  use dim ($c ? small : null) $s;\n  use-me: 1;\n  if $c { use card; }\n}");
        REQUIRE(p.ok);
        const auto& body = first_body(p);
        REQUIRE_EQ(body.size(), 3);
        const auto& use = as<ast::Use>(body[0]);
        CHECK_EQ(use.pos.line, 2);
        REQUIRE_EQ(use.values.size(), 3);
        CHECK_EQ(as<ast::Symbol>(use.values[0]).name, "dim");
        CHECK_EQ(use.values[0].pos.column, 7);
        CHECK(use.values[1].is<ast::Conditional>());
        CHECK_EQ(as<ast::Var>(use.values[2]).name, "s");
        CHECK_EQ(as<ast::Property>(body[1]).name, "use-me");   // `use` is only a keyword on its own
        CHECK_EQ(as<ast::Use>(as<ast::If>(body[2]).body.at(0)).values.size(), 1);

        for (const char* member : {
                 "use;",
                 "use card",
                 "use card, dim;",
                 "use Card;",
                 "use: card;",
                 "style: card;",   // `style` is no longer a property
                 "style card;",
             }) {
            CHECK_FALSE_MESSAGE(parse(std::string("Row #a { ") + member + " }").ok, member);
        }
        CHECK_FALSE(parse("use card;").ok);   // file level
    }

    // ----------------------------------------------------------------------
    TEST_CASE("style body: use and properties only, in order")
    {
        CHECK(parse("style s {}").ok);
        CHECK(parse("style s { gap: 1px; padding: 2px 3px; }").ok);

        const auto styles = parse("style s { use a b; gap: 1px; use c; } style Label { use a; }");
        REQUIRE(styles.ok);
        const auto& s = as<ast::Style>(styles.doc.statements.at(0));
        REQUIRE_EQ(s.body.size(), 3);
        CHECK_EQ(std::get<ast::Use>(s.body[0]).values.size(), 2);
        CHECK_EQ(std::get<ast::Property>(s.body[1]).name, "gap");
        CHECK_EQ(std::get<ast::Use>(s.body[2]).values.size(), 1);
        CHECK_EQ(as<ast::Style>(styles.doc.statements.at(1)).body.size(), 1);

        for (const char* member : {
                 "Label { text: \"x\"; }",
                 "Row #top;",
                 "if $x { gap: 1px; }",
                 "for $i in $items { gap: 1px; }",
                 "on click: play();",
                 "$c = 1px;",
                 "style: card;",
             }) {
            for (const char* name : {"s", "Label"}) {
                const auto p = parse(std::string("style ") + name + " {\n  gap: 1px;\n  " + member + "\n}");
                CHECK_FALSE_MESSAGE(p.ok, member);
                REQUIRE_FALSE(p.diagnostics.empty());
                CHECK_MESSAGE(p.diagnostics[0].line == 3, member);
            }
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("comments ignored")
    {
        CHECK(parse("// nothing\nRow #a { // here\n gap: 1px; }").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("syntax errors: positioned diagnostic")
    {
        const auto p = parse("Row #a {\n  gap 1px;\n}");
        CHECK_FALSE(p.ok);
        REQUIRE_FALSE(p.diagnostics.empty());
        CHECK_EQ(p.diagnostics[0].file, "t.layout");
        CHECK_EQ(p.diagnostics[0].line, 2);
        CHECK_EQ(p.diagnostics[0].severity, Diagnostic::Severity::Error);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("node identifier: must start with [a-z_]")
    {
        CHECK(parse("Row #_a {}").ok);
        CHECK_FALSE(parse("Row #1a {}").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("state blocks: in styles and blocks, use and properties only")
    {
        const auto p = parse("style s { gap: 1px; :hover { use a; gap: 2px; } } Row #m { :pressed { gap: 3px; } if $x { : hover {} } }");
        REQUIRE(p.ok);
        const auto& style = as<ast::Style>(p.doc.statements.at(0));
        REQUIRE_EQ(style.body.size(), 2);
        const auto& hover = std::get<ast::StateBlock>(style.body[1]);
        CHECK_EQ(hover.state, ast::State::Hover);
        REQUIRE_EQ(hover.items.size(), 2);
        CHECK_EQ(std::get<ast::Use>(hover.items[0]).values.size(), 1);
        CHECK_EQ(std::get<ast::Property>(hover.items[1]).name, "gap");
        const auto& node = as<ast::Node>(p.doc.statements.at(1));
        const auto* pressed = node.body.at(0).get<ast::StateBlock>();
        REQUIRE(pressed);
        CHECK_EQ(pressed->state, ast::State::Pressed);
        CHECK(node.body.at(1).get<ast::If>()->body.at(0).is<ast::StateBlock>());

        CHECK(parse("Row #hover { hover: 1; }").ok);   // `hover` is not a keyword
        for (const char* member : {
                 "Label { text: \"x\"; }",
                 "if $x { gap: 1px; }",
                 "on click: play();",
                 "$c = 1px;",
                 ":pressed { gap: 1px; }",
             }) {
            CHECK_FALSE_MESSAGE(parse(std::string("Row #m { :hover { ") + member + " } }").ok, member);
            CHECK_FALSE_MESSAGE(parse(std::string("style s { :hover { ") + member + " } }").ok, member);
        }
        CHECK_FALSE(parse("Row #m { :hover:pressed { gap: 1px; } }").ok);
        const auto unknown = parse("Row #m { :focused { gap: 1px; } }");
        CHECK_FALSE(unknown.ok);
        REQUIRE_EQ(unknown.diagnostics.size(), 1);
        CHECK_NE(unknown.diagnostics[0].message.find("unknown state ':focused'"), std::string::npos);
    }

    // --------------------------------------------------------------------------
    TEST_CASE("number_value: number with its unit, nothing for another text")
    {
        CHECK_EQ(number_value("12"), Value::Number(12));
        CHECK_EQ(number_value("-1.5"), Value::Number(-1.5));
        CHECK_EQ(number_value("8px"), Value::Px(8));
        CHECK_EQ(number_value("1dpx"), Value::Dpx(1));
        CHECK_EQ(number_value("50%"), Value::Percent(50));
        CHECK_EQ(number_value("1.5em"), Value::Em(1.5));
        CHECK_FALSE(number_value("px"));
        CHECK_FALSE(number_value("12pt"));
        CHECK_FALSE(number_value("1.2.3"));
    }

    // --------------------------------------------------------------------------
    TEST_CASE("unescape: \\n gives a line break, another escaped character itself")
    {
        CHECK_EQ(unescape("plain"), "plain");
        CHECK_EQ(unescape("a\\nb"), "a\nb");
        CHECK_EQ(unescape("say \\\"hi\\\""), "say \"hi\"");
        CHECK_EQ(unescape("back\\\\slash"), "back\\slash");
        CHECK_EQ(unescape("end\\"), "end\\");
        CHECK_EQ(escaped_offset("a\\nb\\\"c", 1), 1);
        CHECK_EQ(escaped_offset("a\\nb\\\"c", 2), 3);
        CHECK_EQ(escaped_offset("a\\nb\\\"c", 4), 6);
        CHECK_EQ(escaped_offset("ab", 5), 2);
    }

    // --------------------------------------------------------------------------
    TEST_CASE("split_interpolation: texts and expressions, doubled braces, errors")
    {
        const auto text = [](const std::string& value) {
            return StringPiece{
                .text = value,
                .expression = false,
            };
        };
        const auto expression = [](const std::string& source, const std::size_t offset) {
            return StringPiece{
                .text = source,
                .expression = true,
                .offset = offset,
            };
        };

        const SplitString greeting = split_interpolation("Hello {$name}!");
        CHECK(greeting.error.empty());
        CHECK_EQ(greeting.pieces, std::vector{text("Hello "), expression("$name", 7), text("!")});

        const SplitString braces = split_interpolation("{{x}} {$a}{$b}");
        CHECK(braces.error.empty());
        CHECK_EQ(braces.pieces, std::vector{text("{x} "), expression("$a", 7), expression("$b", 11)});

        // Errors: the pieces before them, the text in progress dropped.
        const SplitString lone = split_interpolation("{$a} b } c");
        CHECK_EQ(lone.error, "lone brace '}' in a string");
        CHECK_EQ(lone.pieces, std::vector{expression("$a", 1)});
        const SplitString unclosed = split_interpolation("a {$b");
        CHECK_EQ(unclosed.error, "unclosed brace '{' in a string");
        CHECK(unclosed.pieces.empty());
    }

    // --------------------------------------------------------------------------
    TEST_CASE("state_of: the five states, nothing for another name")
    {
        CHECK_EQ(state_of("hover"), ast::State::Hover);
        CHECK_EQ(state_of("pressed"), ast::State::Pressed);
        CHECK_EQ(state_of("disabled"), ast::State::Disabled);
        CHECK_EQ(state_of("checked"), ast::State::Checked);
        CHECK_EQ(state_of("focus"), ast::State::Focus);
        CHECK_FALSE(state_of("focused"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("image(): file of a property, listed in the document; `image` alone stays a name")
    {
        const Parsed parsed = parse("$logo = image(\"logo.png\"); Image #main { image: image ( \"a.png\" ); fit: image; }");
        REQUIRE(parsed.ok);
        REQUIRE_EQ(parsed.doc.images.size(), 2);
        CHECK_EQ(parsed.doc.images[0]->path, "logo.png");
        CHECK_EQ(parsed.doc.images[1]->path, "a.png");
        const auto& body = as<ast::Node>(parsed.doc.statements.at(1)).body;
        CHECK_EQ(as<ast::Image>(as<ast::Property>(body.at(0)).values.at(0)).source, parsed.doc.images[1]);
        CHECK_EQ(as<ast::Symbol>(as<ast::Property>(body.at(1)).values.at(0)).name, "image");

        CHECK_FALSE(parse("Image #main { image: image(\"{$name}.png\"); }").ok);
        CHECK_FALSE(parse("Image #main { image: image(logo); }").ok);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("layers of a property: values one after the other, separators at their places")
    {
        const Parsed parsed = parse("Row #main { background: a b / c, d; gap: 1px 2px; }");
        REQUIRE(parsed.ok);
        const auto& layers = as<ast::Property>(first_body(parsed).at(0));
        CHECK_EQ(layers.values.size(), 4);
        REQUIRE_EQ(layers.separators.size(), 2);
        CHECK_EQ(layers.separators[0].kind, ast::Separator::Kind::Slash);
        CHECK_EQ(layers.separators[0].index, 2);
        CHECK_EQ(layers.separators[1].kind, ast::Separator::Kind::Comma);
        CHECK_EQ(layers.separators[1].index, 3);
        CHECK(as<ast::Property>(first_body(parsed).at(1)).separators.empty());

        // Neither in a declaration, nor without a value.
        CHECK_FALSE(parse("$x = a, b;").ok);
        CHECK_FALSE(parse("Row #main { background: a,; }").ok);
        CHECK_FALSE(parse("Row #main { background: a / b / c; }").ok);
    }
}
