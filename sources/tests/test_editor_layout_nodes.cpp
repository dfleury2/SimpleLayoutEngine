// Drawn nodes of the editor: tree, node under a point, node written at a place (layout_nodes.hpp).
#include <layout_nodes.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace editor;

namespace {

// --------------------------------------------------------------------------
sle::LayoutBox box(const std::string& path, const std::string& type, const sle::Rect& rect, const int depth, const std::string& source = {})
{
    return {
        .path = path,
        .type = type,
        .source = source,
        .rect = rect,
        .depth = depth,
        .handlers = {},
    };
}

// --------------------------------------------------------------------------
std::string path_at(const LayoutNodes& nodes, const sle::Vec2 point)
{
    const auto index = nodes.at_point(point);

    return index ? nodes.all()[*index].box.path : std::string();
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("LayoutNodes: tree by the paths, a floating node under the one that contains it")
{
    const std::vector<sle::LayoutBox> boxes{
        box("main", "Column", {0, 0, 100, 100}, 0),
        box("main/row0", "Row", {0, 0, 100, 50}, 1),
        box("main/row0/label0", "Label", {0, 0, 50, 50}, 2),
        box("main/row0/dialog0", "Dialog", {20, 20, 60, 60}, 1),
    };
    const LayoutNodes nodes(boxes, {});
    CHECK_EQ(nodes.roots(), std::vector<std::size_t>{0});
    CHECK_EQ(nodes.all()[0].children, std::vector<std::size_t>{1});
    CHECK_EQ(nodes.all()[1].children, std::vector<std::size_t>{2, 3});
    CHECK_EQ(nodes.find("main/row0/label0"), 2);
    CHECK_FALSE(nodes.find("other").has_value());
    CHECK_EQ(path_segment("main/row0/label0"), "label0");
    CHECK_EQ(path_segment("main"), "main");

    // The last one drawn is above.
    CHECK_EQ(path_at(nodes, {10, 10}), "main/row0/label0");
    CHECK_EQ(path_at(nodes, {30, 30}), "main/row0/dialog0");
    CHECK_EQ(path_at(nodes, {200, 10}), "");
}

// --------------------------------------------------------------------------
TEST_CASE("LayoutNodes: what a Scroll hides is not under the point")
{
    const std::vector<sle::LayoutBox> boxes{
        box("main", "Column", {0, 0, 100, 100}, 0),        box("main/list", "Scroll", {0, 0, 100, 40}, 1),
        box("main/list/row0", "Row", {0, 0, 100, 200}, 2), box("main/list/row0/label0", "Label", {0, 50, 100, 20}, 3),
        box("main/foot", "Row", {0, 40, 100, 20}, 1),      box("main/dialog0", "Dialog", {0, 80, 100, 20}, 1),
    };
    const LayoutNodes nodes(boxes, {});
    CHECK_EQ(path_at(nodes, {10, 10}), "main/list/row0");
    CHECK_EQ(path_at(nodes, {10, 55}), "main/foot");
    CHECK_EQ(path_at(nodes, {10, 70}), "main");
    CHECK_EQ(path_at(nodes, {10, 90}), "main/dialog0");
}

// --------------------------------------------------------------------------
TEST_CASE("LayoutNodes: innermost node written at an offset")
{
    const std::string text = "Column #main {\n    Label { text: \"a\"; }\n    gap: 1px;\n}\n";
    const std::vector<SourceText> sources{SourceText("a.layout", text)};
    const std::vector<sle::LayoutBox> boxes{
        box("main", "Column", {0, 0, 100, 100}, 0, "a.layout:1:1"),
        box("main/label0[0]", "Label", {0, 0, 100, 20}, 1, "a.layout:2:5"),
        box("main/label0[1]", "Label", {0, 20, 100, 20}, 1, "a.layout:2:5"),
        box("main/other", "Label", {0, 40, 100, 20}, 1, "b.layout:1:1"),
    };
    const LayoutNodes nodes(boxes, sources);
    CHECK_EQ(nodes.all()[1].place, nodes.all()[2].place);
    CHECK_FALSE(nodes.all()[3].place.has_value());

    // The first of the nodes written there, or the preferred one; after the Label, its parent.
    CHECK_EQ(nodes.at_offset("a.layout", text.find("text"), ""), 1);
    CHECK_EQ(nodes.at_offset("a.layout", text.find("text"), "main/label0[1]"), 2);
    CHECK_EQ(nodes.at_offset("a.layout", text.find("gap"), "main/label0[1]"), 0);
    CHECK_FALSE(nodes.at_offset("a.layout", text.size() - 1, "").has_value());
    CHECK_FALSE(nodes.at_offset("b.layout", 0, "").has_value());
}
