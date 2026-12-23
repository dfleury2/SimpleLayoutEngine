// Drags on the drawing (canvas_drag.hpp).
#include "editor_files.hpp"

#include <canvas_drag.hpp>

#include <doctest/doctest.h>

#include <string>

using namespace editor;
using editor::test::Drawn;
using editor::test::Files;

namespace {

constexpr CanvasDrag::Reach kReach{
    .handle = 4,
    .threshold = 3,
    .edge = 2,
};

// --------------------------------------------------------------------------
// Layout with a drag, drawn again after each move.
// --------------------------------------------------------------------------
struct Dragged : Drawn
{
    CanvasDrag drag;

    using Drawn::Drawn;

    void press(const sle::Vec2 point)
    {
        const std::string selected = drag.press(document, point, kReach);
        if (!selected.empty()) {
            document.select(selected);
        }
    }

    void move(const sle::Vec2 point)
    {
        drag.move(document, point);
        draw();
    }

    [[nodiscard]] sle::Rect rect(const std::string& path) const
    {
        return document.nodes().all()[document.nodes().find(path).value()].box.rect;
    }
    [[nodiscard]] const std::string& text() const { return document.sources()[0].text(); }
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("CanvasDrag: a click selects, at once or on release in the selected node")
{
    Files files("sle-test-editor-canvas-drag");
    Dragged dragged(
        files.write("main.layout", "Column #main { padding: 10px; Row #bar { padding: 10px; Row #a { width: 30px; height: 30px; } } }\n"));
    const sle::Vec2 point{.x = 30, .y = 30};
    dragged.document.select("main/bar");
    CHECK_EQ(dragged.drag.press(dragged.document, point, kReach), "");
    CHECK(dragged.drag.active());
    dragged.move({.x = 31, .y = 31});   // less than the threshold
    CHECK_FALSE(dragged.drag.dragging());
    const auto release = dragged.drag.release(dragged.document);
    CHECK_EQ(release.selected, "main/bar/a");
    CHECK(release.moved.empty());
    CHECK_FALSE(dragged.drag.active());

    // Another node: at once.
    dragged.document.select("main/bar/a");
    CHECK_EQ(dragged.drag.press(dragged.document, {.x = 5, .y = 5}, kReach), "main");
}

// --------------------------------------------------------------------------
TEST_CASE("CanvasDrag: resized under a zoom, undone at once, or canceled")
{
    Files files("sle-test-editor-canvas-drag");
    const std::string start = "Column #main { zoom: 2; align: start; Row #bar { width: 20px; height: 20px; } }\n";
    Dragged dragged(files.write("main.layout", start));
    dragged.document.select("main/bar");
    REQUIRE_EQ(dragged.rect("main/bar").w, 40);

    dragged.press({.x = 40, .y = 40});
    for (float x = 44; x <= 60; x += 4) {
        dragged.move({.x = x, .y = 50});
    }
    CHECK(dragged.drag.resizing());
    CHECK_EQ(dragged.rect("main/bar").right(), 60);
    CHECK_EQ(dragged.text(), "Column #main { zoom: 2; align: start; Row #bar { width: 30px; height: 25px; } }\n");
    dragged.drag.release(dragged.document);
    dragged.document.seal_history();

    // Canceled: the previous drag stays; without an edit, nothing is undone.
    dragged.press({.x = 60, .y = 50});
    dragged.move({.x = 100, .y = 80});
    CHECK_EQ(dragged.rect("main/bar").right(), 100);
    dragged.drag.cancel(dragged.document);
    dragged.draw();
    CHECK_EQ(dragged.rect("main/bar").right(), 60);
    dragged.press({.x = 60, .y = 50});
    dragged.drag.cancel(dragged.document);
    dragged.draw();
    CHECK_EQ(dragged.rect("main/bar").right(), 60);

    dragged.document.undo();
    CHECK_EQ(dragged.text(), start);
    CHECK_FALSE(dragged.document.history().can_undo());
}

// --------------------------------------------------------------------------
TEST_CASE("CanvasDrag: child of a Stack placed under the pointer, even from the place of a style")
{
    Files files("sle-test-editor-canvas-drag");
    Dragged dragged(files.write("main.layout", "style there { x: 30px; y: 40px; }\n"
                                               "Stack #main { Row #a { use there; width: 20px; height: 20px; } }\n"));
    REQUIRE_EQ(dragged.rect("main/a").x, 30);
    dragged.press({.x = 40, .y = 50});
    dragged.move({.x = 45, .y = 50});
    dragged.move({.x = 50, .y = 45});
    dragged.move({.x = 60, .y = 40});
    CHECK_EQ(dragged.rect("main/a").x, 50);
    CHECK_EQ(dragged.rect("main/a").y, 30);
    CHECK_NE(dragged.text().find("x: 50px; y: 30px;"), std::string::npos);
    CHECK(dragged.drag.release(dragged.document).moved.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("CanvasDrag: node of a flow moved by the release")
{
    Files files("sle-test-editor-canvas-drag");
    const std::string text = "Column #main { Row #a { width: 40px; height: 30px; } Row #b { width: 40px; height: 30px; } }\n";
    Dragged dragged(files.write("main.layout", text));
    dragged.press({.x = 20, .y = 15});
    dragged.move({.x = 20, .y = 45});
    CHECK_EQ(dragged.text(), text);   // only on release
    REQUIRE(dragged.drag.drop().has_value());
    const auto release = dragged.drag.release(dragged.document);
    CHECK_EQ(release.moved, "main/a");
    CHECK_EQ(release.target, "main/b");
    CHECK_EQ(release.place, Place::Inside);
    CHECK(release.selected.empty());

    // A root does not move.
    dragged.document.select("main");
    dragged.press({.x = 100, .y = 150});
    dragged.move({.x = 20, .y = 45});
    CHECK_FALSE(dragged.drag.drop().has_value());
}
