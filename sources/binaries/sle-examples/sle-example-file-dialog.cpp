// sle-example-file-dialog: a small text editor, whose files are chosen in the dialog box of the engine
// (Engine::ask_open, Engine::ask_save): folders of the user, drives, history, search, sort, filters, new folder,
// question before a file is replaced. Backend chosen by --sdl (default) or --glfw; --light: light colors.
//
//     sle-example-file-dialog [--sdl | --glfw] [--light]
//
// Layout: layouts/sle-example-file-dialog.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-file-dialog.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Path in UTF-8, the encoding of the layouts.
// --------------------------------------------------------------------------
std::string path_text(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();

    return {text.begin(), text.end()};
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const auto has_option = [&](const std::string& option) { return std::find(argv + 1, argv + argc, option) != argv + argc; };
    const bool is_sdl = !has_option("--glfw");

    // Colors of the engine, which are those of its dialog.
    const sle::ThemeOptions dark;
    const sle::ThemeOptions light = sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light);
    sle::Engine engine(has_option("--light") ? light : dark);
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout file dialog ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 1100,
                       .height = 720,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {{"file", "No file"}, {"text", ""}};
    std::filesystem::path file;
    engine.on("set_text", [&](const std::string& text) { data["text"] = text; });

    // Options shared by both dialogs: folder and name of the last file.
    const auto options = [&] {
        return sle::FileDialogOptions{
            .title = {},
            .directory = file.parent_path(),
            .file_name = path_text(file.filename()),
            .filters =
                {
                    {.name = "Text files (*.txt, *.md)", .extensions = {".txt", ".md"}},
                    {.name = "SimpleLayout files (*.layout)", .extensions = {".layout"}},
                    {.name = "All files", .extensions = {}},
                },
        };
    };

    engine.on("open", [&] {
        engine.ask_open(options(), [&](const std::filesystem::path& chosen) {
            std::ifstream in(chosen);
            data["text"] = std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            data["file"] = path_text(chosen);
            file = chosen;
            fmt::println("opened {}", path_text(chosen));
        });
    });
    engine.on("save", [&] {
        engine.ask_save(options(), [&](const std::filesystem::path& chosen) {
            std::ofstream out(chosen);
            out << data["text"].get<std::string>();
            data["file"] = path_text(chosen);
            file = chosen;
            fmt::println("saved {}", path_text(chosen));
        });
    });

    if (!engine.load_text(kLayout, data, "sle-example-file-dialog.layout")) {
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
