// Unit tests of internal/background.hpp: layers of the background properties, their parts, place of the images.
#include <sle/internal/background.hpp>
#include <sle/internal/properties.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
Value symbol(const std::string& name)
{
    return Value::Symbol(name);
}

// --------------------------------------------------------------------------
// Values as text, one after the other.
// --------------------------------------------------------------------------
std::string text(const Value::Values& values)
{
    std::string out;
    for (const Value& value : values) {
        out += (out.empty() ? "" : " ") + value.to_text();
    }

    return out;
}

// --------------------------------------------------------------------------
// "x | y" of a position, or its error.
// --------------------------------------------------------------------------
std::string split(const Value::Values& values)
{
    const BackgroundPosition position = split_background_position(values);

    return position.error.empty() ? text(position.x) + " | " + text(position.y) : "error";
}

// --------------------------------------------------------------------------
bool accepted(const std::string& name, const Value::Values& values, const Value::Values& after_slash = {}, const bool last = true)
{
    return !background_layer_error(name, {.values = values, .after_slash = after_slash}, last);
}

}   // namespace

TEST_SUITE("background")
{
    // ----------------------------------------------------------------------
    TEST_CASE("background_layers: one layer for a plain value, nested lists flattened, null kept")
    {
        const auto one = background_layers(Value::List({symbol("left"), Value::Px(8)}));
        REQUIRE_EQ(one.size(), 1);
        CHECK_EQ(one[0].values.size(), 2);
        CHECK(background_layers(Value::Null())[0].values.at(0).is_null());

        // `$corner no-repeat, null`, with `$corner` a list.
        const Value corner = Value::List({symbol("right"), symbol("bottom")});
        const auto two = background_layers(Value::Layers({
            {.values = {corner, symbol("no-repeat")}, .after_slash = {}},
            {.values = {Value::Null()}, .after_slash = {}},
        }));
        REQUIRE_EQ(two.size(), 2);
        CHECK_EQ(two[0].values.size(), 3);
        CHECK(two[1].values.at(0).is_null());
        CHECK(two[1].after_slash.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("split_background_position: one to four values")
    {
        CHECK_EQ(split({symbol("right")}), "right | center");
        CHECK_EQ(split({symbol("top")}), "center | top");
        CHECK_EQ(split({Value::Percent(25)}), text({Value::Percent(25)}) + " | center");
        CHECK_EQ(split({symbol("center")}), "center | center");

        // Two: `x y`, two keywords in any order.
        CHECK_EQ(split({symbol("top"), symbol("right")}), "right | top");
        CHECK_EQ(split({symbol("center"), symbol("left")}), "left | center");
        CHECK_EQ(split({symbol("left"), Value::Px(8)}), "left | " + text({Value::Px(8)}));
        CHECK_EQ(split({Value::Px(8), symbol("left")}), "error");
        CHECK_EQ(split({symbol("top"), Value::Px(8)}), "error");
        CHECK_EQ(split({symbol("left"), symbol("right")}), "error");

        // Three and four: each side with its distance.
        CHECK_EQ(split({symbol("right"), Value::Px(8), symbol("center")}), "right " + text({Value::Px(8)}) + " | center");
        CHECK_EQ(split({symbol("bottom"), Value::Px(1), symbol("right"), Value::Px(2)}),
                 "right " + text({Value::Px(2)}) + " | bottom " + text({Value::Px(1)}));
        CHECK_EQ(split({symbol("center"), Value::Px(8), symbol("top")}), "error");
        CHECK_EQ(split({symbol("left"), Value::Px(8), symbol("right"), Value::Px(8)}), "error");
        CHECK_EQ(split({}), "error");
        CHECK_EQ(split({Value::Em(1)}), "error");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("split_background_layer: parts in any order, those not written at their initial value")
    {
        const Value image = Value::Image();
        const BackgroundParts parts = split_background_layer({
            .values = {symbol("no-repeat"), image, symbol("right"), Value::Px(8), symbol("bottom"), Value::Px(4)},
            .after_slash = {Value::Px(48), symbol("content-box"), symbol("primary")},
        });
        REQUIRE_MESSAGE(parts.error.empty(), parts.error);
        CHECK(parts.image.is<ImagePtr>());
        CHECK_EQ(text(parts.x), text({symbol("right"), Value::Px(8)}));
        CHECK_EQ(text(parts.y), text({symbol("bottom"), Value::Px(4)}));
        CHECK_EQ(text(parts.size), text({Value::Px(48)}));
        CHECK_EQ(parts.repeat.text(), "no-repeat");
        CHECK_EQ(parts.origin.text(), "content-box");
        REQUIRE(parts.color);
        CHECK_EQ(parts.color->text(), "primary");

        // Color alone.
        const BackgroundParts color = split_background_layer({.values = {Value::Color(Color::rgb(0x202020))}, .after_slash = {}});
        CHECK(color.image.is_null());
        CHECK_EQ(color.repeat.text(), "repeat");
        CHECK_EQ(text(color.x), text({Value::Percent(0)}));
        CHECK(color.color.has_value());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("background_layer_error: shorthand")
    {
        const std::string& name = Property::background;
        const Value image = Value::Image();
        CHECK(accepted(name, {image, symbol("center")}, {symbol("cover")}));
        CHECK(accepted(name, {symbol("center")}, {symbol("auto"), Value::Percent(50), symbol("no-repeat")}));
        CHECK_FALSE(accepted(name, {image, image}));
        CHECK_FALSE(accepted(name, {symbol("left"), image, symbol("top")}));      // position written in two places
        CHECK_FALSE(accepted(name, {image}, {symbol("cover")}));                  // size without a position
        CHECK_FALSE(accepted(name, {symbol("center")}, {symbol("no-repeat")}));   // no size after `/`
        CHECK_FALSE(accepted(name, {symbol("cover")}));                           // size without `/`
        CHECK_FALSE(accepted(name, {symbol("primary"), symbol("control")}));      // two colors
        CHECK_FALSE(accepted(name, {Value::Bool(true)}));

        // Color in the last layer only.
        CHECK_FALSE(accepted(name, {symbol("primary")}, {}, false));
        CHECK(accepted(name, {symbol("primary")}, {}, true));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("background_layer_error: each property")
    {
        CHECK(accepted(Property::background_image, {Value::String("cover-12")}));
        CHECK(accepted(Property::background_image, {Value::Null()}));
        CHECK_FALSE(accepted(Property::background_image, {symbol("a"), symbol("b")}));
        CHECK_FALSE(accepted(Property::background_image, {Value::Px(1)}));

        CHECK(accepted(Property::background_repeat, {symbol("repeat-x")}));
        CHECK_FALSE(accepted(Property::background_repeat, {symbol("space")}));
        CHECK(accepted(Property::background_origin, {symbol("content-box")}));
        CHECK_FALSE(accepted(Property::background_origin, {symbol("border-box")}));

        CHECK(accepted(Property::background_position_x, {symbol("right"), Value::Px(8)}));
        CHECK(accepted(Property::background_position_x, {Value::Px(-8)}));
        CHECK_FALSE(accepted(Property::background_position_x, {symbol("top")}));
        CHECK_FALSE(accepted(Property::background_position_y, {symbol("center"), Value::Px(8)}));
        CHECK_FALSE(accepted(Property::background_position_y, {Value::Number(8)}));

        CHECK(accepted(Property::background_size, {Value::Px(8), symbol("auto")}));
        CHECK(accepted(Property::background_size, {symbol("contain")}));
        CHECK_FALSE(accepted(Property::background_size, {symbol("cover"), Value::Px(8)}));
        CHECK_FALSE(accepted(Property::background_size, {Value::Px(-8)}));
        CHECK_FALSE(accepted(Property::background_size, {Value::Px(8)}, {Value::Px(8)}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("axis_position: sides, center, lengths and percentages")
    {
        // Image of 20 in an area of 100 that starts at 10, scale 2.
        const auto place = [](const Value::Values& values) { return axis_position(values, 2).place(10, 100, 20); };
        CHECK_EQ(place({symbol("left")}), doctest::Approx(10));
        CHECK_EQ(place({symbol("center")}), doctest::Approx(50));
        CHECK_EQ(place({symbol("right")}), doctest::Approx(90));
        CHECK_EQ(place({Value::Px(5)}), doctest::Approx(20));
        CHECK_EQ(place({Value::Dpx(5)}), doctest::Approx(15));
        CHECK_EQ(place({Value::Percent(100)}), doctest::Approx(90));
        CHECK_EQ(place({Value::Percent(25)}), doctest::Approx(30));
        CHECK_EQ(place({symbol("right"), Value::Px(5)}), doctest::Approx(80));
        CHECK_EQ(place({symbol("bottom"), Value::Percent(25)}), doctest::Approx(70));
        CHECK_EQ(place({symbol("left"), Value::Px(-5)}), doctest::Approx(0));
        CHECK_EQ(place({Value::Null()}), doctest::Approx(10));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("background_size: natural, keywords, lengths, proportions")
    {
        const auto check = [](const Value::Values& values, const float width, const float height) {
            const Vec2 size = background_size(values, {40, 20}, {100, 100}, 2);
            CHECK_EQ(size.x, doctest::Approx(width));
            CHECK_EQ(size.y, doctest::Approx(height));
        };
        check({symbol("auto")}, 40, 20);
        check({Value::Null()}, 40, 20);
        check({symbol("cover")}, 200, 100);
        check({symbol("contain")}, 100, 50);
        check({Value::Px(10)}, 20, 10);
        check({symbol("auto"), Value::Percent(50)}, 100, 50);
        check({Value::Percent(100), Value::Percent(100)}, 100, 100);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("background_layer_of: a list too short starts again")
    {
        const Value::LayerList layers = background_layers(Value::Layers({
            {.values = {symbol("left")}, .after_slash = {}},
            {.values = {symbol("right")}, .after_slash = {}},
        }));
        CHECK_EQ(background_layer_of(layers, 0).front().text(), "left");
        CHECK_EQ(background_layer_of(layers, 1).front().text(), "right");
        CHECK_EQ(background_layer_of(layers, 2).front().text(), "left");
    }
}
