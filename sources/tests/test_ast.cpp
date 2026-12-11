// Unit tests of internal/ast.hpp: Pos, Indirect, Expr, Member, Document.
#include <sle/internal/ast.hpp>

#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <variant>

using namespace sle;

TEST_SUITE("ast")
{
    // ----------------------------------------------------------------------
    TEST_CASE("Pos::to_string: 'file:line:column'")
    {
        const ast::Pos p{"main.layout", 12, 5};
        CHECK_EQ(p.to_string(), "main.layout:12:5");
        CHECK_EQ(ast::Pos{}.to_string(), ":0:0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("default values")
    {
        const ast::Expr e;
        REQUIRE(e.is<ast::Literal>());
        CHECK(e.get<ast::Literal>()->value.is_null());
        CHECK_EQ(e.get<ast::Var>(), nullptr);

        const ast::Member m;
        REQUIRE(m.is<ast::Node>());
        CHECK(m.get<ast::Node>()->body.empty());
        CHECK_EQ(m.get<ast::Property>(), nullptr);

        CHECK_FALSE(ast::Handler{}.trigger);
        CHECK_FALSE(ast::If{}.has_else);
        CHECK(std::holds_alternative<ast::Import>(ast::Statement{}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Indirect: a value held apart, deeply copied")
    {
        ast::Indirect<std::string> a(std::string("a"));
        ast::Indirect<std::string> b = a;
        *b = "b";
        CHECK_EQ(*a, "a");
        CHECK_EQ(*b, "b");
        CHECK_EQ(b->size(), 1);

        a = b;
        *b = "c";
        CHECK_EQ(*a, "b");

        const ast::Indirect<std::string> moved = std::move(b);
        CHECK_EQ(*moved, "c");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("operators: text and comparison")
    {
        CHECK_EQ(op_text(ast::ComparisonOp(ast::LessEqual{})), "<=");
        CHECK_EQ(op_text(ast::EqualityOp(ast::NotEqual{})), "!=");
        CHECK_EQ(op_text(ast::LogicalOp(ast::Or{})), "||");

        CHECK(ast::Less{}(1, 2));
        CHECK_FALSE(ast::Less{}(2, 2));
        CHECK(ast::LessEqual{}(2, 2));
        CHECK(ast::Greater{}(std::string("b"), std::string("a")));
        CHECK(ast::GreaterEqual{}(2, 2));
        CHECK(ast::Equal{}(Value::Px(1), Value::Px(1)));
        CHECK(ast::NotEqual{}(Value::Px(1), Value::Dpx(1)));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("nodes are values: copies are deep")
    {
        ast::Node node{.pos = {}, .type = "Row", .id = {}, .body = {}};
        node.body.push_back({ast::Property{.pos = {}, .name = "gap", .values = {}}});

        ast::Node copy = node;
        std::get<ast::Property>(copy.body[0].variant).name = "padding";
        CHECK_EQ(node.body[0].get<ast::Property>()->name, "gap");

        const ast::Expr x{.variant = ast::Var{"x"}, .pos = {}};
        const ast::Expr sum{.variant = ast::Arithmetic{.op = Add{}, .left = x, .right = x}, .pos = {}};
        ast::Expr sum_copy = sum;
        std::get<ast::Arithmetic>(sum_copy.variant).left->variant = ast::Var{"y"};
        CHECK_EQ(sum.get<ast::Arithmetic>()->left->get<ast::Var>()->name, "x");
        CHECK_EQ(sum_copy.get<ast::Arithmetic>()->left->get<ast::Var>()->name, "y");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Document groups the statements of a file")
    {
        ast::Document doc;
        doc.file = "a.layout";
        doc.statements.resize(2);
        CHECK_EQ(doc.statements.size(), 2);
    }
}
