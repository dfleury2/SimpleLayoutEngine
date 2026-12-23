// Handles and drops on the drawing (canvas_edit.hpp).
#include "editor_files.hpp"

#include <canvas_edit.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace editor;
using editor::test::Drawn;
using editor::test::Files;

namespace {

constexpr float kEdge = 2;

// --------------------------------------------------------------------------
// Drop of `dragged` at a point: "place target", or "none".
// --------------------------------------------------------------------------
std::string drop(const Drawn& drawn, const std::string& dragged, const sle::Vec2 point)
{
    const LayoutNodes& nodes = drawn.document.nodes();
    const auto found =
        drop_at(nodes, nodes.find(dragged).value(), point, kEdge, [&](const LayoutNode& node) { return drawn.document.is_instance(node); });
    if (!found) {
        return "none";
    }
    const std::string place = found->place == Place::Before ? "before " : found->place == Place::After ? "after " : "in ";

    return place + nodes.all()[found->target].box.path;
}

// --------------------------------------------------------------------------
sle::Rect rect_of(const Drawn& drawn, const std::string& path)
{
    const LayoutNodes& nodes = drawn.document.nodes();

    return nodes.all()[nodes.find(path).value()].box.rect;
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("handles_of, handle_at: size of the type, not that of a root")
{
    Files files("sle-test-editor-canvas-edit");
    const Drawn drawn(files.write("main.layout", "Column #main { Row #bar { width: 50px; height: 40px; } Icon { size: 20px; } }\n"));
    const auto& nodes = drawn.document.nodes();
    const LayoutNode& bar = nodes.all()[*nodes.find("main/bar")];
    CHECK(handles_of(nodes, nodes.all()[*nodes.find("main")]).empty());
    CHECK_EQ(handles_of(nodes, nodes.all()[*nodes.find("main/icon0")]), std::vector{Handle::Corner});
    CHECK_EQ(handles_of(nodes, bar).size(), 3);

    CHECK_EQ(handle_at(nodes, bar, {.x = 52, .y = 21}, 5), Handle::Right);
    CHECK_EQ(handle_at(nodes, bar, {.x = 24, .y = 38}, 5), Handle::Bottom);
    CHECK_EQ(handle_at(nodes, bar, {.x = 49, .y = 43}, 5), Handle::Corner);
    CHECK_FALSE(handle_at(nodes, bar, {.x = 25, .y = 20}, 5).has_value());
}

// --------------------------------------------------------------------------
TEST_CASE("resized: whole px, at the scale of the node")
{
    sle::LayoutBox box;
    box.type = "Row";
    box.rect = {.x = 0, .y = 0, .w = 100, .h = 50};
    box.scale = 2;
    CHECK_EQ(resized(box, Handle::Right, {.x = 21, .y = 9}), std::vector<PropertyValue>{{.name = "width", .value = "61px"}});
    CHECK_EQ(resized(box, Handle::Bottom, {.x = 21, .y = -10}), std::vector<PropertyValue>{{.name = "height", .value = "20px"}});
    CHECK_EQ(resized(box, Handle::Corner, {.x = -500, .y = 0}),
             std::vector<PropertyValue>{{.name = "width", .value = "1px"}, {.name = "height", .value = "25px"}});
    box.type = "Icon";
    CHECK_EQ(resized(box, Handle::Corner, {.x = 4, .y = 20}), std::vector<PropertyValue>{{.name = "size", .value = "60px"}});
}

// --------------------------------------------------------------------------
TEST_CASE("drop_at: between the children, by the direction of the container")
{
    Files files("sle-test-editor-canvas-edit");
    const std::string cell = " { width: 40px; height: 20px; } ";
    const Drawn drawn(files.write(
        "main.layout", "Column #main { gap: 10px; padding: 10px;\n Row #bar { gap: 10px; padding: 5px; Row #a" + cell + "Row #b" + cell +
                           "}\n Row #empty" + cell + " Label #text { text: \"t\"; } Grid #grid { columns: 2; cell-height: 20px; Row #c" +
                           cell + "Row #d" + cell + "Row #e" + cell + "}\n Overlay #veil { visible: false; } }\n"));
    const sle::Rect a = rect_of(drawn, "main/bar/a");
    const sle::Rect b = rect_of(drawn, "main/bar/b");
    const sle::Rect empty = rect_of(drawn, "main/empty");

    // In the gaps of the row: the cells themselves are containers.
    const float middle = a.y + a.h / 2;
    CHECK_EQ(drop(drawn, "main/text", {.x = a.x - 2, .y = middle}), "before main/bar/a");
    CHECK_EQ(drop(drawn, "main/text", {.x = a.right() + 5, .y = middle}), "before main/bar/b");
    CHECK_EQ(drop(drawn, "main/text", {.x = b.right() + 5, .y = middle}), "after main/bar/b");
    CHECK_EQ(drop(drawn, "main/text", {.x = empty.x + 20, .y = empty.y + 10}), "in main/empty");

    // At the border of a container: beside it.
    CHECK_EQ(drop(drawn, "main/text", {.x = empty.x + 20, .y = empty.y + 1}), "before main/empty");
    CHECK_EQ(drop(drawn, "main/bar/a", {.x = empty.x + 20, .y = empty.bottom() - 1}), "before main/text");

    // Not in itself; between its neighbors, it stays where it is.
    CHECK_EQ(drop(drawn, "main/bar", {.x = a.x + 20, .y = middle}), "before main/empty");

    // Reading order in a grid, whose cells are not resized.
    const LayoutNodes& nodes = drawn.document.nodes();
    CHECK(handles_of(nodes, nodes.all()[nodes.find("main/grid/d").value()]).empty());
    const sle::Rect d = rect_of(drawn, "main/grid/d");
    const sle::Rect e = rect_of(drawn, "main/grid/e");
    CHECK_EQ(drop(drawn, "main/text", {.x = d.x + 1, .y = d.y + 10}), "before main/grid/d");
    CHECK_EQ(drop(drawn, "main/text", {.x = d.x + 30, .y = e.y + 10}), "after main/grid/e");
    CHECK_EQ(drop(drawn, "main/text", {.x = -50, .y = -50}), "none");
}

// --------------------------------------------------------------------------
TEST_CASE("drop_at: a component keeps its content, a full Scroll accepts nothing")
{
    Files files("sle-test-editor-canvas-edit");
    const Drawn drawn(files.write("main.layout", "component Card() { Column { padding: 20px; Row #in { width: 60px; height: 30px; } } }\n"
                                                 "Column #main { Card #card {} Label #text { text: \"t\"; }\n"
                                                 "Scroll #scroll { height: 60px; Label { text: \"s\"; } } }\n"));
    const sle::Rect in = rect_of(drawn, "main/card/in");
    const sle::Rect scroll = rect_of(drawn, "main/scroll");
    const sle::Vec2 center{.x = in.x + 30, .y = in.y + 5};
    CHECK_EQ(drop(drawn, "main/text", center), "before main/card");
    CHECK_EQ(drop(drawn, "main/card/in", {.x = scroll.x + 20, .y = scroll.y + 5}), "none");
    CHECK_EQ(drop(drawn, "main/text", {.x = scroll.x + 20, .y = scroll.y + 40}), "after main/scroll");
}
