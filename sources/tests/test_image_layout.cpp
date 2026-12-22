// Unit tests of internal/image_layout.hpp: size and place of an image in a rectangle.
#include <sle/internal/image_layout.hpp>

#include <doctest/doctest.h>

#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
void check_rect(const Rect& rect, const Rect& expected)
{
    CHECK_EQ(rect.x, doctest::Approx(expected.x));
    CHECK_EQ(rect.y, doctest::Approx(expected.y));
    CHECK_EQ(rect.w, doctest::Approx(expected.w));
    CHECK_EQ(rect.h, doctest::Approx(expected.h));
}

// --------------------------------------------------------------------------
void check_size(const Vec2 size, const float width, const float height)
{
    CHECK_EQ(size.x, doctest::Approx(width));
    CHECK_EQ(size.y, doctest::Approx(height));
}

}   // namespace

TEST_SUITE("image_layout")
{
    // ----------------------------------------------------------------------
    TEST_CASE("proportional_size: natural size, proportions for a missing size, both sizes")
    {
        const Vec2 natural{200, 100};
        check_size(proportional_size(natural, {}, {}), 200, 100);
        check_size(proportional_size(natural, 50.0f, {}), 50, 25);
        check_size(proportional_size(natural, {}, 50.0f), 100, 50);
        check_size(proportional_size(natural, 10.0f, 10.0f), 10, 10);

        // Without an image.
        check_size(proportional_size({}, 50.0f, {}), 50, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("fit_rect: contain, cover and fill, centered")
    {
        const Vec2 natural{200, 100};
        const Rect rect{10, 10, 100, 100};
        check_rect(fit_rect(ImageFit::Contain, natural, rect), {10, 35, 100, 50});
        check_rect(fit_rect(ImageFit::Cover, natural, rect), {-40, 10, 200, 100});
        check_rect(fit_rect(ImageFit::Fill, natural, rect), rect);

        // Without an image.
        check_size(fit_size(ImageFit::Contain, {}, {100, 100}), 0, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("covered_area: one copy cut at the area, whole area on a repeated axis")
    {
        ImageFill fill{
            .copy = {-10, 20, 30, 30},
            .area = {0, 0, 100, 40},
        };
        check_rect(covered_area(fill), {0, 20, 20, 20});
        fill.repeat_x = true;
        check_rect(covered_area(fill), {0, 20, 100, 20});
        fill.repeat_y = true;
        check_rect(covered_area(fill), {0, 0, 100, 40});

        // Out of the area.
        fill.repeat_x = false;
        fill.copy.x = 200;
        CHECK_EQ(covered_area(fill).w, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("first_copy: the copy that reaches the start of the area")
    {
        CHECK_EQ(first_copy(25, 10, 0), doctest::Approx(-5));
        CHECK_EQ(first_copy(-25, 10, 0), doctest::Approx(-5));
        CHECK_EQ(first_copy(0, 10, 0), doctest::Approx(0));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("clip_polygon: square cut at a corner, inside, outside")
    {
        const std::vector<Vec2> square = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
        const auto points = clip_polygon(square, {5, 5, 20, 20});
        REQUIRE_EQ(points.size(), 4);
        for (const Vec2 point : points) {
            CHECK_GE(point.x, 5);
            CHECK_GE(point.y, 5);
            CHECK_LE(point.x, 10);
            CHECK_LE(point.y, 10);
        }
        CHECK_EQ(clip_polygon(square, {-5, -5, 100, 100}).size(), 4);
        CHECK(clip_polygon(square, {20, 20, 5, 5}).empty());
    }
}
