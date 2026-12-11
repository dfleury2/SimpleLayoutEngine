// Unit tests of internal/scroll.hpp: placement of the bars, bounds, press and drag.
#include <sle/internal/scroll.hpp>

#include <doctest/doctest.h>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
bool same(const Rect& a, const Rect& b)
{
    return a.x == doctest::Approx(b.x) && a.y == doctest::Approx(b.y) && a.w == doctest::Approx(b.w) && a.h == doctest::Approx(b.h);
}

// --------------------------------------------------------------------------
// Area (10, 20, 100, 50), bars of 10.
// --------------------------------------------------------------------------
ScrollLayout layout(Vec2 content, Vec2 position = {})
{
    return scroll_layout({10, 20, 100, 50}, content, 10, position);
}

}   // namespace

TEST_SUITE("scroll")
{
    // ----------------------------------------------------------------------
    TEST_CASE("scroll_layout: no bar when the content fits")
    {
        const ScrollLayout l = layout({100, 50}, {30, 30});
        CHECK_FALSE(l.horizontal.visible);
        CHECK_FALSE(l.vertical.visible);
        CHECK(same(l.view, {10, 20, 100, 50}));
        CHECK_EQ(l.position.x, 0);
        CHECK_EQ(l.position.y, 0);
        CHECK_FALSE(l.bar_at({109, 69}).has_value());
        CHECK_FALSE(layout({0, 0}).vertical.visible);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("scroll_layout: one bar takes the room of the content")
    {
        const ScrollLayout v = layout({90, 200});
        CHECK(v.vertical.visible);
        CHECK_FALSE(v.horizontal.visible);
        CHECK(same(v.view, {10, 20, 90, 50}));
        CHECK(same(v.vertical.track, {100, 20, 10, 50}));
        CHECK_EQ(v.max_position().y, 150);
        CHECK_EQ(v.max_position().x, 0);

        const ScrollLayout h = layout({200, 40});
        CHECK(h.horizontal.visible);
        CHECK_FALSE(h.vertical.visible);
        CHECK(same(h.view, {10, 20, 100, 40}));
        CHECK(same(h.horizontal.track, {10, 60, 100, 10}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("scroll_layout: a bar can make the other one necessary, empty corner between them")
    {
        for (const Vec2 content : {Vec2{95, 200}, Vec2{200, 45}}) {
            const ScrollLayout l = layout(content);
            CHECK(l.horizontal.visible);
            CHECK(l.vertical.visible);
            CHECK(same(l.view, {10, 20, 90, 40}));
            CHECK(same(l.horizontal.track, {10, 60, 90, 10}));
            CHECK(same(l.vertical.track, {100, 20, 10, 40}));
            CHECK_FALSE(l.bar_at({105, 65}).has_value());
            CHECK_EQ(l.bar_at({105, 25}), Axis::Y);
            CHECK_EQ(l.bar_at({15, 65}), Axis::X);
            CHECK_FALSE(l.bar_at({15, 25}).has_value());
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("scroll_layout: no bar in an area not thicker than the bar")
    {
        const ScrollLayout narrow = scroll_layout({0, 0, 10, 50}, {5, 200}, 10);
        CHECK_FALSE(narrow.vertical.visible);
        CHECK_EQ(narrow.max_position().y, 150);   // the content scrolls anyway
        CHECK_FALSE(scroll_layout({0, 0, 100, 8}, {200, 5}, 10).horizontal.visible);
        CHECK_FALSE(scroll_layout({0, 0, 0, 0}, {20, 20}, 10).vertical.visible);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("thumb: proportional, with a minimum length, from one end of the track to the other")
    {
        CHECK(same(layout({90, 100}).vertical.thumb, {100, 20, 10, 25}));
        CHECK(same(layout({90, 100}, {0, 25}).vertical.thumb, {100, 32.5f, 10, 25}));
        CHECK(same(layout({90, 100}, {0, 50}).vertical.thumb, {100, 45, 10, 25}));
        CHECK(same(layout({90, 100}, {0, 900}).vertical.thumb, {100, 45, 10, 25}));   // position clamped to the bounds
        CHECK(same(layout({90, 100}, {0, -5}).vertical.thumb, {100, 20, 10, 25}));

        CHECK(same(layout({90, 50000}).vertical.thumb, {100, 20, 10, 20}));
        CHECK(same(layout({90, 50000}, {0, 49950}).vertical.thumb, {100, 50, 10, 20}));
        CHECK(same(layout({400, 40}, {300, 0}).horizontal.thumb, {85, 60, 25, 10}));
        // Track shorter than the minimum: the whole track.
        CHECK(same(scroll_layout({0, 0, 50, 15}, {20, 100}, 10).vertical.thumb, {40, 0, 10, 15}));

        // Computed again from the layout, with another thickness for its minimum length.
        const ScrollLayout long_content = layout({90, 50000});
        CHECK(same(long_content.thumb(Axis::Y, 10), {100, 20, 10, 20}));
        CHECK(same(long_content.thumb(Axis::Y, 15), {100, 20, 10, 30}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ScrollState: moves clamped, content shrunk since the last move")
    {
        ScrollState s;
        s.move_by(layout({200, 200}), {30, 1000});
        CHECK_EQ(s.position().x, 30);
        CHECK_EQ(s.position().y, 160);
        s.move_by(layout({200, 100}), {0, -10});   // from the bound, 60
        CHECK_EQ(s.position().y, 50);
        s.move_to(layout({200, 100}), {-5, 20});
        CHECK_EQ(s.position().x, 0);
        CHECK_EQ(s.position().y, 20);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ScrollState: press outside the bars not taken, one page on the track")
    {
        ScrollState s;
        const auto l = [&] { return layout({90, 200}, s.position()); };   // pages of 50, maximum scroll 150
        CHECK_FALSE(s.press(l(), {50, 30}));
        CHECK_EQ(s.position().y, 0);

        CHECK(s.press(l(), {105, 69}));
        CHECK_EQ(s.position().y, 50);
        CHECK_FALSE(s.dragged().has_value());
        s.press(l(), {105, 69});
        s.press(l(), {105, 69});
        CHECK_EQ(s.position().y, 150);
        CHECK(s.press(l(), {105, 21}));
        CHECK_EQ(s.position().y, 100);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ScrollState: dragged thumb follows the pointer, even out of the bar")
    {
        ScrollState s;
        const auto l = [&] { return layout({90, 100}, s.position()); };   // thumb of 25, travel of 25, maximum scroll 50
        s.drag(l(), {105, 60});                                           // no press: no effect
        CHECK_EQ(s.position().y, 0);

        CHECK(s.press(l(), {105, 30}));
        CHECK_EQ(s.dragged(), Axis::Y);
        CHECK_EQ(s.position().y, 0);   // the press alone moves nothing
        s.drag(l(), {105, 40});
        CHECK_EQ(s.position().y, doctest::Approx(20));
        s.drag(l(), {-300, 42});
        CHECK_EQ(s.position().y, doctest::Approx(24));
        s.drag(l(), {105, 900});
        CHECK_EQ(s.position().y, 50);
        s.drag(l(), {105, 30});   // back to the press point
        CHECK_EQ(s.position().y, doctest::Approx(0));

        s.release();
        s.drag(l(), {105, 60});
        CHECK_EQ(s.position().y, doctest::Approx(0));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ScrollState: horizontal drag, bar gone while dragging, thumb as long as the track")
    {
        ScrollState s;
        CHECK(s.press(layout({200, 40}), {20, 65}));
        CHECK_EQ(s.dragged(), Axis::X);
        s.drag(layout({200, 40}), {45, 65});   // travel of 50 for 100
        CHECK_EQ(s.position().x, doctest::Approx(50));
        CHECK_EQ(s.position().y, 0);
        s.drag(layout({50, 40}), {60, 65});
        CHECK_FALSE(s.dragged().has_value());

        ScrollState full;
        const ScrollLayout l = scroll_layout({0, 0, 50, 15}, {20, 100}, 10);
        CHECK(full.press(l, {45, 5}));
        full.drag(l, {45, 14});
        CHECK_EQ(full.position().y, 0);
    }
}
