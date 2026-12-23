// Editor (editor.hpp): selection by a click, edit of a property, question on closing, in a Dear ImGui context without a
// window.
#include "editor_files.hpp"
#include "editor_gui.hpp"

#include <data_panel.hpp>
#include <editor.hpp>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;
using editor::test::Files;
using editor::test::Gui;
using editor::test::kDisplayHeight;
using editor::test::options_of;

// --------------------------------------------------------------------------
TEST_CASE("Editor: a click selects a node without acting on the layout, unless it interacts")
{
    Files files("sle-test-editor");
    const fs::path layout =
        files.write("main.layout", "Column #main {\n    Toggle #mute { value: false; text: \"Mute\"; on change: clicked($value); }\n"
                                   "    TextEdit #name { value: \"abc\"; }\n}\n");
    auto options = options_of(layout);
    int calls = 0;
    demo::Host host(options, demo::load_fonts(options, {}));
    host.engine().on("clicked", [&calls](bool) { ++calls; });

    Gui gui;
    editor::Editor editor(host, options);
    gui.step(editor);
    gui.step(editor);
    const auto& nodes = editor.document().nodes();
    REQUIRE(nodes.find("main/mute").has_value());
    CHECK_EQ(editor.document().selected(), nullptr);

    // Inspection: selection, no action, no text edited.
    gui.click(editor, nodes.all()[*nodes.find("main/mute")].box.rect);
    REQUIRE_NE(editor.document().selected(), nullptr);
    CHECK_EQ(editor.document().selected()->box.path, "main/mute");
    CHECK_EQ(calls, 0);
    gui.click(editor, nodes.all()[*nodes.find("main/name")].box.rect);
    CHECK_EQ(editor.document().selected()->box.path, "main/name");
    CHECK_FALSE(host.engine().captures_keyboard());

    // Interaction: action called, selection unchanged.
    editor.inspect(false);
    gui.click(editor, nodes.all()[*nodes.find("main/mute")].box.rect);
    CHECK_EQ(calls, 1);
    CHECK_EQ(editor.document().selected()->box.path, "main/name");
}

