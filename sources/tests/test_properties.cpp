// Unit tests of internal/properties.hpp: names of the builtin properties, Properties.
#include <sle/internal/properties.hpp>
#include <sle/internal/schema.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <vector>

using namespace sle;

TEST_SUITE("properties")
{
    // ----------------------------------------------------------------------
    TEST_CASE("Property: the same names as the schema")
    {
        const std::array names = {
            std::cref(Property::align),
            std::cref(Property::anchor),
            std::cref(Property::background),
            std::cref(Property::background_color),
            std::cref(Property::background_image),
            std::cref(Property::background_origin),
            std::cref(Property::background_position),
            std::cref(Property::background_position_x),
            std::cref(Property::background_position_y),
            std::cref(Property::background_repeat),
            std::cref(Property::background_size),
            std::cref(Property::border),
            std::cref(Property::border_bottom),
            std::cref(Property::border_left),
            std::cref(Property::border_right),
            std::cref(Property::border_top),
            std::cref(Property::box_color),
            std::cref(Property::cell_height),
            std::cref(Property::color),
            std::cref(Property::columns),
            std::cref(Property::content_align),
            std::cref(Property::direction),
            std::cref(Property::enabled),
            std::cref(Property::fit),
            std::cref(Property::flex),
            std::cref(Property::flex_basis),
            std::cref(Property::flex_grow),
            std::cref(Property::flex_shrink),
            std::cref(Property::font),
            std::cref(Property::font_name),
            std::cref(Property::font_size),
            std::cref(Property::font_style),
            std::cref(Property::font_weight),
            std::cref(Property::gap),
            std::cref(Property::grow),
            std::cref(Property::height),
            std::cref(Property::icon),
            std::cref(Property::icon_size),
            std::cref(Property::image),
            std::cref(Property::items),
            std::cref(Property::justify),
            std::cref(Property::length),
            std::cref(Property::letter_spacing),
            std::cref(Property::margin),
            std::cref(Property::margin_bottom),
            std::cref(Property::margin_left),
            std::cref(Property::margin_right),
            std::cref(Property::margin_top),
            std::cref(Property::markup),
            std::cref(Property::max),
            std::cref(Property::max_height),
            std::cref(Property::max_width),
            std::cref(Property::min),
            std::cref(Property::min_height),
            std::cref(Property::min_width),
            std::cref(Property::multiline),
            std::cref(Property::opacity),
            std::cref(Property::open),
            std::cref(Property::open_on),
            std::cref(Property::orientation),
            std::cref(Property::overflow),
            std::cref(Property::padding),
            std::cref(Property::padding_bottom),
            std::cref(Property::padding_left),
            std::cref(Property::padding_right),
            std::cref(Property::padding_top),
            std::cref(Property::placeholder),
            std::cref(Property::rounding),
            std::cref(Property::selected),
            std::cref(Property::shortcut),
            std::cref(Property::size),
            std::cref(Property::step),
            std::cref(Property::stroke),
            std::cref(Property::text),
            std::cref(Property::text_align),
            std::cref(Property::text_decoration),
            std::cref(Property::thickness),
            std::cref(Property::title),
            std::cref(Property::title_background),
            std::cref(Property::tooltip),
            std::cref(Property::value),
            std::cref(Property::checked),
            std::cref(Property::visible),
            std::cref(Property::width),
            std::cref(Property::x),
            std::cref(Property::y),
            std::cref(Property::zoom),
        };
        std::vector<std::string> atlas(names.begin(), names.end());
        std::ranges::sort(atlas);
        const std::vector<std::string> schema = builtin_properties();
        for (const std::string& name : atlas) {
            CHECK_MESSAGE(std::ranges::binary_search(schema, name), name, " is in Property, not in the schema");
        }
        for (const std::string& name : schema) {
            CHECK_MESSAGE(std::ranges::binary_search(atlas, name), name, " is in the schema, not in Property");
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Keyword: the keywords of the schema, and auto")
    {
        const std::array names = {
            std::cref(Keyword::auto_),       std::cref(Keyword::both),          std::cref(Keyword::bottom),
            std::cref(Keyword::bottom_left), std::cref(Keyword::bottom_right),  std::cref(Keyword::center),
            std::cref(Keyword::clip),        std::cref(Keyword::ellipsis),      std::cref(Keyword::end),
            std::cref(Keyword::horizontal),  std::cref(Keyword::left),          std::cref(Keyword::right),
            std::cref(Keyword::bold),        std::cref(Keyword::italic),        std::cref(Keyword::normal),
            std::cref(Keyword::regular),     std::cref(Keyword::space_between), std::cref(Keyword::start),
            std::cref(Keyword::stretch),     std::cref(Keyword::top),           std::cref(Keyword::top_left),
            std::cref(Keyword::top_right),   std::cref(Keyword::vertical),      std::cref(Keyword::click),
            std::cref(Keyword::right_click), std::cref(Keyword::contain),       std::cref(Keyword::content_box),
            std::cref(Keyword::cover),       std::cref(Keyword::fill),          std::cref(Keyword::no_repeat),
            std::cref(Keyword::padding_box), std::cref(Keyword::repeat),        std::cref(Keyword::repeat_x),
            std::cref(Keyword::repeat_y),    std::cref(Keyword::none),          std::cref(Keyword::underline),
            std::cref(Keyword::overline),    std::cref(Keyword::line_through),
        };
        std::vector<std::string> atlas(names.begin(), names.end());
        std::ranges::sort(atlas);
        std::vector<std::string> schema = builtin_keywords();
        schema.push_back(Keyword::auto_);   // value of the sizes, not of a PropKind::Enum
        std::ranges::sort(schema);
        for (const std::string& name : atlas) {
            CHECK_MESSAGE(std::ranges::binary_search(schema, name), name, " is in Keyword, not in the schema");
        }
        for (const std::string& name : schema) {
            CHECK_MESSAGE(std::ranges::binary_search(atlas, name), name, " is in the schema, not in Keyword");
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("property: sides of margin, padding and border, top right bottom left")
    {
        CHECK_EQ(Property::margin_sides, (std::array<std::string, 4>{"margin-top", "margin-right", "margin-bottom", "margin-left"}));
        CHECK_EQ(Property::padding_sides, (std::array<std::string, 4>{"padding-top", "padding-right", "padding-bottom", "padding-left"}));
        CHECK_EQ(Property::border_sides, (std::array<std::string, 4>{"border-top", "border-right", "border-bottom", "border-left"}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Properties: find, contains, at, erase")
    {
        Properties props;
        CHECK(props.empty());
        CHECK_EQ(props.find(Property::width), nullptr);

        props[Property::width] = Value::Px(10);
        props[Property::gap] = Value::Number(2);
        CHECK_EQ(props.size(), 2);
        CHECK(props.contains(Property::width));
        REQUIRE_NE(props.find(Property::width), nullptr);
        CHECK_EQ(props.find(Property::width)->to_text(), Value::Px(10).to_text());
        CHECK_EQ(props.at(Property::gap).number(), 2);

        CHECK(props.erase(Property::width));
        CHECK_FALSE(props.erase(Property::width));
        CHECK_EQ(props.find(Property::width), nullptr);

        props.clear();
        CHECK(props.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Properties: iteration and erase by iterator")
    {
        Properties props;
        props[Property::x] = Value::Number(1);
        props[Property::y] = Value::Number(2);
        props[Property::zoom] = Value::Number(3);
        double sum = 0;
        for (const auto& [name, value] : props) {
            sum += value.number();
        }
        CHECK_EQ(sum, 6);
        for (auto it = props.begin(); it != props.end();) {
            it = it->first == Property::y ? props.erase(it) : std::next(it);
        }
        CHECK_EQ(props.size(), 2);
        CHECK_FALSE(props.contains(Property::y));
    }
}
