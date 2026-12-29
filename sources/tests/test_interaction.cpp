// Unit tests of internal/interaction.hpp: hit tests, queuing of events, interaction state from frame to frame
// and passing to the actions, on trees built by hand.
#include "helpers.hpp"

#include <sle/internal/interaction.hpp>
#include <sle/internal/renderer.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
Widget make_widget(std::string type, std::string path, const Rect rect)
{
    Widget w;
    w.type = std::move(type);
    w.path = std::move(path);
    w.rect = rect;
    return w;
}

// --------------------------------------------------------------------------
EventHandler make_handler(std::string event, std::string action, std::vector<nlohmann::json> args = {},
                          std::vector<std::size_t> value_args = {})
{
    return {
        .event = std::move(event),
        .action = std::move(action),
        .args = std::move(args),
        .value_args = std::move(value_args),
        .source = "t.layout:3:5",
    };
}

// --------------------------------------------------------------------------
// Column 0..100 × 0..100: button (0, 0, 100, 20) with a label, Toggle (0, 20, 100, 20), Slider (0, 40, 100,
// 20) from 0 to 10.
// --------------------------------------------------------------------------
Widget make_tree()
{
    Widget root = make_widget("Column", "main", {0, 0, 100, 100});
    Widget button = make_widget("Button", "main/button0", {0, 0, 100, 20});
    button.handlers.push_back(make_handler("click", "pick", {2}));
    button.handlers.push_back(make_handler("right-click", "menu"));
    button.handlers.push_back(make_handler("double-click", "open"));
    button.children.push_back(make_widget("Label", "main/button0/label0", {10, 5, 50, 10}));
    Widget toggle = make_widget("Toggle", "main/toggle0", {0, 20, 100, 20});
    toggle.props["value"] = Value::Bool(true);
    toggle.handlers.push_back(make_handler("change", "mute", {nullptr}, {0}));
    Widget slider = make_widget("Slider", "main/slider0", {0, 40, 100, 20});
    slider.props["min"] = Value::Number(0);
    slider.props["max"] = Value::Number(10);
    slider.handlers.push_back(make_handler("change", "volume", {"tempo", nullptr}, {1}));
    slider.handlers.push_back(make_handler("release", "volume", {"tempo", nullptr}, {1}));
    root.children = {std::move(button), std::move(toggle), std::move(slider)};
    return root;
}

// --------------------------------------------------------------------------
Input at(float x, float y, bool left = false, bool right = false)
{
    Input in;
    in.pointer = {x, y};
    in.hovered = true;
    in.down[Input::Left] = left;
    in.down[Input::Right] = right;
    return in;
}

// --------------------------------------------------------------------------
Input key(Input::Key k, float x = 10, float y = 50)
{
    Input in = at(x, y);
    in.pressed[k] = true;
    return in;
}

// --------------------------------------------------------------------------
// "ui" font for the caret position of a TextEdit.
// --------------------------------------------------------------------------
const Assets& assets()
{
    static const Assets t = [] {
        Assets theme;
        (void)theme.load_font(FontFile::load(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf"), {.family = "ui"});
        theme.default_font("ui", 12);
        theme.colors.primary = Color::rgb(0x0000FF);
        return theme;
    }();
    return t;
}

// --------------------------------------------------------------------------
FontMetrics metrics()
{
    return FontMetrics{assets().fonts};
}

// --------------------------------------------------------------------------
// Default padding of a TextEdit, set by the layout.
// --------------------------------------------------------------------------
void pad_edit(Widget& edit, const float vertical)
{
    edit.box.padding[0] = edit.box.padding[2] = vertical;
    edit.box.padding[1] = edit.box.padding[3] = 5;
}

// --------------------------------------------------------------------------
// Column 0..100 × 0..100: Combo (0, 0, 100, 20) with three items, value 1; TextEdit (0, 40, 100, 20) with
// value "hé".
// --------------------------------------------------------------------------
Widget make_controls()
{
    Widget root = make_widget("Column", "main", {0, 0, 100, 100});
    Widget combo = make_widget("Combo", "main/combo0", {0, 0, 100, 20});
    combo.props["items"] = Value::List({Value::String("a"), Value::String("b"), Value::String("c")});
    combo.props["value"] = Value::Number(1);
    combo.handlers.push_back(make_handler("change", "select", {nullptr}, {0}));
    Widget edit = make_widget("TextEdit", "main/edit0", {0, 40, 100, 20});
    edit.props["value"] = Value::String("hé");
    edit.box.font = metrics().font("ui", 12);
    edit.handlers.push_back(make_handler("change", "rename", {nullptr}, {0}));
    edit.handlers.push_back(make_handler("submit", "search", {nullptr}, {0}));
    pad_edit(edit, 0);
    root.children = {std::move(combo), std::move(edit)};
    return root;
}

// --------------------------------------------------------------------------
// Items "0" to "<count - 1>" of a Combo.
// --------------------------------------------------------------------------
void set_items(Widget& combo, const int count)
{
    std::vector<Value> items;
    for (int i = 0; i < count; ++i) {
        items.push_back(Value::String(std::to_string(i)));
    }
    combo.props["items"] = Value::List(std::move(items));
}

// --------------------------------------------------------------------------
// Multiline TextEdit (0, 0, 100, 60): text from (5, 3), lines of 12.
// --------------------------------------------------------------------------
Widget make_multiline(const std::string& value)
{
    Widget root = make_widget("Column", "main", {0, 0, 100, 100});
    Widget edit = make_widget("TextEdit", "main/edit0", {0, 0, 100, 60});
    edit.props["value"] = Value::String(value);
    edit.props["multiline"] = Value::Bool(true);
    edit.box.font = metrics().font("ui", 12);
    edit.box.color = Color::rgb(0xFFFFFF);
    pad_edit(edit, 3);
    edit.handlers.push_back(make_handler("change", "rename", {nullptr}, {0}));
    root.children = {std::move(edit)};
    return root;
}

// --------------------------------------------------------------------------
// Column 0..100 × 0..100: Scroll of height 60, five clickable rows of 40.
// --------------------------------------------------------------------------
Widget make_scroll()
{
    Widget root = make_widget("Column", "main", {});
    Widget scroll = make_widget("Scroll", "main/scroll", {});
    scroll.props["height"] = Value::Px(60);
    Widget column = make_widget("Column", "main/scroll/column0", {});
    for (int i = 0; i < 5; ++i) {
        Widget row = make_widget("Row", "main/scroll/row" + std::to_string(i), {});
        row.props["height"] = Value::Px(40);
        row.handlers.push_back(make_handler("click", "pick", {i}));
        column.children.push_back(std::move(row));
    }
    scroll.children = {std::move(column)};
    root.children = {std::move(scroll)};
    return root;
}

// --------------------------------------------------------------------------
RuntimeLog& scroll_log()
{
    static RuntimeLog log;
    return log;
}

const DrawOptions kOptions;

// --------------------------------------------------------------------------
// Filled rectangles and drawn texts.
// --------------------------------------------------------------------------
struct Drawing
{
    std::vector<std::pair<Rect, Color>> fills;
    std::vector<std::pair<Vec2, std::string>> texts;
};

// --------------------------------------------------------------------------
// Painter that records them.
// --------------------------------------------------------------------------
class RecordingPainter final : public Painter
{
  public:
    Drawing drawing;

    void rect(const Rect& r, const Fill& fill, const Stroke&, const Corners&) override
    {
        if (fill.color.visible()) {
            drawing.fills.emplace_back(r, fill.color);
        }
    }
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke&) override {}
    void text(Vec2 baseline, const Font&, Color, std::string_view t) override { drawing.texts.emplace_back(baseline, t); }
    void image(const ImageFile&, const ImageFill&) override {}
    void push_clip(const Rect&) override {}
    void pop_clip() override {}
};

// --------------------------------------------------------------------------
Drawing draw(Widget root, const Interaction* ia)
{
    RecordingPainter painter;
    std::vector<LayoutBox> boxes;
    RuntimeLog log;
    const DrawOptions options;
    draw_tree(root, {.assets = assets(), .options = options, .log = log, .interaction = ia}, painter, boxes);
    return painter.drawing;
}

// --------------------------------------------------------------------------
std::vector<std::string> calls(const std::vector<QueuedEvent>& events)
{
    std::vector<std::string> out;
    for (const auto& e : events)
        out.push_back(e.event + " " + e.action + nlohmann::json(e.args).dump());
    return out;
}

}   // namespace