// --------------------------------------------------------------------------
TEST_CASE("Editor: opened on an incorrect file, then corrected")
{
    Files files("sle-test-editor");
    const fs::path layout = files.write("main.layout", "Column #main {\n");
    const auto options = options_of(layout);
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    gui.step(editor);
    CHECK_FALSE(editor.document().drawable());
    CHECK(editor.document().nodes().all().empty());

    files.write("main.layout", "Column #main {}\n");
    CHECK(editor.document().reload_if_changed());
    gui.step(editor);
    CHECK(editor.document().drawable());
    CHECK_EQ(editor.document().nodes().all().size(), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("PropertyPanel: value typed, written when the field is left, rejected then corrected")
{
    Files files("sle-test-editor");
    const fs::path layout = files.write("main.layout", "Column #main { Label #name { text: \"abc\"; } }\n");
    const auto options = options_of(layout);
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    gui.click(editor, document.nodes().all()[*document.nodes().find("main/name")].box.rect);
    REQUIRE_NE(document.selected(), nullptr);

    // The panel alone in a window at a known place: click on the filter, then Tab to the first value.
    ImGuiIO& io = ImGui::GetIO();
    editor::PropertyPanel panel;
    float filter_line = 0;   // below the lists of the styles, of the block and of the states
    const auto step = [&] {
        gui.step([&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            filter_line = ImGui::GetCursorScreenPos().y + 3 * ImGui::GetFrameHeightWithSpacing() + ImGui::GetFrameHeight() / 2;
            panel.draw(document);
            ImGui::End();
        });
    };
    const auto press = [&](const ImGuiKey key) {
        io.AddKeyEvent(key, true);
        step();
        io.AddKeyEvent(key, false);
        step();
    };
    const auto type = [&](const char* text) {
        io.AddMousePosEvent(60, filter_line);
        step();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        step();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        step();
        press(ImGuiKey_Tab);
        step();
        io.AddInputCharactersUTF8(text);
        step();
    };
    step();
    type("\"xyz\"");
    CHECK_FALSE(document.unsaved());   // not yet
    press(ImGuiKey_Enter);
    CHECK_EQ(document.sources()[0].text(), "Column #main { Label #name { text: \"xyz\"; } }\n");

    // Rejected: the file is unchanged.
    type("\"xyz");
    press(ImGuiKey_Enter);
    CHECK_EQ(document.sources()[0].text(), "Column #main { Label #name { text: \"xyz\"; } }\n");
    CHECK_FALSE(document.outdated());

    // Not left yet: written by commit().
    type("\"last\"");
    panel.commit(document);
    CHECK_EQ(document.sources()[0].text(), "Column #main { Label #name { text: \"last\"; } }\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Editor: shortcuts of undo and save, closed at once only if nothing is to be saved")
{
    Files files("sle-test-editor");
    const fs::path layout = files.write("main.layout", "Column #main {}\n");
    const auto options = options_of(layout);
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    CHECK(editor.can_close());

    const auto shortcut = [&](const ImGuiKey key) { gui.shortcut(editor, key); };
    document.select("main");
    REQUIRE_EQ(document.set_property("gap", "4px"), "");
    shortcut(ImGuiKey_Z);
    CHECK_FALSE(document.unsaved());
    shortcut(ImGuiKey_Y);
    CHECK(document.unsaved());

    shortcut(ImGuiKey_S);
    CHECK_FALSE(document.unsaved());
    CHECK_EQ(files.read("main.layout"), "Column #main { gap: 4px; }\n");
    CHECK(editor.can_close());
    CHECK_FALSE(editor.closed());

    // The question is asked: the window stays open until its answer.
    REQUIRE_EQ(document.set_property("gap", "8px"), "");
    CHECK_FALSE(editor.can_close());
    gui.step(editor);
    CHECK_FALSE(editor.closed());
}

// --------------------------------------------------------------------------
TEST_CASE("Editor: a number dragged over several frames is undone at once")
{
    Files files("sle-test-editor");
    const std::string text = "Column #main { gap: 10px; }\n";
    const auto options = options_of(files.write("main.layout", text));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    document.select("main");
    gui.step(editor);

    // Drag from each height of the panel below its lists, up to the one of the handle of `gap`.
    ImGuiIO& io = ImGui::GetIO();
    const auto drag = [&](const float y, const float distance) {
        constexpr float kHandleX = 142;
        constexpr int kSteps = 10;
        io.AddMousePosEvent(kHandleX, y);
        gui.step(editor);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        gui.step(editor);
        for (int index = 1; index <= kSteps; ++index) {
            io.AddMousePosEvent(kHandleX + distance * static_cast<float>(index) / kSteps, y);
            gui.step(editor);
        }
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        gui.step(editor);
        gui.step(editor);
    };
    float handle_y = kDisplayHeight * 0.58f;
    while (!document.unsaved() && handle_y < kDisplayHeight) {
        handle_y += 8;
        drag(handle_y, 40);
    }
    REQUIRE(document.unsaved());
    CHECK_NE(document.sources()[0].text(), text);
    document.undo();
    CHECK_EQ(document.sources()[0].text(), text);
    CHECK_FALSE(document.history().can_undo());

    // To the left: down to zero.
    gui.step(editor);
    drag(handle_y, -120);
    CHECK_EQ(document.sources()[0].text(), "Column #main { gap: 0px; }\n");
    document.undo();
    CHECK_EQ(document.sources()[0].text(), text);
}

// --------------------------------------------------------------------------
TEST_CASE("Editor: structure changed by the keys and by a drag in the tree")
{
    Files files("sle-test-editor");
    const std::string text = "Column #main {\n    Icon {}\n    Row #bar {}\n}\n";
    const auto options = options_of(files.write("main.layout", text));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    ImGuiIO& io = ImGui::GetIO();
    const auto press = [&](const ImGuiKey modifier, const ImGuiKey key) {
        io.AddKeyEvent(modifier, true);
        io.AddKeyEvent(key, true);
        gui.step(editor);
        io.AddKeyEvent(key, false);
        io.AddKeyEvent(modifier, false);
        for (int count = 0; count < 3; ++count) {
            gui.step(editor);
        }
    };
    const auto selected = [&] { return document.selected() ? document.selected()->box.path : std::string(); };
    gui.step(editor);
    document.select("main/icon0");
    gui.step(editor);   // the keys are routed from the next frame on

    press(ImGuiMod_Alt, ImGuiKey_DownArrow);
    CHECK_EQ(document.sources()[0].text(), "Column #main {\n    Row #bar {}\n    Icon {}\n}\n");
    press(ImGuiMod_Ctrl, ImGuiKey_X);
    CHECK_EQ(document.sources()[0].text(), "Column #main {\n    Row #bar {}\n}\n");
    CHECK_EQ(selected(), "main");
    document.select("main/bar");
    press(ImGuiMod_Ctrl, ImGuiKey_V);
    CHECK_EQ(document.sources()[0].text(), "Column #main {\n    Row #bar {\n        Icon {}\n    }\n}\n");
    CHECK_EQ(selected(), "main/bar/icon0");
    press(ImGuiMod_Ctrl, ImGuiKey_D);
    CHECK_EQ(selected(), "main/bar/icon1");
    press(ImGuiMod_Shift, ImGuiKey_Delete);   // not the key alone
    CHECK_EQ(selected(), "main/bar/icon1");
    for (int count = 0; count < 4; ++count) {
        press(ImGuiMod_Ctrl, ImGuiKey_Z);
    }
    CHECK_EQ(document.sources()[0].text(), text);

    // Icon, on the second line of the tree, dropped in the middle of the third one: found from the top of the panel.
    const auto drop = [&](const float from, const float to) {
        constexpr float kTreeX = 100;
        io.AddMousePosEvent(kTreeX, from);
        gui.step(editor);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        gui.step(editor);
        for (int count = 0; count < 3; ++count) {
            io.AddMousePosEvent(kTreeX, to);
            gui.step(editor);
        }
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        for (int count = 0; count < 4; ++count) {
            gui.step(editor);
        }
    };
    const auto line_of = [&](const std::string& path) {
        for (float y = 30; y < 200; y += 2) {
            io.AddMousePosEvent(100, y);
            gui.step(editor);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            gui.step(editor);
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            gui.step(editor);
            gui.step(editor);
            if (selected() == path) {
                return y;
            }
        }
        FAIL("not in the tree: ", path);
        return 0.0f;
    };
    document.select("main");
    const float icon = line_of("main/icon0");
    const float bar = line_of("main/bar");
    const float half_line = (bar - icon) / 2;
    drop(icon + half_line, bar + half_line);
    CHECK_EQ(document.sources()[0].text(), "Column #main {\n    Row #bar {\n        Icon {}\n    }\n}\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Editor: node dragged on the drawing, resized by its corner, canceled by Escape")
{
    Files files("sle-test-editor");
    const std::string cell = " { width: 60px; height: 60px; }";
    const auto options =
        options_of(files.write("main.layout", "Row #main { gap: 20px; align: start; Row #a" + cell + " Row #b" + cell + " }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    ImGuiIO& io = ImGui::GetIO();
    gui.step(editor);
    const auto rect = [&](const std::string& path) { return document.nodes().all()[document.nodes().find(path).value()].box.rect; };
    const auto drag = [&](const sle::Vec2 from, const sle::Vec2 to) {
        io.AddMousePosEvent(from.x, from.y);
        gui.step(editor);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        gui.step(editor);
        for (const float part : {0.5f, 1.0f, 1.0f}) {
            io.AddMousePosEvent(from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part);
            gui.step(editor);
        }
    };
    const auto release = [&] {
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        for (int count = 0; count < 4; ++count) {
            gui.step(editor);
        }
    };

    // After the other one.
    const sle::Rect first = rect("main/a");
    const sle::Rect second = rect("main/b");
    drag({.x = first.x + 30, .y = first.y + 30}, {.x = second.right() + 20, .y = second.y + 30});
    release();
    CHECK_EQ(document.sources()[0].text(), "Row #main { gap: 20px; align: start; Row #b" + cell + " Row #a" + cell + " }\n");
    REQUIRE_NE(document.selected(), nullptr);
    CHECK_EQ(document.selected()->box.path, "main/a");

    // Its corner, then given up.
    const sle::Rect moved = rect("main/a");
    const sle::Vec2 corner{.x = moved.right(), .y = moved.bottom()};
    drag(corner, {.x = corner.x + 30, .y = corner.y + 10});
    CHECK_EQ(rect("main/a").w, 90);
    io.AddKeyEvent(ImGuiKey_Escape, true);
    gui.step(editor);
    io.AddKeyEvent(ImGuiKey_Escape, false);
    release();
    CHECK_EQ(rect("main/a").w, 60);

    // Undone at once.
    drag(corner, {.x = corner.x + 30, .y = corner.y + 10});
    release();
    CHECK_NE(document.sources()[0].text().find("width: 90px; height: 70px;"), std::string::npos);
    document.undo();
    gui.step(editor);
    CHECK_EQ(rect("main/a").w, 60);
}

// --------------------------------------------------------------------------
TEST_CASE("PropertyPanel: state chosen in its list, drawn and written")
{
    Files files("sle-test-editor");
    const auto options = options_of(files.write("main.layout", "Column #main { Row #bar { height: 20px; :hover { height: 50px; } } }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    const auto rect = [&] { return document.nodes().all()[document.nodes().find("main/bar").value()].box.rect; };
    gui.click(editor, rect());
    REQUIRE_EQ(rect().h, 20);

    // The panel alone, its state list opened by a click, then the first state by the keyboard.
    editor::PropertyPanel panel;
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    float state_line = 0;
    const auto step = [&] {
        gui.step([&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            const float line = ImGui::GetFrameHeightWithSpacing();
            state_line = ImGui::GetCursorScreenPos().y + 2 * line + ImGui::GetFrameHeight() / 2;
            panel.draw(document);
            ImGui::End();
        });
    };
    const auto click = [&](const float x, const float y) {
        io.AddMousePosEvent(x, y);
        step();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        step();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        step();
    };
    step();
    CHECK_EQ(panel.state(), sle::NodeState::None);
    click(100, state_line);
    step();
    click(60, state_line + 2.2f * ImGui::GetFrameHeight());   // second line of the list, below the field
    CHECK_EQ(panel.state(), sle::NodeState::Hover);
}

// --------------------------------------------------------------------------
TEST_CASE("DataPanel: value toggled, text written once it is left")
{
    Files files("sle-test-editor");
    files.write("main.json", "{\n  \"on\": false,\n  \"count\": 3,\n  \"name\": \"abc\"\n}\n");
    const auto options = options_of(files.write("main.layout", "Column #main { Label { text: \"{$on} {$count} {$name}\"; } }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    editor::DataPanel panel;
    ImGuiIO& io = ImGui::GetIO();
    float first_line = 0;
    float line_height = 0;
    float value_column = 0;
    const auto step = [&] {
        gui.step([&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            first_line = ImGui::GetCursorScreenPos().y + ImGui::GetFrameHeight() / 2;
            line_height = ImGui::GetFrameHeightWithSpacing();
            value_column = 14 * ImGui::GetFontSize() + ImGui::GetFrameHeight() / 2;
            panel.draw(document);
            ImGui::End();
        });
    };
    const auto click = [&](const int line) {
        io.AddMousePosEvent(value_column, first_line + static_cast<float>(line) * line_height);
        step();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        step();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        step();
    };
    step();
    click(0);
    CHECK_EQ(document.data_text(), "{\n  \"on\": true,\n  \"count\": 3,\n  \"name\": \"abc\"\n}\n");
    CHECK_EQ(document.history().undo_label(), "data on");

    // Written by commit(), as before a saving.
    click(2);
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_A, true);
    step();
    io.AddKeyEvent(ImGuiKey_A, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    step();
    io.AddInputCharactersUTF8("x\"y");
    step();
    CHECK_EQ(host.data()["name"], "abc");
    panel.commit(document);
    CHECK_EQ(host.data()["name"], "x\"y");
    CHECK_EQ(host.data()["count"], 3);
}

// --------------------------------------------------------------------------
TEST_CASE("Editor: the last tab creates the missing data document, then shows it")
{
    Files files("sle-test-editor");
    const auto options = options_of(files.write("main.layout", "Column #main { Label { text: $title; } }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    gui.step(editor);
    gui.step(editor);
    REQUIRE(editor.document().data_text().empty());

    // Place of the button in the only tab bar.
    REQUIRE_EQ(ImGui::GetCurrentContext()->TabBars.GetMapSize(), 1);
    const ImGuiTabBar* tabs = ImGui::GetCurrentContext()->TabBars.TryGetMapData(0);
    REQUIRE_NE(tabs, nullptr);
    const ImGuiTabItem& button = tabs->Tabs.back();
    const sle::Rect place{
        .x = tabs->BarRect.Min.x + button.Offset,
        .y = tabs->BarRect.Min.y,
        .w = button.Width,
        .h = tabs->BarRect.GetHeight(),
    };
    gui.click(editor, place);
    gui.step(editor);
    CHECK_EQ(editor.document().data_text(), "{\n  \"title\": \"title\"\n}\n");
    CHECK_EQ(host.data()["title"], "title");

    // Its tab is in front.
    gui.step(editor);
    REQUIRE_EQ(tabs->Tabs.Size, 2);
    CHECK_EQ(tabs->VisibleTabId, tabs->Tabs[1].ID);
}

// --------------------------------------------------------------------------
TEST_CASE("DataPanel: type of a value changed by the menu of its right click")
{
    Files files("sle-test-editor");
    files.write("main.json", "{ \"tempo\": \"120\" }\n");
    const auto options = options_of(files.write("main.layout", "Column #main { Label { text: $tempo; } }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    editor::DataPanel panel;
    ImGuiIO& io = ImGui::GetIO();
    const auto step = [&] {
        gui.step([&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            panel.draw(document);
            ImGui::End();
        });
    };
    const auto press = [&](const ImGuiKey key) {
        for (const bool down : {true, false}) {
            io.AddKeyEvent(key, down);
            step();
        }
        step();
    };

    // Menu of the first line, opened on Type, then Number by the keyboard: the second item of the submenu.
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    step();
    io.AddMousePosEvent(40, 20);
    step();
    for (const bool down : {true, false}) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Right, down);
        step();
    }
    step();
    press(ImGuiKey_RightArrow);
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_Enter);
    CHECK_EQ(document.data_text(), "{ \"tempo\": 120 }\n");
    CHECK_EQ(document.history().undo_label(), "data tempo");
    document.undo();
    CHECK_EQ(host.data()["tempo"], "120");
}

// --------------------------------------------------------------------------
TEST_CASE("DataPanel: key renamed by the menu of its right click")
{
    Files files("sle-test-editor");
    files.write("main.json", "{ \"tempo\": 120, \"title\": \"One\" }\n");
    const auto options = options_of(files.write("main.layout", "Column #main { Label { text: $title; } }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    editor::DataPanel panel;
    ImGuiIO& io = ImGui::GetIO();
    const auto step = [&] {
        gui.step([&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            panel.draw(document);
            ImGui::End();
        });
    };
    const auto press = [&](const ImGuiKey key) {
        for (const bool down : {true, false}) {
            io.AddKeyEvent(key, down);
            step();
        }
        step();
    };

    // Menu of the first line, opened on Type; the item after it opens the field of the key.
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    step();
    io.AddMousePosEvent(40, 20);
    step();
    for (const bool down : {true, false}) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Right, down);
        step();
    }
    step();
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_Enter);

    // A key already used is not accepted.
    const auto type = [&](const char* key) {
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        press(ImGuiKey_A);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        io.AddInputCharactersUTF8(key);
        step();
        press(ImGuiKey_Enter);
    };
    type("title");
    CHECK_EQ(host.data()["tempo"], 120);
    type("speed");
    CHECK_EQ(document.data_text(), "{ \"speed\": 120, \"title\": \"One\" }\n");
    CHECK_EQ(document.history().undo_label(), "rename tempo");
    document.undo();
    CHECK_EQ(host.data()["tempo"], 120);
}

// --------------------------------------------------------------------------
TEST_CASE("DataPanel: item moved by the menu of its right click")
{
    Files files("sle-test-editor");
    files.write("main.json", "{ \"keys\": [\"a\", \"b\"] }\n");
    const auto options = options_of(files.write("main.layout", "Column #main { for $key in $keys { Label { text: $key; } } }\n"));
    demo::Host host(options, demo::load_fonts(options, {}));

    Gui gui;
    editor::Editor editor(host, options);
    editor::Document& document = editor.document();
    gui.step(editor);
    editor::DataPanel panel;
    ImGuiIO& io = ImGui::GetIO();
    const auto step = [&] {
        gui.step([&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({400, 700});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            panel.draw(document);
            ImGui::End();
        });
    };
    const auto press = [&](const ImGuiKey key) {
        for (const bool down : {true, false}) {
            io.AddKeyEvent(key, down);
            step();
        }
        step();
    };

    // Array opened by its arrow, then the menu of its first item: "Move down", as "Move up" is disabled.
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    const auto click = [&](const float x, const float y, const ImGuiMouseButton button) {
        io.AddMousePosEvent(x, y);
        step();
        for (const bool down : {true, false}) {
            io.AddMouseButtonEvent(button, down);
            step();
        }
        step();
    };
    float line_height = 0;
    gui.step([&line_height] { line_height = ImGui::GetFrameHeightWithSpacing(); });
    click(16, 20, ImGuiMouseButton_Left);
    click(60, 20 + line_height, ImGuiMouseButton_Right);
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_Enter);
    CHECK_EQ(document.data_text(), "{ \"keys\": [\"b\", \"a\"] }\n");
    CHECK_EQ(document.history().undo_label(), "move keys[0]");
    document.undo();
    CHECK_EQ(host.data()["keys"][0], "a");
}
