// sle-editor: opens a .layout file and shows its drawing, the tree of its nodes and its source, with a selection shared
// by the three, and the properties of the selected node, edited in the text of its file. The files can be written in
// another editor at the same time: they are read again when they change. Same demo host as the player (sle-lib-demo).
#include "editor.hpp"

#include <CLI/CLI.hpp>
#include <fmt/format.h>

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   // SetConsoleOutputCP
#endif

namespace {

// --------------------------------------------------------------------------
struct Options
{
    demo::HostOptions host;
    int width = 1400;
    int height = 860;
    sle::Backend backend = sle::Backend::SDL3;
};

// --------------------------------------------------------------------------
// Window of the editor, opened by an engine of its own: that of the layout may have nothing to draw yet.
// --------------------------------------------------------------------------
int run(const Options& options, demo::Host& host)
{
    sle::Engine window(demo::colors());
    if (!window.load_text("Row #window {}")) {
        throw std::logic_error("layout of the window rejected");
    }
    editor::Editor editor(host, options.host);
    window.backend(options.backend, {
                                        .title = fmt::format("{} - SimpleLayout editor", options.host.input.filename().string()),
                                        .width = options.width,
                                        .height = options.height,
                                        .can_close = [&editor] { return editor.can_close(); },
                                    });

    return window.run_loop([&](const float scale) {
        editor.frame(scale);
        if (editor.closed()) {
            window.quit();
        }
    });
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Options options;

    CLI::App app{"SimpleLayout editor: drawing, tree and source of a .layout file, read again when it changes", "sle-editor"};
    app.add_option("layout", options.host.input, ".layout file")->required()->check(CLI::ExistingFile);
    app.add_option("-d,--data", options.host.data, "JSON data document (default: <name>.json next to the .layout)")
        ->check(CLI::ExistingFile);
    app.add_option("-r,--root", options.host.root, "Identifier of the node to draw (default: root of the file)");
    app.add_option("--width", options.width, "Initial width of the window in px")->capture_default_str()->check(CLI::PositiveNumber);
    app.add_option("--height", options.height, "Initial height of the window in px")->capture_default_str()->check(CLI::PositiveNumber);
    app.add_option("--fonts", options.host.fonts_dir,
                   "Directory of the demo fonts (Inter-*.ttf: family 'ui', JetBrainsMono-*.ttf: family 'mono')")
        ->check(CLI::ExistingDirectory);
    app.add_option("--font", options.host.fonts,
                   "Font face: family[:face]=file.ttf, face: regular (default), bold, italic, bold-italic or fallback");
    app.add_option("--action", options.host.actions, "Additional action: name or name:types (bool, int, number, string)");
    app.add_flag_callback("--glfw", [&options] { options.backend = sle::Backend::GLFW; }, "GLFW backend");

    CLI11_PARSE(app, argc, argv);

    try {
        demo::Host host(options.host, demo::load_fonts(options.host, demo::executable_dir(argv[0])));

        return run(options, host);
    }
    catch (const std::exception& e) {
        fmt::println(stderr, "error: {}", e.what());
        return EXIT_FAILURE;
    }
}
