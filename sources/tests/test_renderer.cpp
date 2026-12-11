// Unit tests of internal/renderer.hpp: layout_and_draw, without Engine.
#include "helpers.hpp"

#include <sle/internal/builder.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/renderer.hpp>

#include <doctest/doctest.h>

#include <vector>

using namespace sle;
using namespace sle::test;

TEST_SUITE("renderer")
{
    // ----------------------------------------------------------------------
    TEST_CASE("layout_and_draw: row flex and computed rectangles")
    {
        const auto host = make_host();
        const auto l = load(R"(
Row #main {
    padding: 10px;
    gap: 5px;
    background: control;
    Spacer #fixed { width: 40px; height: 20px; }
    Spacer #fill { grow: 1; }
}
)",
                            host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        link_parents(root);
        const DrawOptions options;
        const FrameContext frame{host.assets, options, log};
        NullPainter painter;
        std::vector<LayoutBox> boxes;
        layout_and_draw(root, {0, 0, 200, 60}, frame, painter, boxes);

        CHECK(log.take().empty());
        CHECK_GE(painter.rects, 1);   // background
        REQUIRE_EQ(boxes.size(), 3);
        CHECK_EQ(boxes[0].path, "main");
        CHECK_EQ(boxes[0].depth, 0);
        CHECK_EQ(boxes[1].path, "main/fixed");
        CHECK_EQ(boxes[1].depth, 1);
        CHECK_EQ(boxes[1].rect.x, doctest::Approx(10));
        CHECK_EQ(boxes[1].rect.w, doctest::Approx(40));
        CHECK_EQ(boxes[2].rect.x, doctest::Approx(55));
        CHECK_EQ(boxes[2].rect.w, doctest::Approx(200 - 10 - 40 - 5 - 10));
        CHECK_EQ(root.rect.w, doctest::Approx(200));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("layout_and_draw: scale multiplies px, not dpx")
    {
        const auto host = make_host();
        const auto l = load("Row #main { Spacer #a { width: 10px; height: 4px; } Spacer #b { width: 10dpx; height: 4px; } }", host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        link_parents(root);
        DrawOptions options;
        options.scale = 2;
        const FrameContext frame{host.assets, options, log};
        NullPainter painter;
        std::vector<LayoutBox> boxes;
        layout_and_draw(root, {0, 0, 200, 60}, frame, painter, boxes);
        REQUIRE_EQ(boxes.size(), 3);
        CHECK_EQ(boxes[1].rect.w, doctest::Approx(20));
        CHECK_EQ(boxes[2].rect.w, doctest::Approx(10));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Renderer: the root inherits the default font and the color foreground from the virtual root of the draw")
    {
        auto host = make_host();
        host.assets.colors.foreground = Color::rgb(0x808080);
        host.assets.default_font_size = 20;
        const auto l = load("Column #main { Label #a { text: \"x\"; } }", host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        link_parents(root);
        const DrawOptions options;
        const FrameContext frame{host.assets, options, log};
        NullPainter painter;
        std::vector<LayoutBox> boxes;
        layout_and_draw(root, {0, 0, 200, 60}, frame, painter, boxes);

        CHECK(log.take().empty());
        CHECK_FALSE(root.props.contains(Property::color));   // nothing written on the root
        CHECK_FALSE(root.props.contains(Property::font_size));
        CHECK_EQ(root.box.color, Color::rgb(0x808080));
        CHECK_EQ(root.box.font_size, 20);
        CHECK_EQ(root.children[0].box.color, Color::rgb(0x808080));
        CHECK_EQ(root.children[0].box.font_size, 20);
        CHECK_EQ(&virtual_root(), &default_virtual_root());   // after the draw
        CHECK_EQ(virtual_root().props.at(Property::color), Value::Symbol("foreground"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Renderer: resolve_root, measure then place, step by step")
    {
        const auto host = make_host();
        const auto l = load(R"(
Row #main {
    padding: 10px;
    gap: 5px;
    Spacer #a { width: 40px; height: 20px; }
    Spacer #b { width: 30px; height: 10px; margin: 2px; }
}
)",
                            host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
        link_parents(root);
        const DrawOptions options;
        const FrameContext frame{host.assets, options, log};
        NullPainter painter;
        std::vector<LayoutBox> boxes;
        Renderer renderer(frame, painter, boxes);

        renderer.resolve_root(root);
        CHECK_EQ(root.box.padding[0], doctest::Approx(10));
        CHECK_EQ(root.children.at(1).box.margin[3], doctest::Approx(2));

        renderer.measure(root, Renderer::kInf, Renderer::kInf);
        CHECK_EQ(root.children.at(0).measured_w, doctest::Approx(40));
        CHECK_EQ(root.measured_w, doctest::Approx(10 + 40 + 5 + 2 + 30 + 2 + 10));
        CHECK_EQ(root.measured_h, doctest::Approx(10 + 20 + 10));

        renderer.place(root, {0, 0, 200, 60});
        CHECK_EQ(root.rect.w, doctest::Approx(200));
        CHECK_EQ(root.children.at(0).rect.x, doctest::Approx(10));
        CHECK_EQ(root.children.at(1).rect.x, doctest::Approx(10 + 40 + 5 + 2));
        CHECK_EQ(root.children.at(1).rect.y, doctest::Approx(12));
        CHECK_EQ(painter.rects, 0);   // nothing drawn before paint()
        CHECK(boxes.empty());
        CHECK(log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Slider: value shown with the decimals of step or of min")
    {
        const auto host = make_host();
        const auto shown = [&](const std::string& slider) {
            const auto l = load("Row #main { Slider { " + slider + " } }", host);
            REQUIRE_MESSAGE(l.ok, l.errors());
            RuntimeLog log;
            Widget root = build_tree(l.program, l.program.nodes.at("main"), nlohmann::json::object(), log);
            link_parents(root);
            const DrawOptions options;
            const FrameContext frame{host.assets, options, log};
            NullPainter painter;
            std::vector<LayoutBox> boxes;
            layout_and_draw(root, {0, 0, 300, 40}, frame, painter, boxes);
            CHECK(log.take().empty());
            return painter.texts;
        };
        CHECK_EQ(shown("value: 37;"), std::vector<std::string>{"37"});
        CHECK_EQ(shown("value: 2.5; max: 10;"), std::vector<std::string>{"3"});
        CHECK_EQ(shown("value: 0.6; max: 1; step: 0.1;"), std::vector<std::string>{"0.6"});   // not 0.600000 (float)
        CHECK_EQ(shown("value: 0.6; max: 1; step: 0.25;"), std::vector<std::string>{"0.60"});
        CHECK_EQ(shown("value: 3; min: 0.5; max: 10.5;"), std::vector<std::string>{"3.0"});
        CHECK(shown("max: 10;").empty());   // no value: nothing shown
    }

    // ----------------------------------------------------------------------
    TEST_CASE("resolve_flexible_lengths: growing by the factors, shrinking by factor and base, bounds frozen")
    {
        Widget first;
        Widget second;
        const auto item = [](Widget& widget, const float base, const float grow, const float shrink) {
            return FlexItem{
                .widget = widget,
                .base = base,
                .target = base,
                .grow = grow,
                .shrink = shrink,
            };
        };

        // 60 free: shared 1 for 2.
        std::vector<FlexItem> growing = {item(first, 20, 1, 0), item(second, 20, 2, 0)};
        resolve_flexible_lengths(growing, 100);
        CHECK_EQ(growing[0].target, doctest::Approx(40));
        CHECK_EQ(growing[1].target, doctest::Approx(60));

        // A bound reached: the item frozen at its max, the rest given to the other.
        std::vector<FlexItem> bounded = {item(first, 20, 1, 0), item(second, 20, 1, 0)};
        bounded[0].max = 30;
        resolve_flexible_lengths(bounded, 100);
        CHECK_EQ(bounded[0].target, doctest::Approx(30));
        CHECK_EQ(bounded[1].target, doctest::Approx(70));

        // 40 missing: removed in proportion of shrink × base.
        std::vector<FlexItem> shrinking = {item(first, 60, 0, 1), item(second, 20, 0, 1)};
        resolve_flexible_lengths(shrinking, 40);
        CHECK_EQ(shrinking[0].target, doctest::Approx(30));
        CHECK_EQ(shrinking[1].target, doctest::Approx(10));

        // Without factor: the hypothetical size.
        std::vector<FlexItem> rigid = {item(first, 20, 0, 0)};
        resolve_flexible_lengths(rigid, 100);
        CHECK_EQ(rigid[0].target, doctest::Approx(20));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("justify_spacing: remaining space before the first item and between the items")
    {
        CHECK_EQ(justify_spacing(Box::Justify::Start, 30, 3).start, 0);
        CHECK_EQ(justify_spacing(Box::Justify::Center, 30, 3).start, doctest::Approx(15));
        CHECK_EQ(justify_spacing(Box::Justify::End, 30, 3).start, doctest::Approx(30));
        CHECK_EQ(justify_spacing(Box::Justify::SpaceBetween, 30, 3).between, doctest::Approx(15));
        CHECK_EQ(justify_spacing(Box::Justify::SpaceBetween, 30, 1).between, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("anchor_point: corners, edges and center of the area")
    {
        const Rect inner{
            .x = 10,
            .y = 20,
            .w = 100,
            .h = 50,
        };
        const Vec2 size{
            .x = 20,
            .y = 10,
        };
        const auto check = [&](const std::string& anchor, const float x, const float y) {
            INFO(anchor);
            const Vec2 point = anchor_point(anchor, inner, size);
            CHECK_EQ(point.x, doctest::Approx(x));
            CHECK_EQ(point.y, doctest::Approx(y));
        };
        check("top-left", 10, 20);
        check("top", 50, 20);
        check("top-right", 90, 20);
        check("left", 10, 40);
        check("center", 50, 40);
        check("right", 90, 40);
        check("bottom-left", 10, 60);
        check("bottom", 50, 60);
        check("bottom-right", 90, 60);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("inherits_from_parent: a value not written, or a property the type does not accept")
    {
        Widget root;
        root.type = "Column";
        Widget& inheriting = root.children.emplace_back();
        inheriting.type = "Label";
        Widget& writing = root.children.emplace_back();
        writing.type = "Label";
        writing.props[Property::color] = Value::Symbol("primary");
        link_parents(root);

        CHECK(inherits_from_parent(root.children[0], Property::color));
        CHECK_FALSE(inherits_from_parent(root.children[1], Property::color));
        CHECK(inherits_from_parent(root.children[0], Property::columns));
    }
}
