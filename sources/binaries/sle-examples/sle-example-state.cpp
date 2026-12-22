// sle-example-state: state kept in the host data and modified by the layout, with three generic actions
// (set_bool, set_number, set_text) instead of one per field. Open or closed panel, copied text input, color
// deduced from the text, state specific to each row of a loop.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-state.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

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
#include "embedded/sle-example-state.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Writes `value` in `data` at `path`; a missing key is reported and is not created.
// --------------------------------------------------------------------------
template <class T>
void write(nlohmann::json& data, const std::string& path, const T& value)
{
    const nlohmann::json::json_pointer pointer("/" + path);
    if (!data.contains(pointer)) {
        fmt::println(stderr, "unknown data: {}", path);
        return;
    }
    data[pointer] = value;
}

// --------------------------------------------------------------------------
// Data deduced from other data, computed again after each write.
// --------------------------------------------------------------------------
void update(nlohmann::json& data)
{
    data["invalid"] = data["notes"].get<std::string>().find('#') != std::string::npos;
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
                       .title = std::string("SimpleLayout state ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 480,
                       .height = 400,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"details", false},
        {"volume", 50},
        {"notes", "Type a hash sign here"},
        {"invalid", false},
        {"tracks",
         {
             {{"name", "Drums"}, {"description", "Kick, snare, hi-hat"}, {"open", false}},
             {{"name", "Bass"}, {"description", "Upright bass"}, {"open", true}},
         }},
    };
    update(data);

    const auto set = [&data](const std::string& path, const auto& value) {
        fmt::println("set {} = {}", path, nlohmann::json(value).dump());
        write(data, path, value);
        update(data);
    };
    engine.on("set_bool", [set](const std::string& path, const bool value) { set(path, value); });
    engine.on("set_number", [set](const std::string& path, const double value) { set(path, value); });
    engine.on("set_text", [set](const std::string& path, const std::string& value) { set(path, value); });

    if (!engine.load_text(kLayout, data, "sle-example-state.layout")) {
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
