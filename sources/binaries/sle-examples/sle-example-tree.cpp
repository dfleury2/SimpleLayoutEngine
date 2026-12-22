// sle-example-tree: two Tree nodes. On the left, the session: its items opened by the engine, `change` only tells the
// host; the track selected by the host, a mute Toggle and a context menu in each row of a track, a disabled folder. On
// the right, the files of the host, of any depth, drawn by a recursive component: their open state is in the data,
// changed by the host on `change`. Each action is written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-tree.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   // SetConsoleOutputCP
#endif

#include "check.hpp"
#include "embedded/sle-example-tree.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Polyline on the 24 × 24 grid of the icons.
// --------------------------------------------------------------------------
sle::IconShape polyline(std::initializer_list<sle::Vec2> points, const bool closed)
{
    sle::IconShape shape;
    bool first = true;
    for (const sle::Vec2& point : points) {
        shape.path.push_back({first ? sle::PathCmd::Kind::Move : sle::PathCmd::Kind::Line, point});
        first = false;
    }
    if (closed) {
        shape.path.push_back({sle::PathCmd::Kind::Close});
    }

    return shape;
}

// --------------------------------------------------------------------------
// Icons of the rows: a folder, a file, and a track (a wave).
// --------------------------------------------------------------------------
void add_icons(sle::Engine& engine)
{
    engine.icon("folder", {polyline({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19}}, true)});
    engine.icon("file", {polyline({{6, 3}, {14, 3}, {19, 8}, {19, 21}, {6, 21}}, true), polyline({{14, 3}, {14, 8}, {19, 8}}, false)});
    engine.icon("track", {polyline({{3, 12}, {6, 12}, {8, 6}, {11, 18}, {14, 4}, {17, 16}, {19, 12}, {21, 12}}, false)});
}

// --------------------------------------------------------------------------
// File or folder of the right Tree: its path identifies it for set_open.
// --------------------------------------------------------------------------
nlohmann::json entry(const std::string& path, const std::string& name, const std::vector<nlohmann::json>& children = {})
{
    const bool folder = !children.empty();

    return {
        {"path", path}, {"name", name}, {"icon", folder ? "folder" : "file"}, {"open", false}, {"children", nlohmann::json(children)},
    };
}

// --------------------------------------------------------------------------
// Entry of this path in `entries` or below; null if none.
// --------------------------------------------------------------------------
nlohmann::json* find_entry(nlohmann::json& entries, const std::string& path)
{
    for (nlohmann::json& candidate : entries) {
        if (candidate["path"] == path) {
            return &candidate;
        }
        if (nlohmann::json* found = find_entry(candidate["children"], path)) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
// Track of this name in the groups of the session; null if none.
// --------------------------------------------------------------------------
nlohmann::json* find_track(nlohmann::json& groups, const std::string& name)
{
    for (nlohmann::json& group : groups) {
        for (nlohmann::json& track : group["tracks"]) {
            if (track["name"] == name) {
                return &track;
            }
        }
    }

    return nullptr;
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout tree ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 860,
                       .height = 480,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui
    add_icons(engine);

    // Session of the left Tree: groups of tracks.
    const auto track = [](const std::string& name) {
        return nlohmann::json{
            {"name", name},
            {"muted", false},
        };
    };
    nlohmann::json groups = nlohmann::json::array({
        {{"name", "Drums"}, {"tracks", nlohmann::json::array({track("Kick"), track("Snare"), track("Hats")})}},
        {{"name", "Keys"}, {"tracks", nlohmann::json::array({track("Piano"), track("Organ")})}},
        {{"name", "Bass"}, {"tracks", nlohmann::json::array({track("Bass")})}},
    });

    // Files of the right Tree, folders in folders.
    nlohmann::json files = nlohmann::json::array({
        entry("songs", "Songs",
              {
                  entry("songs/live", "Live",
                        {
                            entry("songs/live/2025", "2025", {entry("songs/live/2025/paris.song", "Paris.song")}),
                            entry("songs/live/lyon.song", "Lyon.song"),
                        }),
                  entry("songs/ballad.song", "Ballad.song"),
              }),
        entry("samples", "Samples", {entry("samples/kick.wav", "kick.wav"), entry("samples/snare.wav", "snare.wav")}),
        entry("readme.txt", "readme.txt"),
    });

    nlohmann::json data = {
        {"groups", std::move(groups)},
        {"files", std::move(files)},
        {"selected", "Kick"},
    };

    // Selection of a track: kept by the host.
    engine.on("select", [&data](const std::string& name) {
        fmt::println("select {}", name);
        data["selected"] = name;
    });

    // Mute of a track.
    engine.on("mute", [&data](const std::string& name, const bool muted) {
        const char* state = muted ? "muted" : "unmuted";
        fmt::println("{} {}", name, state);
        if (nlohmann::json* found = find_track(data["groups"], name)) {
            (*found)["muted"] = muted;
        }
    });

    // Folder opened or closed: its state is in the data.
    engine.on("set_open", [&data](const std::string& path, const bool open) {
        const char* state = open ? "opened" : "closed";
        fmt::println("{} {}", path, state);
        if (nlohmann::json* found = find_entry(data["files"], path)) {
            (*found)["open"] = open;
        }
    });

    engine.on("log", [](const std::string& text) {
        // log
        fmt::println("{}", text);
    });

    if (!engine.load_text(kLayout, data, "sle-example-tree.layout")) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