TEST_SUITE("interaction")
{
    // ----------------------------------------------------------------------
    TEST_CASE("topmost and find_widget: drawing order, invisible nodes ignored")
    {
        Widget root = make_tree();
        const auto any = [](const Widget&) { return true; };
        REQUIRE_NE(topmost(root, {20, 10}, any), nullptr);
        CHECK_EQ(topmost(root, {20, 10}, any)->path, "main/button0/label0");
        CHECK_EQ(topmost(root, {80, 10}, any)->path, "main/button0");
        CHECK_EQ(topmost(root, {20, 10}, [](const Widget& w) { return has_handler(w, "click"); })->path, "main/button0");
        CHECK_EQ(topmost(root, {20, 90}, [](const Widget& w) { return w.widget_type().takes_clicks(); }), nullptr);
        CHECK_EQ(topmost(root, {100, 10}, any), nullptr);   // right edge excluded

        CHECK_EQ(find_widget(root, "main/slider0"), &root.children[2]);
        root.children[0].box.visible = false;
        CHECK_EQ(topmost(root, {20, 10}, any)->path, "main");
        CHECK_EQ(find_widget(root, "main/button0/label0"), nullptr);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("queue_event: handlers of the event only, `$value` replaced")
    {
        const Widget root = make_tree();
        std::vector<QueuedEvent> out;
        queue_event(root.children[2], "change", 4.0, out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].path, "main/slider0");
        CHECK_EQ(out[0].args, (std::vector<nlohmann::json>{"tempo", 4.0}));
        CHECK_EQ(out[0].source, "t.layout:3:5");
        queue_event(root.children[2], "submit", 1, out);
        CHECK_EQ(out.size(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("click on release, over the pressed node only")
    {
        const Widget root = make_tree();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(20, 10), metrics(), out);
        CHECK_EQ(ia.hovered(), "main/button0");   // the label is not interactive
        ia.update(root, at(20, 10, true), metrics(), out);
        CHECK(out.empty());
        ia.update(root, at(20, 10), metrics(), out);
        CHECK_EQ(calls(out), std::vector<std::string>{"click pick[2]"});

        // Press on the button, release elsewhere: canceled.
        out.clear();
        ia.update(root, at(20, 10, true), metrics(), out);
        ia.update(root, at(20, 90), metrics(), out);
        CHECK(out.empty());

        // Press outside the layout (another window of the host): ignored.
        Input outside = at(20, 10, true);
        outside.hovered = false;
        ia.update(root, outside, metrics(), out);
        ia.update(root, at(20, 10), metrics(), out);
        CHECK(out.empty());
        CHECK_EQ(ia.hovered(), "main/button0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("right click and double click")
    {
        const Widget root = make_tree();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(20, 10, false, true), metrics(), out);
        ia.update(root, at(20, 10), metrics(), out);
        CHECK_EQ(calls(out), std::vector<std::string>{"right-click menu[]"});

        out.clear();
        Input second = at(20, 10, true);
        second.double_click[Input::Left] = true;
        ia.update(root, second, metrics(), out);
        ia.update(root, at(20, 10), metrics(), out);
        CHECK_EQ(calls(out), (std::vector<std::string>{"double-click open[]", "click pick[2]"}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Toggle: change with the inverted value, on release")
    {
        const Widget root = make_tree();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(20, 30, true), metrics(), out);
        CHECK(out.empty());
        ia.update(root, at(20, 30), metrics(), out);
        CHECK_EQ(calls(out), std::vector<std::string>{"change mute[false]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Slider: change on each new value while dragging, then release")
    {
        Widget root = make_tree();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(30, 50, true), metrics(), out);
        ia.update(root, at(31, 50, true), metrics(), out);    // same integer value: nothing
        ia.update(root, at(250, 90, true), metrics(), out);   // outside the Slider: clamped, drag kept
        ia.update(root, at(250, 90), metrics(), out);
        CHECK_EQ(calls(out), (std::vector<std::string>{"change volume[\"tempo\",3.0]", "change volume[\"tempo\",10.0]",
                                                       "release volume[\"tempo\",10.0]"}));

        // step: 0.1.
        root.children[2].props["max"] = Value::Number(1.5);
        root.children[2].props["step"] = Value::Number(0.1);
        out.clear();
        ia.update(root, at(40, 50, true), metrics(), out);    // 0.6
        ia.update(root, at(41, 50, true), metrics(), out);    // 0.615: same value, nothing
        ia.update(root, at(250, 50, true), metrics(), out);   // clamped to 1.5
        ia.update(root, at(250, 50), metrics(), out);
        CHECK_EQ(calls(out), (std::vector<std::string>{"change volume[\"tempo\",0.6]", "change volume[\"tempo\",1.5]",
                                                       "release volume[\"tempo\",1.5]"}));

        // step: 0.01.
        root.children[2].props["step"] = Value::Number(0.01);
        out.clear();
        ia.update(root, at(37.4, 50, true), metrics(), out);   // 0.561
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].args[1].get<double>(), doctest::Approx(0.56));
        ia.update(root, at(37.4, 50), metrics(), out);

        // Default bounds: 0 to 100.
        root.children[2].props.erase("min");
        root.children[2].props.erase("max");
        root.children[2].props.erase("step");
        out.clear();
        ia.update(root, at(37.4, 50, true), metrics(), out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].args[1].get<double>(), 37);
        ia.update(root, at(37.4, 50), metrics(), out);

        // Slider gone during the drag: dropped without release.
        root.children.pop_back();
        out.clear();
        ia.update(root, at(50, 50, true), metrics(), out);
        ia.update(root, at(50, 50), metrics(), out);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("reset: pending press forgotten")
    {
        const Widget root = make_tree();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(20, 10, true), metrics(), out);
        ia.reset();
        ia.update(root, at(20, 10), metrics(), out);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("cancel: pending press forgotten, a button still down is not a new press")
    {
        const Widget root = make_tree();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(20, 10, true), metrics(), out);
        ia.cancel();
        ia.update(root, at(20, 10, true), metrics(), out);
        ia.update(root, at(20, 10), metrics(), out);
        CHECK(out.empty());

        // The next press is normal.
        ia.update(root, at(20, 10, true), metrics(), out);
        ia.update(root, at(20, 10), metrics(), out);
        CHECK_FALSE(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("cancel: scroll position kept")
    {
        const Widget root = make_multiline(std::string(80, 'a'));
        Interaction ia;
        std::vector<QueuedEvent> out;
        Input in = at(50, 20);
        in.shift = true;
        in.wheel.y = -1;
        ia.update(root, in, metrics(), out);
        const float x = ia.edit_layout(metrics(), root.children[0]).scroll.position.x;
        CHECK_GT(x, 0);
        ia.cancel();
        CHECK_EQ(ia.edit_layout(metrics(), root.children[0]).scroll.position.x, x);
    }

    // ----------------------------------------------------------------------
    // Tree of make_tree() with an Overlay (0, 0, 100, 100) of content (20, 20, 60, 60), which contains a
    // button (30, 30, 40, 20); it also contains a closed Overlay, with the same content but without a button.
    // ----------------------------------------------------------------------
    Widget make_overlays()
    {
        const auto make = [](const std::string& path, std::size_t order) {
            Widget overlay = make_widget("Overlay", path, {0, 0, 100, 100});
            overlay.floating_order = order;
            overlay.handlers.push_back(make_handler("close", "close", {path}));
            overlay.children.push_back(make_widget("Column", path + "/column0", {20, 20, 60, 60}));
            return overlay;
        };
        Widget root = make_tree();
        Widget outer = make("main/overlay0", 1);
        Widget button = make_widget("Button", "main/overlay0/column0/button0", {30, 30, 40, 20});
        button.handlers.push_back(make_handler("click", "ok"));
        outer.children[0].children.push_back(std::move(button));
        Widget inner = make("main/overlay0/overlay0", 2);
        inner.box.visible = false;
        outer.floating.push_back(std::move(inner));
        root.floating.push_back(std::move(outer));
        return root;
    }

    // ----------------------------------------------------------------------
    TEST_CASE("open_overlays: visible ones, in reading order")
    {
        Widget root = make_overlays();
        CHECK_EQ(open_overlays(root).size(), 1);
        root.floating[0].floating[0].box.visible = true;
        auto open = open_overlays(root);
        REQUIRE_EQ(open.size(), 2);
        CHECK_EQ(open[1]->path, "main/overlay0/overlay0");

        // Written in a child, but before the others.
        Widget first = make_widget("Overlay", "main/button0/overlay0", {});
        root.children[0].floating.push_back(std::move(first));
        open = open_overlays(root);
        REQUIRE_EQ(open.size(), 3);
        CHECK_EQ(open[0]->path, "main/button0/overlay0");

        root.floating[0].box.visible = false;   // with those it contains
        CHECK_EQ(open_overlays(root).size(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Overlay: the rest of the tree is inert, click in the content")
    {
        Widget root = make_overlays();
        Interaction ia;
        std::vector<QueuedEvent> out;
        // Toggle and button of the root, under the backdrop.
        ia.update(root, at(5, 30), metrics(), out);
        CHECK(ia.captures_keyboard());
        CHECK_FALSE(ia.captures_text());
        CHECK_NE(ia.hovered(), "main/toggle0");
        ia.update(root, at(50, 50, true), metrics(), out);   // Slider below, column of the Overlay above
        ia.update(root, at(50, 50), metrics(), out);
        CHECK(out.empty());

        ia.update(root, at(50, 40), metrics(), out);
        CHECK_EQ(ia.hovered(), "main/overlay0/column0/button0");
        ia.update(root, at(50, 40, true), metrics(), out);
        ia.update(root, at(50, 40), metrics(), out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].action, "ok");
        ia.update(root, at(5, 10, false, true), metrics(), out);
        ia.update(root, at(5, 10), metrics(), out);
        CHECK_EQ(out.size(), 1);   // right click below: nothing

        // Closed, the root reacts again.
        root.floating[0].box.visible = false;
        out.clear();
        ia.update(root, at(5, 30), metrics(), out);
        CHECK_FALSE(ia.captures_keyboard());
        CHECK_EQ(ia.hovered(), "main/toggle0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Overlay: close by Escape or by a click that starts and ends on the backdrop")
    {
        Widget root = make_overlays();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(5, 5), metrics(), out);
        ia.update(root, at(5, 5, true), metrics(), out);
        CHECK(out.empty());
        ia.update(root, at(5, 5), metrics(), out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].event, "close");
        CHECK_EQ(out[0].args[0], "main/overlay0");

        out.clear();
        for (const auto& [from, to] : {std::pair{Vec2{5, 5}, Vec2{50, 70}}, std::pair{Vec2{50, 70}, Vec2{5, 5}}}) {
            ia.update(root, at(from.x, from.y, true), metrics(), out);
            ia.update(root, at(to.x, to.y), metrics(), out);
        }
        CHECK(out.empty());

        Input escape = key(Input::KeyEscape);
        ia.update(root, escape, metrics(), out);   // repeat
        CHECK(out.empty());
        escape.escape = true;
        ia.update(root, escape, metrics(), out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].event, "close");

        // Two open: the topmost only, even without a handler.
        out.clear();
        root.floating[0].floating[0].box.visible = true;
        ia.update(root, escape, metrics(), out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].args[0], "main/overlay0/overlay0");
        out.clear();
        root.floating[0].floating[0].handlers.clear();
        ia.update(root, escape, metrics(), out);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Overlay: a press pending when it opens is forgotten")
    {
        Widget root = make_overlays();
        root.floating[0].box.visible = false;
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(20, 10, true), metrics(), out);
        root.floating[0].box.visible = true;
        ia.update(root, at(20, 10, true), metrics(), out);
        ia.update(root, at(20, 10), metrics(), out);
        CHECK(out.empty());   // neither click nor close
    }

    // ----------------------------------------------------------------------
    // Tree of make_tree() with two Dialog of 60 × 40: "a" at (0, 0), over the button and the Toggle, "b" at (30,
    // 10). Title bar of 10 px, cross of 10 px on the right. The size of the root is 200 × 200.
    // ----------------------------------------------------------------------
    Widget make_dialogs()
    {
        const auto make = [](const std::string& path, std::size_t order, float x, float y) {
            Widget dialog = make_widget("Dialog", path, {x, y, 60, 40});
            dialog.floating_order = order;
            dialog.handlers.push_back(make_handler("close", "close", {path}));
            dialog.dialog = DialogInfo{
                .title = {x, y, 60, 10},
                .close = {x + 50, y, 10, 10},
                .place = {x, y},
                .min = {0, 0},
                .max = {140, 160},
            };
            Widget button = make_widget("Button", path + "/button0", {x + 10, y + 20, 10, 10});
            button.handlers.push_back(make_handler("click", "ok", {path}));
            dialog.children.push_back(std::move(button));
            return dialog;
        };
        Widget root = make_tree();
        root.rect = {0, 0, 200, 200};
        root.floating.push_back(make("main/a", 1, 0, 0));
        root.floating.push_back(make("main/b", 2, 30, 10));
        return root;
    }

    // ----------------------------------------------------------------------
    std::vector<std::string> paths(const std::vector<const Widget*>& widgets)
    {
        std::vector<std::string> found;
        for (const Widget* w : widgets) {
            found.push_back(w->path);
        }
        return found;
    }

    // ----------------------------------------------------------------------
    TEST_CASE("open_dialogs: layer, order, nested")
    {
        using Paths = std::vector<std::string>;
        Widget root = make_dialogs();
        CHECK_EQ(paths(open_dialogs(root, {})), (Paths{"main/a", "main/b"}));
        CHECK_EQ(paths(open_dialogs(root, Paths{"main/b", "main/a"})), (Paths{"main/b", "main/a"}));
        CHECK_EQ(paths(open_dialogs(root, Paths{"main/a"})), (Paths{"main/b", "main/a"}));

        // Nested: right after its parent, whatever the order. In a child: reading order.
        Widget nested = make_widget("Dialog", "main/a/n", {});
        nested.floating_order = 3;
        root.floating[0].floating.push_back(nested);
        Widget first = make_widget("Dialog", "main/button0/d", {});
        root.children[0].floating.push_back(first);
        CHECK_EQ(paths(open_dialogs(root, {})), (Paths{"main/button0/d", "main/a", "main/a/n", "main/b"}));
        CHECK_EQ(paths(open_dialogs(root, Paths{"main/a/n", "main/a"})), (Paths{"main/button0/d", "main/b", "main/a", "main/a/n"}));

        // That of an Overlay is in its layer.
        Widget overlay = make_widget("Overlay", "main/o", {});
        overlay.floating.push_back(make_widget("Dialog", "main/o/d", {}));
        root.floating.push_back(std::move(overlay));
        CHECK_EQ(open_dialogs(root, {}).size(), 4);
        CHECK_EQ(paths(open_dialogs(root.floating[2], {})), Paths{"main/o/d"});

        root.floating[0].box.visible = false;   // with those it contains
        CHECK_EQ(paths(open_dialogs(root, {})), (Paths{"main/button0/d", "main/b"}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: takes the pointer, the rest of the root still reacts")
    {
        const Widget root = make_dialogs();
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x, float y) {
            out.clear();
            ia.update(root, at(x, y, true), metrics(), out);
            ia.update(root, at(x, y), metrics(), out);
        };
        ia.update(root, at(25, 35), metrics(), out);
        CHECK_FALSE(ia.captures_keyboard());
        CHECK(ia.captures_wheel());
        click(25, 35);   // "a" over the Toggle
        CHECK(out.empty());
        click(15, 25);   // its button
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].action, "ok");
        click(95, 30);   // Toggle, next to the Dialog
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].action, "mute");
        CHECK_FALSE(ia.captures_wheel());

        // Press in the root, release over a Dialog: no click on what is below.
        out.clear();
        ia.update(root, at(95, 30, true), metrics(), out);
        ia.update(root, at(5, 30), metrics(), out);
        CHECK(out.empty());

        // Escape is not for a Dialog.
        Input escape = key(Input::KeyEscape);
        escape.escape = true;
        ia.update(root, escape, metrics(), out);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: close by the cross, pressed and released on it")
    {
        Widget root = make_dialogs();
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto drag = [&](Vec2 from, Vec2 to) {
            out.clear();
            ia.update(root, at(from.x, from.y, true), metrics(), out);
            ia.update(root, at(to.x, to.y), metrics(), out);
        };
        drag({85, 15}, {85, 15});
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].event, "close");
        CHECK_EQ(out[0].args[0], "main/b");
        drag({85, 15}, {85, 45});
        CHECK(out.empty());
        drag({50, 15}, {85, 15});
        CHECK(out.empty());

        // Without a handler, there is no cross: the whole bar moves.
        root.floating[1].handlers.clear();
        root.floating[1].dialog->close = {};
        ia.update(root, at(85, 15, true), metrics(), out);
        ia.update(root, at(95, 15, true), metrics(), out);
        CHECK(ia.layout_changed());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: moved by its title bar, within the root, until its written place changes")
    {
        Widget root = make_dialogs();
        Widget& b = root.floating[1];
        b.box.k = 2;
        b.props["x"] = Value::Px(30);
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(60, 45, true), metrics(), out);   // content: does not move
        ia.update(root, at(80, 65, true), metrics(), out);
        CHECK_FALSE(ia.layout_changed());
        ia.update(root, at(80, 65), metrics(), out);

        ia.update(root, at(40, 15, true), metrics(), out);
        CHECK_FALSE(ia.layout_changed());
        ia.update(root, at(60, 20, true), metrics(), out);
        CHECK(ia.layout_changed());
        CHECK_EQ(ia.dialog_offset(b).x, doctest::Approx(20));
        CHECK_EQ(ia.dialog_offset(b).y, doctest::Approx(5));
        CHECK_EQ(ia.dialog_offset(root.floating[0]).x, 0);

        // Out of the root, even without the hover: bounded. Lost pointer: nothing.
        Input outside = at(900, -900, true);
        outside.hovered = false;
        ia.update(root, outside, metrics(), out);
        CHECK_EQ(ia.dialog_offset(b).x, doctest::Approx(110));
        CHECK_EQ(ia.dialog_offset(b).y, doctest::Approx(-10));
        outside.pointer = {-3e38f, -3e38f};
        ia.update(root, outside, metrics(), out);
        CHECK_EQ(ia.dialog_offset(b).x, doctest::Approx(110));
        ia.update(root, at(40, 15), metrics(), out);

        // In px, and kept while the Dialog is closed, but not after reset().
        b.box.k = 4;
        CHECK_EQ(ia.dialog_offset(b).x, doctest::Approx(220));
        b.box.visible = false;
        ia.update(root, at(190, 190), metrics(), out);
        ia.cancel();
        b.box.visible = true;
        ia.update(root, at(190, 190), metrics(), out);
        CHECK_EQ(ia.dialog_offset(b).x, doctest::Approx(220));
        Interaction copy = ia;
        copy.reset();
        CHECK_EQ(copy.dialog_offset(b).x, 0);

        b.props["x"] = Value::Px(31);
        CHECK_EQ(ia.dialog_offset(b).x, 0);
        ia.update(root, at(190, 190), metrics(), out);
        b.props["x"] = Value::Px(30);
        CHECK_EQ(ia.dialog_offset(b).x, 0);   // forgotten
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: a press or an opening brings it to the front")
    {
        using Paths = std::vector<std::string>;
        Widget root = make_dialogs();
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto order = [&] {
            const auto o = ia.dialog_order();
            return Paths(o.begin(), o.end());
        };
        ia.update(root, at(190, 190), metrics(), out);
        CHECK_EQ(order(), (Paths{"main/a", "main/b"}));
        ia.update(root, at(5, 30, true), metrics(), out);
        ia.update(root, at(5, 30), metrics(), out);
        CHECK_EQ(order(), (Paths{"main/b", "main/a"}));
        ia.update(root, at(45, 30, true), metrics(), out);   // common part: "a" stays in front
        ia.update(root, at(45, 30), metrics(), out);
        CHECK_EQ(order(), (Paths{"main/b", "main/a"}));
        ia.update(root, at(80, 45, false, true), metrics(), out);
        ia.update(root, at(80, 45), metrics(), out);
        CHECK_EQ(order(), (Paths{"main/a", "main/b"}));

        root.floating[0].box.visible = false;
        ia.update(root, at(190, 190), metrics(), out);
        CHECK_EQ(order(), Paths{"main/b"});
        root.floating[0].box.visible = true;
        ia.update(root, at(190, 190), metrics(), out);
        CHECK_EQ(order(), (Paths{"main/b", "main/a"}));

        // A nested one takes its parent with it.
        Widget nested = make_widget("Dialog", "main/b/n", {150, 150, 20, 20});
        root.floating[1].floating.push_back(nested);
        ia.update(root, at(190, 190), metrics(), out);
        CHECK_EQ(paths(open_dialogs(root, ia.dialog_order())), (Paths{"main/a", "main/b", "main/b/n"}));
        ia.update(root, at(5, 30, true), metrics(), out);
        ia.update(root, at(5, 30), metrics(), out);
        ia.update(root, at(155, 155, true), metrics(), out);
        CHECK_EQ(paths(open_dialogs(root, ia.dialog_order())), (Paths{"main/a", "main/b", "main/b/n"}));

        // The nodes of another root are not touched.
        Widget other = make_widget("Column", "other", {0, 0, 10, 10});
        ia.update(other, at(5, 5), metrics(), out);
        CHECK_EQ(order().size(), 3);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: with an Overlay")
    {
        Widget root = make_dialogs();
        Widget overlay = make_widget("Overlay", "main/o", {0, 0, 200, 200});
        overlay.floating_order = 3;
        overlay.handlers.push_back(make_handler("close", "close", {"main/o"}));
        Widget inner = root.floating[1];
        inner.path = "main/o/d";
        inner.handlers = {make_handler("close", "close", {"main/o/d"})};
        overlay.floating.push_back(std::move(inner));
        root.floating.push_back(std::move(overlay));
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x, float y) {
            out.clear();
            ia.update(root, at(x, y, true), metrics(), out);
            ia.update(root, at(x, y), metrics(), out);
        };
        ia.update(root, at(190, 190), metrics(), out);
        click(60, 45);   // content of the inner Dialog: not the backdrop
        CHECK(out.empty());
        click(85, 15);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].args[0], "main/o/d");
        click(15, 25);   // button of "a", under the backdrop
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].args[0], "main/o");

        ia.update(root, at(40, 15, true), metrics(), out);
        ia.update(root, at(50, 15, true), metrics(), out);
        CHECK_EQ(ia.dialog_offset(root.floating[2].floating[0]).x, doctest::Approx(10));

        // The Overlay closes during the drag.
        root.floating[2].box.visible = false;
        ia.update(root, at(60, 15, true), metrics(), out);
        CHECK_FALSE(ia.layout_changed());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: focus and list of its controls")
    {
        Widget root = make_widget("Column", "main", {0, 0, 200, 200});
        Widget dialog = make_widget("Dialog", "main/d", {0, 0, 100, 100});
        dialog.dialog = DialogInfo{.title = {0, 70, 100, 10}, .place = {0, 0}, .min = {0, 0}, .max = {100, 100}};
        dialog.children.push_back(make_controls());   // Combo at y = 0, TextEdit at y = 40
        root.floating.push_back(std::move(dialog));
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x, float y) {
            ia.update(root, at(x, y, true), metrics(), out);
            ia.update(root, at(x, y), metrics(), out);
        };
        click(50, 10);
        CHECK_EQ(ia.combo(), "main/combo0");
        click(150, 150);
        CHECK(ia.combo().empty());
        click(50, 50);
        CHECK_EQ(ia.focused(), "main/edit0");
        click(50, 75);   // title bar
        CHECK(ia.focused().empty());
        click(50, 50);
        root.floating[0].box.visible = false;
        ia.update(root, at(150, 150), metrics(), out);
        CHECK(ia.focused().empty());
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Overlay: Escape first leaves a TextEdit or closes the list of a Combo")
    {
        Widget root = make_widget("Column", "main", {0, 0, 100, 100});
        Widget overlay = make_widget("Overlay", "main/overlay0", {0, 0, 100, 100});
        overlay.handlers.push_back(make_handler("close", "close"));
        overlay.children.push_back(make_controls());   // Combo at y = 0, TextEdit at y = 40
        root.floating.push_back(std::move(overlay));
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x, float y) {
            ia.update(root, at(x, y, true), metrics(), out);
            ia.update(root, at(x, y), metrics(), out);
        };
        Input escape = key(Input::KeyEscape);
        escape.escape = true;

        click(50, 50);
        CHECK_EQ(ia.focused(), "main/edit0");
        ia.update(root, escape, metrics(), out);
        CHECK(ia.focused().empty());
        CHECK(out.empty());
        click(50, 10);
        CHECK_EQ(ia.combo(), "main/combo0");
        ia.update(root, escape, metrics(), out);
        CHECK(ia.combo().empty());
        CHECK(out.empty());
        ia.update(root, escape, metrics(), out);
        REQUIRE_EQ(out.size(), 1);
        CHECK_EQ(out[0].event, "close");

        // The focus is dropped with the Overlay.
        click(50, 50);
        CHECK_FALSE(ia.focused().empty());
        root.floating[0].box.visible = false;
        ia.update(root, at(50, 50), metrics(), out);
        CHECK(ia.focused().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("combo_list: below the control, above when there is no room")
    {
        Widget root = make_controls();
        const ComboList below = combo_list(root.children[0], root.rect);
        CHECK_EQ(below.count, 3);
        CHECK_EQ(below.rect.y, 20);
        CHECK_EQ(below.rect.h, 60);
        CHECK_EQ(below.at({10, 45}), 1u);
        CHECK_FALSE(below.at({10, 85}).has_value());

        root.children[0].rect.y = 80;
        CHECK_EQ(combo_list(root.children[0], root.rect).rect.y, 20);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ComboList: visible items, partly or wholly, within the items of the list")
    {
        ComboList list;
        list.item_height = 20;
        list.count = 10;
        list.scroll.view.h = 80;

        // Scrolled by a row and a half: rows 1 (half) to 5 (half).
        list.scroll.position.y = 30;
        const auto [first, last] = list.visible_items();
        CHECK_EQ(first, 1);
        CHECK_EQ(last, 6);

        // Rows exactly in the view: no extra row after them.
        list.scroll.position.y = 40;
        CHECK_EQ(list.visible_items().first, 2);
        CHECK_EQ(list.visible_items().last, 6);

        // View past the last item: up to the last item only.
        list.scroll.position.y = 150;
        CHECK_EQ(list.visible_items().last, 10);

        // Rows without height: none.
        list.item_height = 0;
        CHECK_EQ(list.visible_items().first, 0);
        CHECK_EQ(list.visible_items().last, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("combo_list: as many whole rows as fit on the chosen side, then a scroll with a bar")
    {
        Widget root = make_controls();
        Widget& combo = root.children[0];
        set_items(combo, 10);

        // Below: 80 of room, 4 rows of 20 out of 10.
        const ComboList below = combo_list(combo, root.rect);
        CHECK_EQ(below.rect.y, 20);
        CHECK_EQ(below.rect.h, 80);
        CHECK(below.scroll.vertical.visible);
        CHECK_FALSE(below.scroll.horizontal.visible);
        CHECK_EQ(below.scroll.view.w, 100 - kScrollBarThickness);
        CHECK_EQ(below.at({10, 25}), 0u);
        CHECK_FALSE(below.at({95, 25}).has_value());   // on the bar

        // Scrolled by two rows; clamped to the last rows.
        const ComboList scrolled = combo_list(combo, root.rect, 40);
        CHECK_EQ(scrolled.at({10, 25}), 2u);
        CHECK_EQ(scrolled.item(2).y, 20);
        CHECK_EQ(combo_list(combo, root.rect, 500).scroll.position.y, 120);

        // The chosen item in the middle of the visible rows, clamped.
        CHECK_EQ(below.reveal(6), 90);
        CHECK_EQ(below.reveal(0), 0);
        CHECK_EQ(below.reveal(9), 120);

        // As much room on both sides: below, 2 rows. At the bottom: above, 4 rows.
        combo.rect.y = 40;
        CHECK_EQ(combo_list(combo, root.rect).rect.y, 60);
        CHECK_EQ(combo_list(combo, root.rect).rect.h, 40);
        combo.rect.y = 80;
        CHECK_EQ(combo_list(combo, root.rect).rect.y, 0);
        CHECK_EQ(combo_list(combo, root.rect).rect.h, 80);

        // Less room than a row: one row anyway.
        combo.rect.y = 0;
        root.rect.h = 30;
        CHECK_EQ(combo_list(combo, root.rect).rect.h, 20);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: long list opened on the chosen item, scrolled by the wheel and the bar")
    {
        Widget root = make_controls();
        set_items(root.children[0], 10);
        root.children[0].props["value"] = Value::Number(6);
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(10, 10, true), metrics(), out);
        ia.update(root, at(10, 10), metrics(), out);
        REQUIRE_EQ(ia.combo(), "main/combo0");
        CHECK_EQ(ia.combo_scroll(), 90);

        // Wheel over the list: 3 rows a notch, clamped; taken from the host.
        Input wheel = at(10, 50);
        wheel.wheel.y = -1;
        ia.update(root, wheel, metrics(), out);
        CHECK_EQ(ia.combo_scroll(), 120);
        CHECK(ia.captures_wheel());
        CHECK_EQ(ia.combo_item(), 7u);   // (50 - 20 + 120) / 20

        // Thumb (y from 68 to 100) dragged upwards: neither closed nor chosen.
        ia.update(root, at(94, 80, true), metrics(), out);
        CHECK_EQ(ia.combo(), "main/combo0");
        CHECK(ia.bar_active("main/combo0", Axis::Y));
        ia.update(root, at(10, 50, true), metrics(), out);
        CHECK_EQ(ia.combo_scroll(), 45);   // 30 px of track: 30 * (200 - 80) / (80 - 32)
        CHECK_FALSE(ia.combo_item().has_value());
        ia.update(root, at(10, 50), metrics(), out);
        CHECK_EQ(ia.combo(), "main/combo0");
        CHECK(out.empty());

        // Item chosen in the list scrolled to the end again (from 45, two notches).
        ia.update(root, wheel, metrics(), out);
        ia.update(root, wheel, metrics(), out);
        REQUIRE_EQ(ia.combo_scroll(), 120);
        ia.update(root, at(10, 30, true), metrics(), out);
        ia.update(root, at(10, 30), metrics(), out);
        CHECK_EQ(calls(out), std::vector<std::string>{"change select[6]"});
        CHECK(ia.combo().empty());
        CHECK_EQ(ia.combo_scroll(), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Combo: list opened on release, item chosen, closed by a press outside or Escape")
    {
        const Widget root = make_controls();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(10, 10, true), metrics(), out);
        CHECK(ia.combo().empty());
        ia.update(root, at(10, 10), metrics(), out);
        CHECK_EQ(ia.combo(), "main/combo0");
        CHECK(ia.captures_keyboard());

        // The list goes in front of the TextEdit (y from 40 to 60).
        ia.update(root, at(10, 50), metrics(), out);
        CHECK_EQ(ia.combo_item(), 1u);
        CHECK(ia.hovered().empty());
        ia.update(root, at(10, 70, true), metrics(), out);
        ia.update(root, at(10, 70), metrics(), out);
        CHECK_EQ(calls(out), std::vector<std::string>{"change select[2]"});
        CHECK(ia.combo().empty());
        CHECK(ia.focused().empty());

        // Press outside the list: closed, with no other effect.
        out.clear();
        ia.update(root, at(10, 10, true), metrics(), out);
        ia.update(root, at(10, 10), metrics(), out);
        ia.update(root, at(10, 95, true), metrics(), out);
        CHECK(ia.combo().empty());
        ia.update(root, at(10, 95), metrics(), out);

        // Escape.
        ia.update(root, at(10, 10, true), metrics(), out);
        ia.update(root, at(10, 10), metrics(), out);
        REQUIRE_EQ(ia.combo(), "main/combo0");
        ia.update(root, key(Input::KeyEscape, 10, 10), metrics(), out);
        CHECK(ia.combo().empty());
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: focus, typing, editing keys, change and submit, focus lost")
    {
        const Widget root = make_controls();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 50, true), metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.focused(), "main/edit0");
        CHECK_EQ(ia.editor().text(), "hé");
        CHECK_EQ(ia.editor().caret(), 3);   // after "é", two bytes
        CHECK(ia.captures_keyboard());

        Input typed = at(95, 50);
        typed.text = "llo\t";   // control character discarded
        ia.update(root, typed, metrics(), out);
        CHECK_EQ(ia.editor().text(), "héllo");
        ia.update(root, key(Input::KeyLeft), metrics(), out);
        ia.update(root, key(Input::KeyLeft), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 4);
        ia.update(root, key(Input::KeyBackspace), metrics(), out);
        CHECK_EQ(ia.editor().text(), "hélo");
        ia.update(root, key(Input::KeyLeft), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 1);
        ia.update(root, key(Input::KeyDelete), metrics(), out);
        ia.update(root, key(Input::KeyEnd), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 3);
        ia.update(root, key(Input::KeyHome), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 0);
        Input enter = key(Input::KeyEnter);
        enter.ctrl = true;   // not multiline: Enter submits anyway
        ia.update(root, enter, metrics(), out);
        CHECK_EQ(calls(out), (std::vector<std::string>{"change rename[\"héllo\"]", "change rename[\"hélo\"]", "change rename[\"hlo\"]",
                                                       "submit search[\"hlo\"]"}));

        // Escape removes the focus; so does a press elsewhere.
        ia.update(root, key(Input::KeyEscape), metrics(), out);
        CHECK(ia.focused().empty());
        CHECK_FALSE(ia.captures_keyboard());
        ia.update(root, at(1, 50, true), metrics(), out);
        CHECK_EQ(ia.focused(), "main/edit0");
        CHECK_EQ(ia.editor().caret(), 0);
        ia.update(root, at(1, 50), metrics(), out);
        ia.update(root, at(10, 95, true), metrics(), out);
        CHECK(ia.focused().empty());

        // Without focus, keys have no effect.
        out.clear();
        ia.update(root, at(10, 95), metrics(), out);
        ia.update(root, key(Input::KeyBackspace), metrics(), out);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: value of the host read again after submit, focus kept")
    {
        Widget root = make_controls();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 50, true), metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);

        // Typing: the edited text wins over `value`, which has not changed.
        Input typed = at(95, 50);
        typed.text = "llo";
        ia.update(root, typed, metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.editor().text(), "héllo");

        // Value emptied by the action of `submit`: taken at the next frame, before the text typed at that frame.
        ia.update(root, key(Input::KeyEnter), metrics(), out);
        CHECK_EQ(ia.editor().text(), "héllo");
        root.children[1].props["value"] = Value::String("");
        typed.text = "a";
        ia.update(root, typed, metrics(), out);
        CHECK_EQ(ia.focused(), "main/edit0");
        CHECK_EQ(ia.editor().text(), "a");

        // Only once: the edited text wins again.
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.editor().text(), "a");

        // Another value: caret at its end.
        ia.update(root, key(Input::KeyEnter), metrics(), out);
        root.children[1].props["value"] = Value::String("next");
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.editor().text(), "next");
        CHECK_EQ(ia.editor().caret(), 4);

        // Same value: the caret does not move.
        ia.update(root, key(Input::KeyHome), metrics(), out);
        ia.update(root, key(Input::KeyEnter), metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: without on submit, Enter keeps the edited text")
    {
        Widget root = make_controls();
        std::erase_if(root.children[1].handlers, [](const WidgetHandler& handler) { return handler.event == "submit"; });
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 50, true), metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);

        Input typed = at(95, 50);
        typed.text = "llo";
        ia.update(root, typed, metrics(), out);
        ia.update(root, key(Input::KeyEnter), metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.editor().text(), "héllo");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit multiline: Enter inserts a line break, no submit, Ctrl+Enter ignored")
    {
        Widget root = make_controls();
        root.children[1].props["multiline"] = Value::Bool(true);
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 50, true), metrics(), out);
        Input enter = key(Input::KeyEnter);
        enter.ctrl = true;
        ia.update(root, enter, metrics(), out);
        CHECK_EQ(ia.editor().text(), "hé");
        CHECK(out.empty());
        ia.update(root, key(Input::KeyEnter), metrics(), out);
        CHECK_EQ(ia.editor().text(), "hé\n");
        CHECK_EQ(ia.editor().caret(), 4);
        CHECK_EQ(calls(out), std::vector<std::string>{"change rename[\"hé\\n\"]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit multiline: one drawn line per line break, caret on its line")
    {
        const Widget root = make_multiline("ab\nc\n\nd");
        const Drawing idle = draw(root, nullptr);
        REQUIRE_EQ(idle.texts.size(), 3);   // the empty line has no text
        CHECK_EQ(idle.texts[0].second, "ab");
        CHECK_EQ(idle.texts[1].second, "c");
        CHECK_EQ(idle.texts[2].second, "d");
        CHECK_EQ(idle.texts[1].first.y - idle.texts[0].first.y, 12);
        CHECK_EQ(idle.texts[2].first.y - idle.texts[0].first.y, 36);
        CHECK(idle.fills.empty());

        // Press far to the right of "c", then below the last line: the caret stays at the end of the line.
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 20, true), metrics(), out);
        ia.update(root, at(95, 20), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 4);
        Drawing p = draw(root, &ia);
        REQUIRE_EQ(p.fills.size(), 1);
        CHECK_EQ(p.fills[0].first.x, 5 + metrics().width(metrics().font("ui", 12), "c"));
        CHECK_EQ(p.fills[0].first.y, 3 + 12);
        CHECK_EQ(p.fills[0].first.h, 12);

        ia.update(root, at(95, 58, true), metrics(), out);
        ia.update(root, at(95, 58), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 7);
        p = draw(root, &ia);
        REQUIRE_EQ(p.fills.size(), 1);
        CHECK_EQ(p.fills[0].first.y, 3 + 36);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: one line, line breaks of the value shown as spaces")
    {
        Widget root = make_multiline("ab\r\ncd");
        root.children[0].props["multiline"] = Value::Bool(false);
        const Drawing idle = draw(root, nullptr);
        REQUIRE_EQ(idle.texts.size(), 1);
        CHECK_EQ(idle.texts[0].second, "ab cd");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: selection by dragging, Shift and double click")
    {
        const Widget root = make_multiline("ab cd\nef");
        const float cd = 5 + metrics().width(metrics().font("ui", 12), "ab ");
        Interaction ia;
        std::vector<QueuedEvent> out;

        // Drag, up to the outside of the node; a release ends it.
        ia.update(root, at(cd, 9, true), metrics(), out);
        ia.update(root, at(400, 300, true), metrics(), out);
        CHECK_EQ(ia.editor().selected_text(), "cd\nef");
        ia.update(root, at(400, 300), metrics(), out);
        ia.update(root, at(5, 9), metrics(), out);
        CHECK_EQ(ia.editor().selected_text(), "cd\nef");

        // Selection drawn on its two lines, caret included.
        const Drawing p = draw(root, &ia);
        REQUIRE_EQ(p.fills.size(), 3);
        CHECK_EQ(p.fills[0].first.x, cd);
        CHECK_EQ(p.fills[0].first.y, 3);
        CHECK_EQ(p.fills[0].second, Color::rgb(0x0000FF).with_opacity(0.35f));
        CHECK_EQ(p.fills[1].first.x, 5);
        CHECK_EQ(p.fills[1].first.y, 15);

        // Single press: selection dropped; Shift + press and Shift + arrow extend it.
        ia.update(root, at(cd, 9, true), metrics(), out);
        ia.update(root, at(cd, 9), metrics(), out);
        CHECK(ia.editor().selected_text().empty());
        Input shift = at(95, 9, true);
        shift.shift = true;
        ia.update(root, shift, metrics(), out);
        ia.update(root, at(95, 9), metrics(), out);
        CHECK_EQ(ia.editor().selected_text(), "cd");
        Input left = key(Input::KeyLeft);
        left.shift = true;
        ia.update(root, left, metrics(), out);
        CHECK_EQ(ia.editor().selected_text(), "c");

        // Double click on the first word, on its right half too.
        Input word = at(cd - 5, 9, true);
        word.double_click[Input::Left] = true;
        ia.update(root, word, metrics(), out);
        ia.update(root, at(cd - 5, 9), metrics(), out);
        CHECK_EQ(ia.editor().selected_text(), "ab");
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: dragging below the text scrolls step by step, a still pointer in the text does nothing")
    {
        const Widget root = make_multiline("0\n1\n2\n3\n4\n5\n6\n7");   // height 54: four and a half lines
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto drag = [&](float y, double time) {
            Input in = at(5, y, true);
            in.time = time;
            ia.update(root, in, metrics(), out);
        };
        drag(54, 0);   // fifth line, half visible: the text scrolls by six pixels
        CHECK_EQ(ia.editor().caret(), 8);
        CHECK_EQ(ia.edit_layout(metrics(), root.children[0]).scroll.position.y, 6);
        drag(54, 1);
        CHECK_EQ(ia.editor().caret(), 8);

        drag(65, 1.01);   // below the text: next line
        CHECK_EQ(ia.editor().caret(), 10);
        drag(65, 1.02);   // too early
        CHECK_EQ(ia.editor().caret(), 10);
        drag(65, 1.07);
        CHECK_EQ(ia.editor().caret(), 12);
        CHECK_EQ(ia.editor().selected_text(), "4\n5\n");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: select all, copy, cut and paste")
    {
        Widget root = make_multiline("ab\ncd");
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 20, true), metrics(), out);
        ia.update(root, at(95, 20), metrics(), out);

        // Without a selection: nothing to copy or cut.
        ia.update(root, key(Input::KeyCopy), metrics(), out);
        CHECK_FALSE(ia.copied().has_value());
        ia.update(root, key(Input::KeyCut), metrics(), out);
        CHECK_FALSE(ia.copied().has_value());

        ia.update(root, key(Input::KeySelectAll), metrics(), out);
        ia.update(root, key(Input::KeyCopy), metrics(), out);
        CHECK_EQ(ia.copied(), "ab\ncd");
        CHECK(out.empty());
        ia.update(root, at(10, 50), metrics(), out);
        CHECK_FALSE(ia.copied().has_value());   // one frame only

        ia.update(root, key(Input::KeyCut), metrics(), out);
        CHECK_EQ(ia.copied(), "ab\ncd");
        CHECK(ia.editor().text().empty());

        Input paste = key(Input::KeyPaste);
        paste.clipboard = "x\r\ny";
        ia.update(root, paste, metrics(), out);
        CHECK_EQ(ia.editor().text(), "x\ny");
        CHECK_EQ(calls(out), (std::vector<std::string>{"change rename[\"\"]", "change rename[\"x\\ny\"]"}));

        // The typed text replaces the selection; an empty clipboard changes nothing.
        ia.update(root, key(Input::KeySelectAll), metrics(), out);
        Input typed = at(10, 50);
        typed.text = "z";
        ia.update(root, typed, metrics(), out);
        CHECK_EQ(ia.editor().text(), "z");
        out.clear();
        ia.update(root, key(Input::KeyPaste), metrics(), out);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: Up and Down in multiline, caret blinking restarted by a move")
    {
        const Widget root = make_multiline("ab\ncd");
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto step = [&](Input in, double time) {
            in.time = time;
            ia.update(root, in, metrics(), out);
        };
        step(at(95, 9, true), 10);
        step(at(95, 9), 10.1);
        CHECK_EQ(ia.editor().caret(), 2);
        CHECK(ia.caret_visible());
        step(at(95, 9), 10.9);
        CHECK_FALSE(ia.caret_visible());
        CHECK(draw(root, &ia).fills.empty());
        step(at(95, 9), 11.3);
        CHECK(ia.caret_visible());

        step(key(Input::KeyDown), 12.1);   // off without the move
        CHECK_EQ(ia.editor().caret(), 5);
        CHECK(ia.caret_visible());
        step(key(Input::KeyUp), 12.2);
        CHECK_EQ(ia.editor().caret(), 2);

        Input fixed = at(95, 9);
        fixed.caret_blink = false;
        step(fixed, 13.2);
        CHECK(ia.caret_visible());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit multiline: wheel and bars without focus, position kept")
    {
        Widget root = make_multiline("0\n1\n2\n3\n4\n5\n6\n7");   // 102 for 60: maximum scroll 42
        root.children[0].handlers.push_back(make_handler("click", "pick"));
        const Widget& edit = root.children[0];
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto y = [&] { return ia.edit_layout(metrics(), edit).scroll.position.y; };
        const auto wheel = [&](float ticks, Vec2 p) {
            Input in = at(p.x, p.y);
            in.wheel.y = ticks;
            ia.update(root, in, metrics(), out);
        };
        wheel(-1, {50, 80});   // outside the node
        CHECK_EQ(y(), 0);
        CHECK_FALSE(ia.captures_wheel());
        wheel(-1, {50, 20});
        CHECK_EQ(y(), 36);
        CHECK(ia.captures_wheel());
        wheel(-1, {50, 20});
        CHECK_EQ(y(), 42);
        wheel(1, {50, 20});
        CHECK_EQ(y(), 6);
        CHECK(ia.focused().empty());

        // Scrolled text without focus, in full, and thumb of the bar (fallback color: theme without
        // border-ctl).
        const Drawing idle = draw(root, &ia);
        REQUIRE_EQ(idle.fills.size(), 1);
        CHECK_EQ(idle.fills[0].first.x, 88 + 2);
        CHECK_EQ(idle.texts.front().first.y, draw(root, nullptr).texts.front().first.y - 6);

        // Bar: neither focus nor click; dragged to the end, outside the node.
        ia.update(root, at(96, 10, true), metrics(), out);
        CHECK(ia.bar_active("main/edit0", Axis::Y));
        ia.update(root, at(300, 300, true), metrics(), out);
        CHECK_EQ(y(), 42);
        CHECK(ia.bar_active("main/edit0", Axis::Y));
        ia.update(root, at(96, 50), metrics(), out);
        CHECK(ia.focused().empty());
        CHECK(out.empty());
        ia.update(root, at(50, 50), metrics(), out);
        CHECK_FALSE(ia.bar_active("main/edit0", Axis::Y));

        // Focus: the click falls on the displayed line, and the position remains after the focus.
        ia.update(root, at(50, 5, true), metrics(), out);   // y = 5 - 3 + 42 = 44: fourth line
        ia.update(root, at(50, 5), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 7);
        const float shown = y();
        ia.update(root, key(Input::KeyEscape), metrics(), out);
        CHECK(ia.focused().empty());
        CHECK_EQ(y(), shown);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit: a press on right-aligned text places the caret")
    {
        Widget root = make_widget("Column", "main", {0, 0, 110, 20});
        Widget edit = make_widget("TextEdit", "main/edit0", {0, 0, 110, 20});
        edit.box.font = metrics().font("ui", 12);
        edit.box.text_align = Box::TextAlign::Right;
        pad_edit(edit, 0);
        edit.props["value"] = Value::String("abc");
        root.children = {std::move(edit)};
        Interaction ia;
        std::vector<QueuedEvent> out;
        const float begin = 104 - metrics().width(root.children[0].box.font, "abc");   // 110 - padding - caret
        ia.update(root, at(begin, 10, true), metrics(), out);
        ia.update(root, at(begin, 10), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 0);
        // Selection dragged to the end.
        ia.update(root, at(begin, 10, true), metrics(), out);
        ia.update(root, at(104, 10, true), metrics(), out);
        ia.update(root, at(104, 10), metrics(), out);
        CHECK_EQ(ia.editor().selected_text(), "abc");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit multiline: scrolling away from the caret, back to it on a key")
    {
        Widget root = make_multiline("0\n1\n2\n3\n4\n5\n6\n7");
        const Widget& edit = root.children[0];
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto y = [&] { return ia.edit_layout(metrics(), edit).scroll.position.y; };
        ia.update(root, at(5, 9, true), metrics(), out);
        ia.update(root, at(5, 9), metrics(), out);
        Input down = at(5, 9);
        down.wheel.y = -5;
        ia.update(root, down, metrics(), out);
        CHECK_EQ(y(), 42);
        ia.update(root, at(5, 9), metrics(), out);   // the caret does not call back the scroll
        CHECK_EQ(y(), 42);
        ia.update(root, key(Input::KeyHome, 5, 9), metrics(), out);   // no effect on the caret
        CHECK_EQ(y(), 0);

        // Press on a bar: the selection and the caret remain.
        ia.update(root, key(Input::KeySelectAll, 5, 9), metrics(), out);
        ia.update(root, at(96, 1, true), metrics(), out);
        ia.update(root, at(96, 59, true), metrics(), out);
        ia.update(root, at(96, 59), metrics(), out);
        CHECK_EQ(ia.focused(), "main/edit0");
        CHECK_EQ(ia.editor().selected_text(), ia.editor().text());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEdit multiline: horizontal wheel with Shift, not on one line")
    {
        Widget root = make_multiline(std::string(80, 'a'));
        const Widget& edit = root.children[0];
        Interaction ia;
        std::vector<QueuedEvent> out;
        Input in = at(50, 20);
        in.shift = true;
        in.wheel.y = -1;
        ia.update(root, in, metrics(), out);
        CHECK_EQ(ia.edit_layout(metrics(), edit).scroll.position.x, 36);
        CHECK(ia.edit_layout(metrics(), edit).scroll.horizontal.visible);

        root.children[0].props["multiline"] = Value::Bool(false);
        ia.reset();
        ia.update(root, in, metrics(), out);
        CHECK_EQ(ia.edit_layout(metrics(), edit).scroll.position.x, 0);
        CHECK_FALSE(ia.captures_wheel());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("topmost: children of a Scroll only in its view")
    {
        Widget root = make_scroll();
        link_parents(root);
        layout_tree(root, {0, 0, 100, 100}, {.assets = assets(), .options = kOptions, .log = scroll_log()});
        const auto click = [](const Widget& w) { return has_handler(w, "click"); };
        REQUIRE_NE(topmost(root, {10, 50}, click), nullptr);
        CHECK_EQ(topmost(root, {10, 50}, click)->path, "main/scroll/row1");
        CHECK_EQ(topmost(root, {10, 70}, click), nullptr);   // the third row overflows: hidden
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Scroll: wheel, bar, click on the scrolled row")
    {
        Widget root = make_scroll();   // content of 200 for 60: maximum scroll 140
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto step = [&](const Input& in) {
            link_parents(root);
            layout_tree(root, {0, 0, 100, 100}, {.assets = assets(), .options = kOptions, .log = scroll_log(), .interaction = &ia});
            ia.update(root, in, metrics(), out);
        };
        const auto row_y = [&](std::size_t i) { return root.children[0].children[0].children[i].rect.y; };
        Input wheel = at(10, 30);
        wheel.wheel.y = -1;
        step(wheel);
        CHECK(root.children[0].scroll->vertical.visible);
        CHECK_EQ(root.children[0].children[0].rect.w, 88);   // the bar takes its place
        CHECK(ia.layout_changed());
        CHECK(ia.captures_wheel());
        step(at(10, 30));
        CHECK_FALSE(ia.layout_changed());
        CHECK_EQ(row_y(0), -36);
        step(at(10, 10, true));   // y = 46: second row
        step(at(10, 10));
        CHECK_EQ(calls(out), std::vector<std::string>{"click pick[1]"});

        // Bar: no click; dragged to the end.
        out.clear();
        const float y = root.children[0].scroll->vertical.thumb.y + 2;
        step(at(95, y, true));
        CHECK(ia.bar_active("main/scroll", Axis::Y));
        step(at(95, 300, true));
        CHECK(ia.layout_changed());
        step(at(95, 300));
        CHECK_EQ(row_y(0), -140);
        CHECK(out.empty());
        const Drawing d = draw(root, &ia);
        REQUIRE_EQ(d.fills.size(), 1);   // thumb of the bar
        CHECK_EQ(d.fills[0].first.bottom(), 60 - 2);

        // Shortened content: position clamped to the bounds.
        root.children[0].children[0].children.resize(2);
        step(at(10, 30));
        CHECK_EQ(row_y(0), -20);
        root.children[0].children[0].children.resize(1);
        step(at(10, 30));
        CHECK_EQ(row_y(0), 0);
        CHECK_FALSE(ia.captures_wheel());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("scroll_to: position asked for by the engine, bounded by the layout")
    {
        Widget root = make_scroll();
        Interaction ia;
        const FrameContext frame = {.assets = assets(), .options = kOptions, .log = scroll_log(), .interaction = &ia};
        const auto first_row = [&] {
            link_parents(root);
            layout_tree(root, {0, 0, 100, 100}, frame);
            return root.children[0].children[0].children[0].rect.y;
        };
        const float start = first_row();

        ia.scroll_to("main/scroll", {0, 10});
        CHECK_EQ(ia.scroll_position("main/scroll").y, 10);
        CHECK_EQ(first_row(), start - 10);

        // Beyond the end: the last row stays in the view.
        ia.scroll_to("main/scroll", {0, 100000});
        CHECK_GT(first_row(), -100000);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Scroll: the wheel goes to the deepest node that overflows")
    {
        Widget root = make_scroll();
        auto& first = root.children[0].children[0].children[0];
        Widget edit = make_widget("TextEdit", "main/scroll/row0/edit0", {});
        edit.props["multiline"] = Value::Bool(true);
        edit.props["flex-grow"] = Value::Number(1);
        edit.props["value"] = Value::String("one line");
        first.children.push_back(std::move(edit));
        Interaction ia;
        std::vector<QueuedEvent> out;
        Input wheel = at(10, 20);
        const auto step = [&](float ticks) {
            wheel.wheel.y = ticks;
            link_parents(root);
            layout_tree(root, {0, 0, 100, 100}, {.assets = assets(), .options = kOptions, .log = scroll_log(), .interaction = &ia});
            ia.update(root, wheel, metrics(), out);
        };
        step(-1);   // the text fits: the Scroll scrolls
        CHECK_EQ(ia.scroll_position("main/scroll").y, 36);
        step(5);
        CHECK_EQ(ia.scroll_position("main/scroll").y, 0);
        first.children[0].props["value"] = Value::String("0\n1\n2\n3\n4\n5");
        step(-1);
        CHECK_EQ(ia.scroll_position("main/scroll").y, 0);
        CHECK_GT(ia.scroll_position("main/scroll/row0/edit0").y, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("dispatch_events: conversion, call, warnings")
    {
        Actions actions;
        std::vector<std::string> log_calls;
        actions["pick"] = make_action([&](int i) { log_calls.push_back("pick " + std::to_string(i)); });
        actions["volume"] = make_action([&](const std::string& n, float v) { log_calls.push_back(n + " " + std::to_string(int(v))); });
        actions["legacy"] = ActionSpec{.params = {}, .invoke = {}};

        const std::vector<QueuedEvent> events = {
            {"main/b", "click", "pick", {2}, "t.layout:3:5"},   {"main/s", "change", "volume", {"tempo", 7.0}, "t.layout:4:5"},
            {"main/b", "click", "pick", {"x"}, "t.layout:5:5"}, {"main/b", "click", "legacy", {}, "C:/ui/t.layout:6:5"},
            {"main/b", "click", "unknown", {}, "t.layout:7:5"},
        };
        RuntimeLog log;
        CHECK_EQ(dispatch_events(events, actions, log), 2);
        CHECK_EQ(log_calls, (std::vector<std::string>{"pick 2", "tempo 7"}));
        const auto d = log.take();
        REQUIRE_EQ(d.size(), 3);
        CHECK_EQ(d[0].to_string(), "t.layout:5:5: warning: action pick: argument 1: expected integer, given string; call ignored");
        CHECK_EQ(d[1].file, "C:/ui/t.layout");
        CHECK_EQ(d[1].line, 6);
        CHECK_EQ(d[2].message, "action unknown: not registered, call ignored");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("hover: the node under the pointer and those that contain it; clicks: the first one that consumes them")
    {
        // Row 0..100 x 0..40 with all the clicks: Button without handler (0, 0, 20, 20), Toggle (20, 0, 20, 20),
        // Label (40, 0, 20, 20), Label with a state block (60, 0, 20, 20).
        Widget root = make_widget("Row", "main", {0, 0, 100, 40});
        for (const char* event : {"click", "right-click", "double-click"}) {
            root.handlers.push_back(make_handler(event, "row"));
        }
        Widget lit = make_widget("Label", "main/label1", {60, 0, 20, 20});
        lit.states.push_back({ast::State::Hover, "color", Value::Null()});
        root.children = {make_widget("Button", "main/button0", {0, 0, 20, 20}), make_widget("Toggle", "main/toggle0", {20, 0, 20, 20}),
                         make_widget("Label", "main/label0", {40, 0, 20, 20}), std::move(lit)};
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto clicks = [&](float x) {
            out.clear();
            ia.update(root, at(x, 10, true), metrics(), out);
            ia.update(root, at(x, 10), metrics(), out);
            ia.update(root, at(x, 10, false, true), metrics(), out);
            ia.update(root, at(x, 10), metrics(), out);
            Input twice = at(x, 10);
            twice.double_click[Input::Left] = true;
            ia.update(root, twice, metrics(), out);
            return calls(out);
        };
        const auto chain = [&] { return std::vector<std::string>(ia.hovered_chain().begin(), ia.hovered_chain().end()); };
        using Paths = std::vector<std::string>;
        const std::vector<std::string> all = {"click row[]", "right-click row[]", "double-click row[]"};
        CHECK_EQ(clicks(90), all);
        CHECK_EQ(chain(), Paths{"main"});
        CHECK_EQ(clicks(50), all);
        CHECK_EQ(clicks(70), all);   // a state block does not consume the clicks
        CHECK_EQ(chain(), (Paths{"main", "main/label1"}));
        CHECK(clicks(10).empty());   // a Button and a control do
        CHECK_EQ(chain(), (Paths{"main", "main/button0"}));
        CHECK(clicks(30).empty());
        CHECK_EQ(chain(), (Paths{"main", "main/toggle0"}));

        // Handler of the right click only: the left one goes up. Handler of the click: the double click does not.
        root.children[2].handlers.push_back(make_handler("right-click", "label"));
        CHECK_EQ(clicks(50), (std::vector<std::string>{"click row[]", "right-click label[]", "double-click row[]"}));
        root.children[2].handlers = {make_handler("click", "label")};
        CHECK_EQ(clicks(50), (std::vector<std::string>{"click label[]", "right-click row[]"}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("clicks: a single handler runs in nested containers")
    {
        // Column with a click > Row > Column with a click > Row > Label, one inside the other.
        Widget label = make_widget("Label", "a/b/c/d/e", {40, 40, 10, 10});
        Widget d = make_widget("Row", "a/b/c/d", {30, 30, 40, 40});
        d.children.push_back(std::move(label));
        Widget c = make_widget("Column", "a/b/c", {20, 20, 60, 60});
        c.handlers.push_back(make_handler("click", "inner"));
        c.children.push_back(std::move(d));
        Widget b = make_widget("Row", "a/b", {10, 10, 80, 80});
        b.children.push_back(std::move(c));
        Widget a = make_widget("Column", "a", {0, 0, 100, 100});
        a.handlers.push_back(make_handler("click", "outer"));
        a.children.push_back(std::move(b));
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x) {
            out.clear();
            ia.update(a, at(x, 45, true), metrics(), out);
            ia.update(a, at(x, 45), metrics(), out);
            return calls(out);
        };
        CHECK_EQ(click(45), std::vector<std::string>{"click inner[]"});
        CHECK_EQ(click(25), std::vector<std::string>{"click inner[]"});
        CHECK_EQ(click(15), std::vector<std::string>{"click outer[]"});
        CHECK_EQ(click(5), std::vector<std::string>{"click outer[]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Stack: what is drawn in front hides, the rest lets the pointer through")
    {
        Widget root = make_widget("Stack", "main", {0, 0, 100, 100});
        Widget button = make_widget("Button", "main/button0", {0, 0, 100, 100});
        button.handlers.push_back(make_handler("click", "back"));
        Widget panel = make_widget("Column", "main/column1", {50, 0, 50, 100});
        panel.box.background = Color::rgb(0x202020);
        root.children = {std::move(button), make_widget("Column", "main/column0", {0, 0, 100, 100}), std::move(panel),
                         make_widget("Label", "main/label0", {0, 0, 20, 20})};
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x) {
            out.clear();
            ia.update(root, at(x, 10, true), metrics(), out);
            ia.update(root, at(x, 10), metrics(), out);
            return calls(out);
        };
        CHECK_EQ(click(10), std::vector<std::string>{"click back[]"});   // through the Label and the empty Column
        CHECK_EQ(ia.hovered(), "main/button0");
        CHECK(click(70).empty());   // opaque panel
        CHECK_EQ(ia.hovered(), "main/column1");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("disabled: the clicks go nowhere, the node stays hovered")
    {
        // Row 0..100 x 0..40 with all the clicks: disabled Button with a handler and a Label (0, 0, 20, 20),
        // disabled Toggle (20, 0, 20, 20), disabled Label (40, 0, 20, 20), enabled Label (60, 0, 20, 20).
        Widget root = make_widget("Row", "main", {0, 0, 100, 40});
        for (const char* event : {"click", "right-click", "double-click"}) {
            root.handlers.push_back(make_handler(event, "row"));
        }
        Widget button = make_widget("Button", "main/button0", {0, 0, 20, 20});
        button.handlers.push_back(make_handler("click", "button"));
        button.children.push_back(make_widget("Label", "main/button0/label0", {2, 2, 10, 10}));
        button.box.enabled = false;
        button.children[0].box.enabled = false;
        Widget toggle = make_widget("Toggle", "main/toggle0", {20, 0, 20, 20});
        toggle.handlers.push_back(make_handler("change", "mute", {nullptr}, {0}));
        toggle.box.enabled = false;
        Widget label = make_widget("Label", "main/label0", {40, 0, 20, 20});
        label.box.enabled = false;
        root.children = {std::move(button), std::move(toggle), std::move(label), make_widget("Label", "main/label1", {60, 0, 20, 20})};

        Interaction ia;
        std::vector<QueuedEvent> out;
        std::string pressed;
        const auto clicks = [&](float x) {
            out.clear();
            ia.update(root, at(x, 5, true), metrics(), out);
            pressed = ia.pressed();
            ia.update(root, at(x, 5), metrics(), out);
            ia.update(root, at(x, 5, false, true), metrics(), out);
            ia.update(root, at(x, 5), metrics(), out);
            Input twice = at(x, 5);
            twice.double_click[Input::Left] = true;
            ia.update(root, twice, metrics(), out);
            return calls(out);
        };
        const auto chain = [&] { return std::vector<std::string>(ia.hovered_chain().begin(), ia.hovered_chain().end()); };
        using Paths = std::vector<std::string>;
        CHECK(clicks(5).empty());   // neither the Button nor the Row
        CHECK(pressed.empty());
        CHECK_EQ(chain(), (Paths{"main", "main/button0", "main/button0/label0"}));
        CHECK(clicks(15).empty());
        CHECK_EQ(chain(), (Paths{"main", "main/button0"}));
        CHECK(clicks(30).empty());
        CHECK(clicks(50).empty());   // a disabled Label takes the pointer too
        CHECK_EQ(chain(), (Paths{"main", "main/label0"}));
        CHECK_EQ(clicks(70), (std::vector<std::string>{"click row[]", "right-click row[]", "double-click row[]"}));

        // In a Stack, a disabled node hides what is behind it.
        Widget stack = make_widget("Stack", "main", {0, 0, 100, 100});
        Widget back = make_widget("Button", "main/button0", {0, 0, 100, 100});
        back.handlers.push_back(make_handler("click", "back"));
        Widget front = make_widget("Column", "main/column0", {0, 0, 50, 100});
        front.box.enabled = false;
        stack.children = {std::move(back), std::move(front)};
        const auto click = [&](float x) {
            out.clear();
            ia.update(stack, at(x, 10, true), metrics(), out);
            ia.update(stack, at(x, 10), metrics(), out);
            return calls(out);
        };
        CHECK(click(10).empty());
        CHECK_EQ(click(70), std::vector<std::string>{"click back[]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("disabled TextEdit: focus, selection and copy, no modification")
    {
        Widget root = make_controls();
        root.children[1].box.enabled = false;
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(95, 50, true), metrics(), out);
        ia.update(root, at(95, 50), metrics(), out);
        CHECK_EQ(ia.focused(), "main/edit0");

        Input typed = at(95, 50);
        typed.text = "llo";
        ia.update(root, typed, metrics(), out);
        for (const auto k : {Input::KeyBackspace, Input::KeyDelete, Input::KeyCut, Input::KeyEnter}) {
            ia.update(root, key(k), metrics(), out);
        }
        Input paste = key(Input::KeyPaste);
        paste.clipboard = "x";
        ia.update(root, paste, metrics(), out);
        CHECK_EQ(ia.editor().text(), "hé");
        CHECK(out.empty());

        ia.update(root, key(Input::KeySelectAll), metrics(), out);
        ia.update(root, key(Input::KeyCopy), metrics(), out);
        REQUIRE(ia.copied());
        CHECK_EQ(*ia.copied(), "hé");
        ia.update(root, key(Input::KeyLeft), metrics(), out);
        CHECK_EQ(ia.editor().caret(), 0);
        CHECK(out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Dialog: hides the root from the clicks and the hover, and does not go up to its parent")
    {
        Widget root = make_tree();
        root.handlers.push_back(make_handler("click", "root"));
        Widget dialog = make_widget("Dialog", "main/button0/dialog0", {0, 0, 60, 60});
        dialog.box.visible = true;
        dialog.children.push_back(make_widget("Label", "main/button0/dialog0/label0", {0, 20, 60, 20}));
        Widget inside = make_widget("Button", "main/button0/dialog0/button0", {0, 40, 60, 20});
        inside.handlers.push_back(make_handler("click", "inside"));
        dialog.children.push_back(std::move(inside));
        root.children[0].floating.push_back(std::move(dialog));
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto click = [&](float x, float y) {
            out.clear();
            ia.update(root, at(x, y, true), metrics(), out);
            ia.update(root, at(x, y), metrics(), out);
            return calls(out);
        };
        CHECK_EQ(click(20, 50), std::vector<std::string>{"click inside[]"});
        CHECK_EQ(std::ranges::find(ia.hovered_chain(), "main/button0"), ia.hovered_chain().end());
        CHECK(click(20, 30).empty());   // Label of the Dialog, over the Toggle
        CHECK(click(20, 10).empty());   // empty part of the Dialog, over the Button that contains it
        CHECK_EQ(std::ranges::find(ia.hovered_chain(), "main/button0"), ia.hovered_chain().end());
        CHECK_EQ(click(80, 10), std::vector<std::string>{"click pick[2]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("pressed: while the release would be a click; no other node hovered")
    {
        Widget root = make_tree();
        root.children.push_back(make_widget("Row", "main/row0", {0, 60, 100, 20}));
        root.children.back().states.push_back({ast::State::Hover, "gap", Value::Null()});
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto step = [&](float y, bool down, float x = 20) {
            ia.update(root, at(x, y, down), metrics(), out);
            return std::string(ia.hovered()) + " " + ia.pressed();
        };
        CHECK_EQ(step(10, false), "main/button0 ");
        CHECK_EQ(step(10, true), "main/button0 main/button0");
        CHECK_EQ(step(30, true), "main ");   // over the Toggle: only what contains both
        CHECK_EQ(step(90, true), " ");
        CHECK_EQ(step(10, true), "main/button0 main/button0");
        CHECK_EQ(step(10, false), "main/button0 ");

        CHECK_EQ(step(90, true), " ");   // press on nothing, then over the button
        CHECK_EQ(step(10, true), " ");
        CHECK_EQ(step(10, false), "main/button0 ");

        CHECK_EQ(step(70, true), "main/row0 ");   // no click on this Row: hovered, not pressed
        CHECK_EQ(step(70, false), "main/row0 ");

        CHECK_EQ(step(30, true), "main/toggle0 main/toggle0");
        CHECK_EQ(step(30, false), "main/toggle0 ");
        CHECK_EQ(step(50, true), "main/slider0 main/slider0");
        CHECK_EQ(step(10, true, 300), "main/slider0 main/slider0");   // Slider: until the release
        CHECK_EQ(ia.hovered_chain().size(), 2);
        CHECK_EQ(step(10, false), "main/button0 ");

        // The Row consumes the click of what it contains: pressed, its Label only hovered.
        Widget label = make_widget("Label", "main/row0/label0", {0, 60, 50, 20});
        label.states.push_back({ast::State::Hover, "color", Value::Null()});
        root.children.back().children.push_back(std::move(label));
        root.children.back().handlers.push_back(make_handler("click", "row"));
        CHECK_EQ(step(70, true), "main/row0/label0 main/row0");
        CHECK_EQ(step(70, true, 80), "main/row0 main/row0");
        CHECK_EQ(step(70, false, 80), "main/row0 ");

        CHECK_EQ(step(10, true), "main/button0 main/button0");
        ia.cancel();
        CHECK(ia.hovered().empty());
        CHECK(ia.pressed().empty());
        ia.update(root, at(20, 10, true), metrics(), out);
        CHECK(ia.pressed().empty());   // still held down: not a new press
    }

    // ----------------------------------------------------------------------
    TEST_CASE("pressed: none under the open list of a Combo")
    {
        const Widget root = make_controls();
        Interaction ia;
        std::vector<QueuedEvent> out;
        ia.update(root, at(10, 10, true), metrics(), out);
        CHECK_EQ(ia.pressed(), "main/combo0");
        ia.update(root, at(10, 10), metrics(), out);
        ia.update(root, at(10, 50, true), metrics(), out);
        CHECK(ia.hovered().empty());
        CHECK(ia.pressed().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("tooltip: after the delay without moving, deepest node, at once from one to another, hidden by a press, the wheel, a key")
    {
        // Row 0..200 x 0..100: Label a (0, 0, 20, 20), Label b (40, 0, 20, 20), Button c (80, 0, 20, 20) with a Label, all
        // three with a tooltip; Label d (120, 0, 20, 20) without one.
        Widget root = make_widget("Row", "main", {0, 0, 200, 100});
        Widget a = make_widget("Label", "main/a", {0, 0, 20, 20});
        a.props["tooltip"] = Value::String("a");
        Widget b = make_widget("Label", "main/b", {40, 0, 20, 20});
        b.props["tooltip"] = Value::String("b");
        Widget c = make_widget("Button", "main/c", {80, 0, 20, 20});
        c.props["tooltip"] = Value::String("c");
        c.children.push_back(make_widget("Label", "main/c/label0", {82, 2, 10, 10}));
        root.children = {std::move(a), std::move(b), std::move(c), make_widget("Label", "main/d", {120, 0, 20, 20})};

        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto frame = [&](Input in, const double time) {
            in.time = time;
            ia.update(root, in, metrics(), out);
            return ia.tooltip() ? ia.tooltip()->path : std::string();
        };
        CHECK_EQ(frame(at(10, 10), 0), "");
        CHECK_EQ(frame(at(10, 10), 0.4), "");
        CHECK_EQ(frame(at(10, 10), 0.5), "main/a");
        CHECK_EQ(frame(at(12, 11), 0.6), "main/a");   // moves in the node: kept, at its place
        CHECK_EQ(ia.tooltip()->pointer.x, 10);
        CHECK_EQ(frame(at(50, 10), 0.7), "main/b");   // another node: at once
        CHECK_EQ(ia.tooltip()->pointer.x, 50);
        CHECK_EQ(frame(at(85, 5), 0.75), "main/c");   // the deepest node that has one
        CHECK_EQ(frame(at(130, 10), 0.8), "");        // a node without one
        CHECK_EQ(frame(at(10, 10), 1.0), "main/a");   // less than kTooltipSwitch after: at once

        // Moving resets the delay; the same node after the switching delay waits again.
        CHECK_EQ(frame(at(30, 10), 1.1), "");
        CHECK_EQ(frame(at(10, 10), 1.5), "");
        CHECK_EQ(frame(at(11, 10), 1.75), "");
        CHECK_EQ(frame(at(11, 10), 2.2), "");
        CHECK_EQ(frame(at(11, 10), 2.25), "main/a");

        // The wheel and a key hide it, then the delay starts again.
        Input wheel = at(11, 10);
        wheel.wheel = {0, 1};
        CHECK_EQ(frame(wheel, 2.4), "");
        CHECK_EQ(frame(at(11, 10), 2.8), "");
        CHECK_EQ(frame(at(11, 10), 2.9), "main/a");
        Input typed = at(11, 10);
        typed.key = true;
        CHECK_EQ(frame(typed, 3.0), "");
        CHECK_EQ(frame(at(11, 10), 3.5), "main/a");

        // A press hides it, and it only comes back once the pointer has left the node.
        CHECK_EQ(frame(at(11, 10, true), 3.6), "");
        CHECK_EQ(frame(at(11, 10), 3.7), "");
        CHECK_EQ(frame(at(11, 10), 5.0), "");
        CHECK_EQ(frame(at(30, 10), 5.1), "");
        CHECK_EQ(frame(at(11, 10), 5.2), "");
        CHECK_EQ(frame(at(11, 10), 5.7), "main/a");

        // Pointer out of the area, then cancel().
        Input away = at(11, 10);
        away.hovered = false;
        CHECK_EQ(frame(away, 5.8), "");
        CHECK_EQ(frame(at(11, 10), 6.3), "");
        CHECK_EQ(frame(at(11, 10), 6.8), "main/a");
        ia.cancel();
        CHECK_FALSE(ia.tooltip().has_value());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("tooltip: none while the list of a Combo is open, an empty text has none")
    {
        Widget root = make_controls();
        root.children[0].props["tooltip"] = Value::String("keys");
        root.children[1].props["tooltip"] = Value::String("");
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto frame = [&](Input in, const double time) {
            in.time = time;
            ia.update(root, in, metrics(), out);
            return ia.tooltip() ? ia.tooltip()->path : std::string();
        };
        CHECK_EQ(frame(at(10, 10), 0), "");
        CHECK_EQ(frame(at(10, 10), 0.5), "main/combo0");
        CHECK_EQ(frame(at(10, 10, true), 0.6), "");
        CHECK_EQ(frame(at(10, 10), 0.7), "");   // released: the list is open
        REQUIRE_EQ(ia.combo(), "main/combo0");
        CHECK_EQ(frame(at(10, 10), 2.0), "");
        CHECK_EQ(frame(at(10, 50), 3.0), "");
        CHECK_EQ(frame(at(10, 50), 4.0), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("tooltip: drawn in front, one line per line break, under the pointer or above it, in the root")
    {
        Widget root = make_widget("Row", "main", {0, 0, 200, 100});
        Widget label = make_widget("Label", "main/label0", {0, 0, 200, 100});
        label.props["tooltip"] = Value::String("Play\nSpace");
        root.children = {std::move(label)};

        const auto shown = [&](Interaction& ia, const float x, const float y) {
            std::vector<QueuedEvent> out;
            for (const double time : {0.0, 1.0}) {
                Input in = at(x, y);
                in.time = time;
                ia.update(root, in, metrics(), out);
            }
            REQUIRE(ia.tooltip().has_value());
            return draw(root, &ia);
        };
        Interaction top;
        const Drawing d = shown(top, 10, 10);
        REQUIRE_EQ(d.texts.size(), 2);
        CHECK_EQ(d.texts[0].second, "Play");
        CHECK_EQ(d.texts[1].second, "Space");
        CHECK_GT(d.texts[1].first.y, d.texts[0].first.y);
        REQUIRE_FALSE(d.fills.empty());
        const Rect r = d.fills.back().first;   // background of the tooltip
        CHECK_EQ(r.x, doctest::Approx(10));
        CHECK_EQ(r.y, doctest::Approx(10 + kTooltipOffset));
        CHECK_EQ(d.texts[0].first.x, doctest::Approx(18));   // padding 4px 8px

        Interaction corner;
        const Rect c = shown(corner, 190, 90).fills.back().first;
        CHECK_EQ(c.x + c.w, doctest::Approx(200));   // moved to the left
        CHECK_EQ(c.y + c.h, doctest::Approx(90));    // above the pointer
        CHECK_EQ(c.w, doctest::Approx(r.w));

        // Static output: none.
        CHECK(draw(root, nullptr).texts.empty());
    }

    // ----------------------------------------------------------------------
    // Context menu: Label "target" (y 0 to 20) with `on right-click` and a ContextMenu (MenuItem "Open", Menu "More"
    // with one MenuItem), then a Button.
    // ----------------------------------------------------------------------
    struct MenuFixture
    {
        test::Host host = test::make_host();
        test::Loaded loaded = test::load(R"(
Column #main {
    Label {
        text: "target";
        height: 20px;
        on right-click: select(7);
        ContextMenu {
            MenuItem { text: "Open"; on click: play(); }
            Menu { text: "More"; MenuItem { text: "A"; on click: pick("a"); } }
        }
    }
    Button { text: "button"; height: 20px; on click: select(1); }
}
)",
                                         host);
        RuntimeLog log;
        Widget root;
        FontMetrics metrics{host.assets.fonts};
        Interaction ia;
        std::vector<QueuedEvent> out;

        MenuFixture()
        {
            REQUIRE_MESSAGE(loaded.ok, loaded.errors());
            root = test::laid_out(loaded, host, "main", {0, 0, 400, 300}, log);
        }

        void frame(const Input& input) { ia.update(root, input, metrics, out); }

        // Right click at (10, 10), then the frame that opens the menu; its right-click event dropped.
        void open()
        {
            frame(at(10, 10, false, true));
            frame(at(10, 10));
            frame(at(10, 10));
            REQUIRE(ia.menu());
            out.clear();
        }

        // Center of the row `row` of the open menu `panel`.
        [[nodiscard]] Vec2 row(std::size_t panel, std::size_t row) const
        {
            const Rect& r = ia.menu()->layout.panels.at(panel).rows.at(row).rect;
            return {r.x + r.w / 2, r.y + r.h / 2};
        }

        void click(Vec2 p)
        {
            frame(at(p.x, p.y));
            frame(at(p.x, p.y, true));
            frame(at(p.x, p.y));
        }

        void escape()
        {
            Input in = at(390, 290);
            in.escape = true;
            in.pressed[Input::KeyEscape] = true;
            frame(in);
        }
    };

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu: right-click emitted, menu opened at the next frame, item chosen by a left click")
    {
        MenuFixture f;
        f.frame(at(10, 10, false, true));
        f.frame(at(10, 10));
        CHECK_EQ(calls(f.out), std::vector<std::string>{"right-click select[7.0]"});
        CHECK_FALSE(f.ia.menu());
        f.out.clear();
        f.frame(at(10, 10));
        REQUIRE(f.ia.menu());
        CHECK_EQ(f.ia.menu()->anchor.x, doctest::Approx(10));
        CHECK_EQ(f.ia.menu()->anchor.y, doctest::Approx(10));
        CHECK_EQ(f.ia.menu()->anchor.w, 0);
        CHECK(f.ia.captures_keyboard());

        // Row under the pointer highlighted; no hovered node, no state.
        const Vec2 open = f.row(0, 0);
        f.frame(at(open.x, open.y));
        CHECK_EQ(f.ia.menu()->highlighted, f.ia.menu()->layout.panels[0].rows[0].node->path);
        CHECK(f.ia.hovered_chain().empty());

        // The right button does not choose.
        f.frame(at(open.x, open.y, false, true));
        f.frame(at(open.x, open.y));
        CHECK(f.ia.menu());
        CHECK(f.out.empty());

        f.click(open);
        CHECK_EQ(calls(f.out), std::vector<std::string>{"click play[]"});
        CHECK_FALSE(f.ia.menu());
        CHECK_FALSE(f.ia.captures_keyboard());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu: the row of a Menu opens its submenu, an item of the submenu is chosen")
    {
        MenuFixture f;
        f.open();
        const Vec2 more = f.row(0, 1);
        f.frame(at(more.x, more.y));
        REQUIRE_EQ(f.ia.menu()->open.size(), 1);
        REQUIRE_EQ(f.ia.menu()->layout.panels.size(), 2);

        // A click on the Menu itself changes nothing.
        f.click(more);
        CHECK(f.ia.menu());
        CHECK(f.out.empty());

        // In the submenu, its Menu stays open; back on the other row, it closes.
        const Vec2 a = f.row(1, 0);
        f.frame(at(a.x, a.y));
        CHECK_EQ(f.ia.menu()->open.size(), 1);
        const Vec2 open = f.row(0, 0);
        f.frame(at(open.x, open.y));
        CHECK(f.ia.menu()->open.empty());

        f.frame(at(more.x, more.y));
        f.click(f.row(1, 0));
        CHECK_EQ(calls(f.out), std::vector<std::string>{R"(click pick["a"])"});
        CHECK_FALSE(f.ia.menu());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu: a disabled MenuItem or Menu is shown without effect; a disabled node opens no menu")
    {
        test::Host host = test::make_host();
        const test::Loaded loaded = test::load(R"(
Column #main {
    Label {
        text: "target";
        height: 20px;
        ContextMenu {
            MenuItem { text: "Open"; enabled: false; on click: play(); }
            Menu { text: "More"; enabled: false; MenuItem { text: "A"; on click: pick("a"); } }
            MenuItem { text: "Close"; on click: select(1); }
        }
    }
    Label {
        text: "off";
        height: 20px;
        enabled: false;
        ContextMenu { MenuItem { text: "Never"; on click: play(); } }
    }
}
)",
                                               host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        const Widget root = test::laid_out(loaded, host, "main", {0, 0, 400, 300}, log);
        const FontMetrics metrics{host.assets.fonts};
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto frame = [&](const Input& input) { ia.update(root, input, metrics, out); };
        const auto row = [&](std::size_t i) {
            const Rect& r = ia.menu()->layout.panels.at(0).rows.at(i).rect;
            return Vec2{r.x + r.w / 2, r.y + r.h / 2};
        };
        const auto click = [&](Vec2 p) {
            frame(at(p.x, p.y));
            frame(at(p.x, p.y, true));
            frame(at(p.x, p.y));
        };

        // Right click on the disabled node: no menu.
        frame(at(10, 30, false, true));
        frame(at(10, 30));
        frame(at(10, 30));
        CHECK_FALSE(ia.menu());

        frame(at(10, 10, false, true));
        frame(at(10, 10));
        frame(at(10, 10));
        REQUIRE(ia.menu());
        REQUIRE_EQ(ia.menu()->layout.panels.at(0).rows.size(), 3);

        // Neither highlighted nor chosen; the disabled Menu opens nothing.
        const Vec2 open = row(0);
        frame(at(open.x, open.y));
        CHECK(ia.menu()->highlighted.empty());
        click(open);
        CHECK(ia.menu());
        const Vec2 more = row(1);
        frame(at(more.x, more.y));
        CHECK(ia.menu()->open.empty());
        CHECK(ia.menu()->highlighted.empty());
        CHECK(out.empty());

        click(row(2));
        CHECK_EQ(calls(out), std::vector<std::string>{"click select[1.0]"});
        CHECK_FALSE(ia.menu());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu: Escape closes the deepest menu")
    {
        MenuFixture f;
        f.open();
        const Vec2 more = f.row(0, 1);
        f.frame(at(more.x, more.y));
        REQUIRE_EQ(f.ia.menu()->open.size(), 1);
        f.escape();
        REQUIRE(f.ia.menu());
        CHECK(f.ia.menu()->open.empty());
        f.escape();
        CHECK_FALSE(f.ia.menu());
        CHECK(f.out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu: a press outside closes the menus and goes no further, a right click opens nothing")
    {
        MenuFixture f;
        f.open();
        const Rect& button = f.root.children.at(1).rect;
        const Vec2 b{button.right() - 5, button.y + button.h / 2};
        REQUIRE_FALSE(f.ia.menu()->layout.at(b));
        f.click(b);
        CHECK_FALSE(f.ia.menu());
        CHECK(f.out.empty());
        f.click(b);
        CHECK_EQ(calls(f.out), std::vector<std::string>{"click select[1.0]"});

        // Right click on the label, outside the menu: closed, no right-click, no new menu.
        f.out.clear();
        f.open();
        REQUIRE_FALSE(f.ia.menu()->layout.at({390, 5}));
        f.frame(at(390, 5, false, true));
        CHECK_FALSE(f.ia.menu());
        f.frame(at(390, 5));
        f.frame(at(390, 5));
        CHECK_FALSE(f.ia.menu());
        CHECK(f.out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu: closed by a new size of the root and by cancel()")
    {
        MenuFixture f;
        f.open();
        const Widget smaller = test::laid_out(f.loaded, f.host, "main", {0, 0, 300, 300}, f.log);
        f.ia.update(smaller, at(10, 10), f.metrics, f.out);
        CHECK_FALSE(f.ia.menu());

        f.open();
        f.ia.cancel();
        CHECK_FALSE(f.ia.menu());
        f.frame(at(10, 10));
        CHECK_FALSE(f.ia.menu());
        CHECK(f.out.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu open-on click: the click of its parent, then the menu under it; change at each step")
    {
        test::Host host = test::make_host();
        const test::Loaded loaded = test::load(R"(
Column #main {
    Button {
        text: "more";
        width: 60px;
        height: 20px;
        on click: select(1);
        ContextMenu {
            open-on: click;
            on change: mute($value);
            MenuItem { text: "Open"; on click: play(); }
        }
    }
    Label {
        text: "row";
        height: 20px;
        on click: select(2);
        ContextMenu { MenuItem { text: "Row"; on click: pick("row"); } }
    }
}
)",
                                               host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        const Widget root = test::laid_out(loaded, host, "main", {0, 0, 400, 300}, log);
        const FontMetrics metrics{host.assets.fonts};
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto frame = [&](const Input& input) { ia.update(root, input, metrics, out); };
        const auto click = [&](Vec2 p) {
            frame(at(p.x, p.y));
            frame(at(p.x, p.y, true));
            frame(at(p.x, p.y));
        };

        // The right click on the Button opens nothing.
        frame(at(10, 10, false, true));
        frame(at(10, 10));
        frame(at(10, 10));
        CHECK_FALSE(ia.menu());

        // The left click: its `click`, then the menu at the next frame, under the Button, and `change` (true).
        click({10, 10});
        CHECK_EQ(calls(out), std::vector<std::string>{"click select[1.0]"});
        CHECK_FALSE(ia.menu());
        out.clear();
        frame(at(10, 10));
        REQUIRE(ia.menu());
        CHECK_EQ(calls(out), std::vector<std::string>{"change mute[true]"});
        const Rect& button = root.children.at(0).rect;
        CHECK_EQ(ia.menu()->anchor.w, doctest::Approx(button.w));
        const MenuPanel& panel = ia.menu()->layout.panels.at(0);
        CHECK_EQ(panel.rect.x, doctest::Approx(button.x));
        CHECK_EQ(panel.rect.y, doctest::Approx(button.bottom()));

        // An item chosen: its `click`, then `change` (false), and the menu closes.
        out.clear();
        const Rect& row = panel.rows.at(0).rect;
        click({row.x + row.w / 2, row.y + row.h / 2});
        CHECK_EQ(calls(out), (std::vector<std::string>{"click play[]", "change mute[false]"}));
        CHECK_FALSE(ia.menu());

        // Escape and a press outside: `change` (false) too.
        out.clear();
        click({10, 10});
        frame(at(10, 10));
        REQUIRE(ia.menu());
        out.clear();
        Input escape = at(390, 290);
        escape.escape = true;
        escape.pressed[Input::KeyEscape] = true;
        frame(escape);
        CHECK_FALSE(ia.menu());
        CHECK_EQ(calls(out), std::vector<std::string>{"change mute[false]"});

        // A right-click menu does not take the left click: the Label keeps it.
        out.clear();
        click({10, 30});
        frame(at(10, 30));
        CHECK_FALSE(ia.menu());
        CHECK_EQ(calls(out), std::vector<std::string>{"click select[2.0]"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("ContextMenu with open: the clicks ask with change, the host opens and closes it")
    {
        // Same tree, `open` false or true: the ContextMenu of the Button opens on the left click, that of the Label on
        // the right click.
        test::Host host = test::make_host();
        const auto tree = [&](const std::string& open) {
            const std::string source = R"(
Column #main {
    Button {
        text: "more";
        width: 60px;
        height: 20px;
        ContextMenu {
            open-on: click;
            open: )" + open + R"(;
            on change: mute($value);
            MenuItem { text: "Open"; on click: play(); }
        }
    }
    Label {
        text: "row";
        height: 20px;
        ContextMenu {
            open: false;
            on change: mute($value);
            MenuItem { text: "Row"; on click: pick("row"); }
        }
    }
}
)";
            const test::Loaded loaded = test::load(source, host);
            REQUIRE_MESSAGE(loaded.ok, loaded.errors());
            RuntimeLog log;
            return test::laid_out(loaded, host, "main", {0, 0, 400, 300}, log);
        };
        const Widget closed = tree("false");
        const Widget opened = tree("true");
        const FontMetrics metrics{host.assets.fonts};
        Interaction ia;
        std::vector<QueuedEvent> out;
        const auto frame = [&](const Widget& root, const Input& input) { ia.update(root, input, metrics, out); };
        const auto click = [&](const Widget& root, Vec2 p) {
            frame(root, at(p.x, p.y));
            frame(root, at(p.x, p.y, true));
            frame(root, at(p.x, p.y));
        };

        // The click asks with `change` (true), and opens nothing while `open` is false.
        click(closed, {10, 10});
        CHECK_EQ(calls(out), std::vector<std::string>{"change mute[true]"});
        frame(closed, at(10, 10));
        CHECK_FALSE(ia.menu());

        // `open` true: opened under the Button.
        out.clear();
        frame(opened, at(10, 10));
        REQUIRE(ia.menu());
        CHECK(ia.menu()->host);
        CHECK_EQ(ia.menu()->layout.panels.at(0).rect.y, doctest::Approx(opened.children.at(0).rect.bottom()));
        CHECK(out.empty());

        // An item chosen: `click`, `change` (false), but the menu stays until `open` changes.
        const Rect row = ia.menu()->layout.panels.at(0).rows.at(0).rect;
        click(opened, {row.x + row.w / 2, row.y + row.h / 2});
        CHECK_EQ(calls(out), (std::vector<std::string>{"click play[]", "change mute[false]"}));
        CHECK(ia.menu());
        out.clear();
        frame(closed, at(10, 10));
        CHECK_FALSE(ia.menu());
        CHECK(out.empty());

        // The right click on the Label asks for its menu the same way.
        frame(closed, at(30, 30, false, true));
        frame(closed, at(30, 30));
        CHECK_EQ(calls(out), std::vector<std::string>{"change mute[true]"});
        CHECK_FALSE(ia.menu());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_pos: file, line and column, the file name may contain ':'")
    {
        const ast::Pos full = parse_pos("dir/a:b.layout:3:5");
        CHECK_EQ(full.file, "dir/a:b.layout");
        CHECK_EQ(full.line, 3);
        CHECK_EQ(full.column, 5);

        // Without two numbers at the end: the whole text as the file.
        const ast::Pos file_only = parse_pos("a.layout:x:5");
        CHECK_EQ(file_only.file, "a.layout:x:5");
        CHECK_EQ(file_only.line, 0);
        CHECK_EQ(parse_pos("a.layout").file, "a.layout");
        CHECK_EQ(parse_pos("").line, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("is_inside: the node itself or a descendant, not a sibling with the same prefix")
    {
        CHECK(is_inside("main/dialog0", "main/dialog0"));
        CHECK(is_inside("main/dialog0/row0", "main/dialog0"));
        CHECK_FALSE(is_inside("main/dialog01", "main/dialog0"));
        CHECK_FALSE(is_inside("main", "main/dialog0"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("declared_size: basis first, then width or height, px without the scale")
    {
        Widget widget = make_widget("Row", "main/row0", {0, 0, 100, 20});
        widget.box.k = 2;
        widget.box.width = {
            .kind = Length::Kind::Px,
            .value = 200,
        };
        widget.box.height = {
            .kind = Length::Kind::Percent,
            .value = 50,
        };
        CHECK_EQ(declared_size(widget, Axis::X).value, doctest::Approx(100));
        CHECK_EQ(declared_size(widget, Axis::Y).kind, Length::Kind::Percent);
        CHECK_EQ(declared_size(widget, Axis::Y).value, doctest::Approx(50));

        // A basis replaces the size on both axes.
        widget.box.basis = {
            .kind = Length::Kind::Px,
            .value = 60,
        };
        CHECK_EQ(declared_size(widget, Axis::Y).value, doctest::Approx(30));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("written_place: changes with anchor, x or y")
    {
        Widget dialog = make_widget("Dialog", "main/dialog0", {0, 0, 100, 50});
        dialog.props["x"] = Value::Number(10);
        const std::string before = written_place(dialog);
        CHECK_EQ(written_place(dialog), before);
        dialog.props["x"] = Value::Number(20);
        CHECK_NE(written_place(dialog), before);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("event_arguments and freeze_handlers: $value replaced, computations done")
    {
        WidgetHandler handler = make_handler("change", "volume", {"tempo", nullptr, nullptr}, {1});
        handler.computed_args = {2};
        handler.computed = {[](const nlohmann::json& value) { return value.is_number() ? value.get<int>() * 2 : -1; }};
        const auto arguments = event_arguments(handler, 7);
        REQUIRE_EQ(arguments.size(), 3);
        CHECK_EQ(arguments[0], "tempo");
        CHECK_EQ(arguments[1], 7);
        CHECK_EQ(arguments[2], 14);

        // Frozen: `$value` null, computed once, nothing left to evaluate.
        Widget widget = make_widget("MenuItem", "menu/item0", {});
        widget.handlers.push_back(handler);
        freeze_handlers(widget);
        const WidgetHandler& frozen = widget.handlers.front();
        CHECK(frozen.args[1].is_null());
        CHECK_EQ(frozen.args[2], -1);
        CHECK(frozen.value_args.empty());
        CHECK(frozen.computed.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("chain_to: a Tab is left out when the node is in its page")
    {
        Widget root = make_widget("Tabs", "main", {0, 0, 100, 100});
        Widget tab = make_widget("Tab", "main/tab0", {0, 0, 40, 20});
        tab.children.push_back(make_widget("Label", "main/tab0/label0", {0, 20, 100, 80}));
        root.children.push_back(std::move(tab));
        link_parents(root);

        std::vector<const Widget*> page;
        REQUIRE(chain_to(root, "main/tab0/label0", page));
        REQUIRE_EQ(page.size(), 2);
        CHECK_EQ(page.front()->path, "main");
        CHECK_EQ(page.back()->path, "main/tab0/label0");

        std::vector<const Widget*> place;
        REQUIRE(chain_to(root, "main/tab0", place));
        REQUIRE_EQ(place.size(), 2);
        CHECK_EQ(place.back()->path, "main/tab0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("chain_to: a TreeItem is left out when the node is in one of its sub-items, not in its row")
    {
        Widget root = make_widget("Tree", "main", {0, 0, 100, 100});
        Widget item = make_widget("TreeItem", "main/a", {0, 0, 100, 20});
        item.children.push_back(make_widget("Toggle", "main/a/toggle0", {60, 0, 20, 20}));
        Widget sub_item = make_widget("TreeItem", "main/a/a1", {0, 20, 100, 20});
        sub_item.children.push_back(make_widget("Toggle", "main/a/a1/toggle0", {60, 20, 20, 20}));
        item.children.push_back(std::move(sub_item));
        root.children.push_back(std::move(item));
        link_parents(root);

        // In the row of the item: through it.
        std::vector<const Widget*> row;
        REQUIRE(chain_to(root, "main/a/toggle0", row));
        REQUIRE_EQ(row.size(), 3);
        CHECK_EQ(row[1]->path, "main/a");

        // In a sub-item: the item is left out, the sub-item kept for the nodes of its row.
        std::vector<const Widget*> sub;
        REQUIRE(chain_to(root, "main/a/a1/toggle0", sub));
        REQUIRE_EQ(sub.size(), 3);
        CHECK_EQ(sub[0]->path, "main");
        CHECK_EQ(sub[1]->path, "main/a/a1");
        CHECK_EQ(sub[2]->path, "main/a/a1/toggle0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("chain_to and click_consumer: from the root to the node, deepest consumer")
    {
        Widget root = make_tree();
        link_parents(root);
        std::vector<const Widget*> chain;
        REQUIRE(chain_to(root, "main/button0/label0", chain));
        REQUIRE_EQ(chain.size(), 3);
        CHECK_EQ(chain.front()->path, "main");
        CHECK_EQ(chain.back()->path, "main/button0/label0");

        // The Button consumes both clicks for its Label.
        REQUIRE_NE(click_consumer(chain, Input::Left), nullptr);
        CHECK_EQ(click_consumer(chain, Input::Left)->path, "main/button0");
        CHECK_EQ(click_consumer(chain, Input::Right)->path, "main/button0");

        // A missing node leaves the chain unchanged.
        std::vector<const Widget*> missing;
        CHECK_FALSE(chain_to(root, "main/none", missing));
        CHECK(missing.empty());

        // Disabled: the click goes nowhere.
        root.children[0].box.enabled = false;
        CHECK_EQ(click_consumer(chain, Input::Left), nullptr);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("node_at: deepest node, inert or not, clipped by a Scroll, in the topmost Overlay")
    {
        Widget tree = make_tree();
        const Interaction interaction;
        CHECK_EQ(interaction.node_at(tree, {15, 8}), "main/button0/label0");
        CHECK_EQ(interaction.node_at(tree, {15, 90}), "main");
        CHECK(interaction.node_at(tree, {200, 90}).empty());

        // A row scrolled out of the view of its Scroll is not there.
        Widget scroll = make_widget("Scroll", "main/scroll0", {0, 60, 100, 20});
        scroll.scroll = ScrollLayout{.view = {0, 60, 100, 20}};
        scroll.children.push_back(make_widget("Label", "main/scroll0/label0", {0, 60, 100, 40}));
        tree.children.push_back(std::move(scroll));
        CHECK_EQ(interaction.node_at(tree, {15, 70}), "main/scroll0/label0");
        CHECK_EQ(interaction.node_at(tree, {15, 90}), "main");

        // An open Overlay hides the tree.
        tree.floating.push_back(make_widget("Overlay", "main/overlay0", {0, 0, 100, 100}));
        CHECK_EQ(interaction.node_at(tree, {15, 8}), "main/overlay0");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("is_pointer_target: clickable, visible or disabled")
    {
        Widget root = make_widget("Column", "main", {0, 0, 100, 100});
        root.children.push_back(make_widget("Column", "main/column0", {0, 0, 100, 100}));
        link_parents(root);
        Widget& column = root.children[0];
        CHECK_FALSE(is_pointer_target(column));
        column.box.background = Colors::Red;
        CHECK(is_pointer_target(column));
        column.box.background = Colors::Transparent;
        column.box.enabled = false;
        CHECK(is_pointer_target(column));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("printable_text: control characters and DEL removed")
    {
        CHECK_EQ(printable_text("a\tb\x7F c\n"), "ab c");
        CHECK_EQ(printable_text("\xC3\xA9t\xC3\xA9"), "\xC3\xA9t\xC3\xA9");
    }
}
