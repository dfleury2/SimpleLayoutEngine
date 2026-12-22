// sle-example-context-menu: context menus on different nodes: rows of a list selected by their right click, a
// Button with a checked item, a Toggle whose menu follows the data, a TextEdit, a "⋮" button opened by the left
// click, a menu kept open by the host, a zoomed row, a canvas with submenus, a choice among several grids and a long
// menu that scrolls, a deeper node with its own menu, and a Dialog.
//
//     sle-example-context-menu [--sdl | --glfw]     (SDL3 by default)
//
// Layout: layouts/sle-example-context-menu.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-context-menu.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Polyline on the 24 × 24 grid of the icons.
// --------------------------------------------------------------------------
sle::IconShape poly(std::initializer_list<sle::Vec2> points, const bool closed)
{
    sle::IconShape s;
    bool first = true;
    for (const sle::Vec2& p : points) {
        s.path.push_back({first ? sle::PathCmd::Kind::Move : sle::PathCmd::Kind::Line, p});
        first = false;
    }
    if (closed) {
        s.path.push_back({sle::PathCmd::Kind::Close});
    }
    return s;
}

// --------------------------------------------------------------------------
void add_icons(sle::Engine& engine)
{
    engine.icon("open", {poly({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19}}, true)});
    engine.icon("copy", {poly({{8, 8}, {20, 8}, {20, 20}, {8, 20}}, true), poly({{4, 16}, {4, 4}, {16, 4}}, false)});
    engine.icon("trash", {poly({{4, 6}, {20, 6}}, false), poly({{9, 6}, {9, 3}, {15, 3}, {15, 6}}, false),
                          poly({{6, 6}, {7, 21}, {17, 21}, {18, 6}}, false)});
    engine.icon("plus", {poly({{12, 4}, {12, 20}}, false), poly({{4, 12}, {20, 12}}, false)});

    // Three dots, one above the other.
    engine.icon("more", {poly({{11, 4}, {13, 4}, {13, 6}, {11, 6}}, true), poly({{11, 11}, {13, 11}, {13, 13}, {11, 13}}, true),
                         poly({{11, 18}, {13, 18}, {13, 20}, {11, 20}}, true)});
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout context menu ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 900,
                       .height = 560,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui
    add_icons(engine);

    nlohmann::json numbers = nlohmann::json::array();
    for (int i = 1; i <= 60; ++i) {
        numbers.push_back(i);
    }
    nlohmann::json data = {
        {"last", "none"},      {"files", {"blue-bossa.mid", "autumn-leaves.mid", "so-what.mid", "take-five.mid"}},
        {"selected", 0},       {"loop", false},
        {"text", "Some text"}, {"dialog", false},
        {"menu", false},       {"instruments", {"Piano", "Bass", "Drums", "Guitar"}},
        {"numbers", numbers},  {"grids", {"1/4", "1/8", "1/16"}},
        {"grid_size", "1/8"},
    };

    const auto log = [&](const std::string& text) {
        data["last"] = text;
        fmt::println("{}", text);
    };
    engine.on("act", [&](const std::string& name, const std::string& arg) { log(arg.empty() ? name : name + " " + arg); });
    engine.on("select", [&](const int index) { data["selected"] = index; });
    engine.on("set_loop", [&](const bool value) {
        data["loop"] = value;
        log(value ? "loop on" : "loop off");
    });
    engine.on("set_text", [&](const std::string& value) { data["text"] = value; });
    engine.on("set_dialog", [&](const bool value) { data["dialog"] = value; });
    engine.on("set_grid", [&](const std::string& value) {
        data["grid_size"] = value;
        log("grid " + value);
    });
    engine.on("set_menu", [&](const bool value) {
        data["menu"] = value;
        log(value ? "host menu opened" : "host menu closed");
    });

    if (!engine.load_text(kLayout, data, "sle-example-context-menu.layout")) {
        for (const auto& d : engine.diagnostics()) {
            fmt::println(stderr, "{}", d.to_string());
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
