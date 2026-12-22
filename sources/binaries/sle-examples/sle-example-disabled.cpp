// sle-example-disabled: nodes disabled by `enabled`, inherited by their content. A Toggle enables or disables a
// panel of controls: half opacity, clicks without effect, tooltips kept, text of a TextEdit selectable; a Button with
// its own :disabled block; a click on a disabled Button that does not go up to its Row; a context menu with a
// disabled item and a disabled submenu. The actions are written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-disabled.layout, embedded at build time (simple_layout_embed, kLayout).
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
#include "embedded/sle-example-disabled.layout.hpp"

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
                       .title = std::string("SimpleLayout disabled ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 520,
                       .height = 560,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"enabled", false},
        {"last", "none"},
        {"loop", true},
        {"volume", 50},
        {"modes", {"Major", "Minor", "Dorian", "Mixolydian"}},
        {"mode", 0},
        {"name", "Autumn Leaves"},
        {"lines", {"Intro", "Verse 1", "Chorus", "Verse 2", "Solo", "Chorus", "Outro"}},
    };

    const auto set = [&data](const std::string& key, const nlohmann::json& value) {
        fmt::println("set {} = {}", key, value.dump());
        data[key] = value;
    };
    engine.on("set_bool", [set](const std::string& key, const bool value) { set(key, value); });
    engine.on("set_number", [set](const std::string& key, const double value) { set(key, value); });
    engine.on("set_text", [set](const std::string& key, const std::string& value) { set(key, value); });
    engine.on("say", [&data](const std::string& what) {
        fmt::println("{}", what);
        data["last"] = what;
    });

    if (!engine.load_text(kLayout, data, "sle-example-disabled.layout")) {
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
