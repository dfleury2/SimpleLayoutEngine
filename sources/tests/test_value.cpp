// Unit tests of internal/value.hpp: numbers and units, Value, format_number, round_to, format_fixed,
// decimals_needed.
#include <sle/internal/value.hpp>

#include <doctest/doctest.h>

using namespace sle;

TEST_SUITE("value")
{
    // ----------------------------------------------------------------------
    TEST_CASE("unit_name names each unit")
    {
        CHECK_EQ(unit_name(Px{}), "px");
        CHECK_EQ(unit_name(Dpx{}), "dpx");
        CHECK_EQ(unit_name(Percent{}), "%");
        CHECK_EQ(unit_name(Em{}), "em");
        CHECK_EQ(unit_name(0.0), "unitless");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("quantity_type_name names each quantity type")
    {
        CHECK_EQ(quantity_type_name(0.0), "number");
        CHECK_EQ(quantity_type_name(Px{}), "px");
        CHECK_EQ(quantity_type_name(Dpx{}), "dpx");
        CHECK_EQ(quantity_type_name(Percent{}), "percent");
        CHECK_EQ(quantity_type_name(Em{}), "em");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("magnitude and same_unit")
    {
        CHECK_EQ(magnitude(Px{3}), 3);
        CHECK_EQ(magnitude(-2.0), -2);
        CHECK(same_unit(Px{1}, Px{2}));
        CHECK_FALSE(same_unit(Px{1}, Dpx{1}));
        CHECK_FALSE(same_unit(1.0, Percent{1}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("arithmetic: addition and subtraction of the same unit")
    {
        CHECK_EQ(arithmetic(Add{}, Px{1}, Px{2}), Quantity(Px{3}));
        CHECK_EQ(arithmetic(Subtract{}, 5.0, 2.0), Quantity(3.0));
        CHECK_FALSE(arithmetic(Add{}, Px{1}, Dpx{1}).has_value());
        CHECK_FALSE(arithmetic(Subtract{}, Px{1}, 1.0).has_value());
        CHECK_FALSE(arithmetic(Add{}, Em{1}, Px{1}).has_value());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("arithmetic: product and quotient")
    {
        CHECK_EQ(arithmetic(Multiply{}, 2.0, Px{3}), Quantity(Px{6}));
        CHECK_EQ(arithmetic(Multiply{}, Percent{10}, 2.0), Quantity(Percent{20}));
        CHECK_EQ(arithmetic(Multiply{}, Em{1.5}, 2.0), Quantity(Em{3}));
        CHECK_FALSE(arithmetic(Multiply{}, Px{1}, Px{1}).has_value());
        CHECK_EQ(arithmetic(Divide{}, Px{8}, 2.0), Quantity(Px{4}));
        CHECK_EQ(arithmetic(Divide{}, Px{8}, Px{2}), Quantity(4.0));
        CHECK_FALSE(arithmetic(Divide{}, 1.0, Px{1}).has_value());
        CHECK_EQ(arithmetic(Divide{}, Px{8}, 0.0), Quantity(Px{0}));   // division by zero
    }

    // ----------------------------------------------------------------------
    TEST_CASE("op_text: text of an operator")
    {
        CHECK_EQ(op_text(ArithmeticOp(Add{})), "+");
        CHECK_EQ(op_text(ArithmeticOp(Subtract{})), "-");
        CHECK_EQ(op_text(ArithmeticOp(Multiply{})), "*");
        CHECK_EQ(op_text(ArithmeticOp(Divide{})), "/");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("format_number removes useless zeros")
    {
        CHECK_EQ(format_number(3), "3");
        CHECK_EQ(format_number(-12), "-12");
        CHECK_EQ(format_number(1.5), "1.5");
        CHECK_EQ(format_number(0.125), "0.125");
        CHECK_EQ(format_number(2.0000001), "2");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("round_to and format_fixed: number of decimals clamped from 0 to 6")
    {
        CHECK_EQ(round_to(37.6, 0), 38);
        CHECK_EQ(round_to(0.374, 2), doctest::Approx(0.37));
        CHECK_EQ(round_to(-0.375, 1), doctest::Approx(-0.4));
        CHECK_EQ(round_to(1.5, -1), 2);   // clamped to 0
        CHECK_EQ(format_fixed(0.5, 2), "0.50");
        CHECK_EQ(format_fixed(2.5, 0), "3");
        CHECK_EQ(format_fixed(440, 1), "440.0");
        CHECK_EQ(format_fixed(-0.001, 2), "0.00");   // no "-0.00"
        CHECK_EQ(format_fixed(1.0 / 3, 9), "0.333333");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("decimals_needed: fewest decimals that write the number")
    {
        CHECK_EQ(decimals_needed(0), 0);
        CHECK_EQ(decimals_needed(-20000), 0);
        CHECK_EQ(decimals_needed(0.5), 1);
        CHECK_EQ(decimals_needed(-12.5), 1);
        CHECK_EQ(decimals_needed(0.1), 1);
        CHECK_EQ(decimals_needed(0.125), 3);
        CHECK_EQ(decimals_needed(0.0000001), kMaxDecimals + 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("factories and kind")
    {
        CHECK(Value::Null().is_null());
        CHECK(Value().is_null());
        CHECK(Value::Bool(true).is<bool>());
        CHECK(Value::Number(4).is<double>());
        CHECK(Value::Px(4).is<Px>());
        CHECK(Value::Dpx(4).is<Dpx>());
        CHECK(Value::Percent(4).is<Percent>());
        CHECK(Value::Em(4).is<Em>());
        CHECK(Value::Quantity(Dpx{2}).is<Dpx>());
        CHECK(Value::String("a").is<std::string>());
        CHECK(Value::Symbol("center").is<Symbol>());
        CHECK_EQ(*Value::Color(Color::rgb(0x112233)).get<Color>(), Color::rgb(0x112233));
        CHECK_EQ(Value::Px(4).get<Dpx>(), nullptr);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("quantity, number, text, data")
    {
        CHECK(Value::Px(4).is_quantity());
        CHECK_EQ(Value::Px(4).quantity(), Quantity(Px{4}));
        CHECK_FALSE(Value::String("4").quantity().has_value());
        CHECK_EQ(Value::Percent(50).number(), 50);
        CHECK_EQ(Value::String("x").number(), 0);
        CHECK_EQ(Value::String("a").text(), "a");
        CHECK_EQ(Value::Symbol("b").text(), "b");
        CHECK(Value::Number(1).text().empty());
        CHECK_EQ(Value::Number(1).data(), nullptr);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("from_list: a single element gives the element itself")
    {
        const Value one = Value::List({Value::Number(1)});
        CHECK(one.is<double>());
        const Value two = Value::List({Value::Number(1), Value::Number(2)});
        REQUIRE(two.is<Value::Values>());
        CHECK_EQ(two.get<Value::Values>()->size(), 2);
        CHECK(Value::List({}).is<Value::Values>());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("from_json converts scalars")
    {
        const nlohmann::json null_json, b = true, n = 2.5, s = "x";
        CHECK(Value::from_json(null_json).is_null());
        CHECK(Value::from_json(b).truthy());
        CHECK(Value::from_json(n).is<double>());
        CHECK_EQ(Value::from_json(n).number(), 2.5);
        CHECK_EQ(Value::from_json(s).text(), "x");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("from_json references arrays and objects without copying")
    {
        const nlohmann::json doc = {{"bars", {1, 2, 3}}};
        const Value bars = Value::from_json(doc["bars"]);
        REQUIRE_NE(bars.data(), nullptr);
        CHECK_EQ(bars.data(), &doc["bars"]);
        CHECK_EQ(bars.data()->size(), 3);
        CHECK_EQ(Value::from_json(doc).data(), &doc);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("truthy")
    {
        const nlohmann::json empty_array = nlohmann::json::array();
        CHECK_FALSE(Value::Null().truthy());
        CHECK_FALSE(Value::Bool(false).truthy());
        CHECK(Value::Bool(true).truthy());
        CHECK_FALSE(Value::Number(0).truthy());
        CHECK_FALSE(Value::Px(0).truthy());
        CHECK(Value::Number(-1).truthy());
        CHECK_FALSE(Value::String("").truthy());
        CHECK(Value::String("a").truthy());
        CHECK(Value::Symbol("s").truthy());
        CHECK(Value::Color(Color{}).truthy());
        CHECK(Value::from_json(empty_array).truthy());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("equality: kind, value and unit")
    {
        CHECK_EQ(Value::Null(), Value::Null());
        CHECK_EQ(Value::Px(1), Value::Px(1));
        CHECK_NE(Value::Px(1), Value::Dpx(1));
        CHECK_NE(Value::Px(1), Value::Number(1));
        CHECK_NE(Value::String("a"), Value::Symbol("a"));
        CHECK_EQ(Value::Symbol("a"), Value::Symbol("a"));
        const auto l1 = Value::List({Value::Number(1), Value::String("b")});
        const auto l2 = Value::List({Value::Number(1), Value::String("b")});
        const auto l3 = Value::List({Value::Number(1), Value::String("c")});
        CHECK_EQ(l1, l2);
        CHECK_NE(l1, l3);
        const nlohmann::json a = {1, 2}, b = {1, 2}, c = {3};
        CHECK_EQ(Value::from_json(a), Value::from_json(b));   // compared content
        CHECK_NE(Value::from_json(a), Value::from_json(c));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("to_text: displayed text")
    {
        CHECK(Value::Null().to_text().empty());
        CHECK_EQ(Value::Bool(true).to_text(), "true");
        CHECK_EQ(Value::Px(1.5).to_text(), "1.5");
        CHECK_EQ(Value::Percent(50).to_text(), "50");
        CHECK_EQ(Value::Color(Color::rgb(0xFF0080, 0x40)).to_text(), "#FF008040");
        CHECK_EQ(Value::Color(Color::rgb(0xFF0080)).to_text(), "#FF0080");
        CHECK_EQ(Value::List({Value::Number(1), Value::String("a")}).to_text(), "1 a");
        const nlohmann::json arr = {1, 2};
        CHECK_EQ(Value::from_json(arr).to_text(), "[1,2]");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("describe: readable kind for diagnostics")
    {
        const nlohmann::json arr = nlohmann::json::array(), obj = nlohmann::json::object();
        CHECK_EQ(Value::Null().describe(), "null");
        CHECK_EQ(Value::Number(1).describe(), "number");
        CHECK_EQ(Value::Px(1).describe(), "px");
        CHECK_EQ(Value::Dpx(1).describe(), "dpx");
        CHECK_EQ(Value::Percent(1).describe(), "percent");
        CHECK_EQ(Value::Em(1).describe(), "em");
        CHECK_EQ(Value::Symbol("x").describe(), "symbol 'x'");
        CHECK_EQ(Value::from_json(arr).describe(), "array");
        CHECK_EQ(Value::from_json(obj).describe(), "object");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("to_json: units as strings, colors in hexadecimal")
    {
        CHECK(Value::Null().to_json().is_null());
        CHECK_EQ(Value::Number(8).to_json(), 8.0);
        CHECK_EQ(Value::Px(8).to_json(), "8px");
        CHECK_EQ(Value::Dpx(1.5).to_json(), "1.5dpx");
        CHECK_EQ(Value::Percent(50).to_json(), "50%");
        CHECK_EQ(Value::Em(1.5).to_json(), "1.5em");
        CHECK_EQ(Value::Color(Color::rgb(0xA0B0C0)).to_json(), "#A0B0C0");
        CHECK_EQ(Value::Color(Color::rgb(0xA0B0C0, 0x80)).to_json(), "#A0B0C080");
        const auto list = Value::List({Value::Number(1), Value::Symbol("s")}).to_json();
        CHECK_EQ(list, nlohmann::json::array({1.0, "s"}));
        const nlohmann::json obj = {{"a", 1}};
        CHECK_EQ(Value::from_json(obj).to_json(), obj);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("items: flat view")
    {
        CHECK(Value::Null().items().empty());
        const Value one = Value::Number(1);
        REQUIRE_EQ(one.items().size(), 1);
        CHECK_EQ(&one.items()[0], &one);
        const Value two = Value::List({Value::Number(1), Value::Number(2)});
        CHECK_EQ(two.items().size(), 2);
        CHECK_EQ(two.items()[1].number(), 2);
    }
}
