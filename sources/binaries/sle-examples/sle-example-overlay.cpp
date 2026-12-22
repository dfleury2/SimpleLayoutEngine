// sle-example-overlay: two modal Overlay nodes (about, settings), the second one with a nested Overlay that
// asks for a confirmation. Each one is opened by a boolean of the host data; Escape and a click on the
// background only emit the `close` event. Each action is written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-overlay.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-overlay.layout.hpp"

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout overlay ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 480,
                       .height = 360,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    const nlohmann::json defaults = {{"volume", 50}, {"quality", 1}, {"name", "default"}};
    nlohmann::json data = {
        {"about_open", false},
        {"settings_open", false},
        {"confirm_open", false},
        {"qualities", {"Low", "Medium", "High"}},
    };
    data.update(defaults);
    data["lines"] = nlohmann::json::array();
    for (int i = 1; i <= 40; ++i) {
        data["lines"].push_back(i);
    }

    const auto set = [&data](const std::string& name, const nlohmann::json& value) {
        fmt::println("{} = {}", name, value.dump());
        data[name] = value;
    };
    engine.on("open_about", [set] { set("about_open", true); });
    engine.on("close_about", [set] { set("about_open", false); });
    engine.on("open_settings", [set] { set("settings_open", true); });
    engine.on("close_settings", [set] { set("settings_open", false); });
    engine.on("ask_reset", [set] { set("confirm_open", true); });
    engine.on("cancel_reset", [set] { set("confirm_open", false); });
    engine.on("reset", [&, set] {
        fmt::println("reset");
        data.update(defaults);
        set("confirm_open", false);
    });
    engine.on("set_volume", [set](const double value) { set("volume", value); });
    engine.on("set_quality", [set](const int value) { set("quality", value); });
    engine.on("set_name", [set](const std::string& value) { set("name", value); });

    if (!engine.load_text(kLayout, data, "sle-example-overlay.layout")) {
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
