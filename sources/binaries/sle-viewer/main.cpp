// sle-viewer: reads a .layout file and writes its SVG rendering. Plays the role of the host: demo theme and
// JSON data document (sle-lib-demo).
#include "demo_host.hpp"

#include <sle/engine.hpp>
#include <sle/internal/path_text.hpp>
#include <sle/painter_svg.hpp>

#include <CLI/CLI.hpp>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <regex>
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

namespace fs = std::filesystem;

namespace {

// --------------------------------------------------------------------------
struct Options
{
    demo::HostOptions host;
    fs::path output;
    std::string size = "640x480";
    float scale = 1.0f;
    bool no_embed_fonts = false;
    bool dump = false;
};

// --------------------------------------------------------------------------
sle::Vec2 parse_size(const std::string& s)
{
    static const std::regex re(R"(^\s*([0-9]+(?:\.[0-9]+)?)\s*[xX]\s*([0-9]+(?:\.[0-9]+)?)\s*$)");
    std::smatch m;
    if (!std::regex_match(s, m, re))
        throw std::runtime_error(fmt::format("invalid size '{}': WIDTHxHEIGHT expected", s));
    return {std::stof(m[1].str()), std::stof(m[2].str())};
}

// --------------------------------------------------------------------------
// Writes the SVG: embedded fonts (standalone file), or a small file drawn with a font of the reader.
// --------------------------------------------------------------------------
bool write_svg(demo::Host& host, const Options& opt, sle::Vec2 size)
{
    sle::SvgOptions svg;
    svg.background = demo::background();
    if (!opt.no_embed_fonts) {
        for (const auto& f : host.fonts()) {
            if (!f.face.fallback) {
                svg.fonts.push_back({.family = f.face.family, .file = f.file, .weight = f.face.weight, .style = f.face.style});
            }
        }
    }
    std::ofstream out(opt.output, std::ios::binary);
    if (!out) {
        fmt::println(stderr, "error: cannot write: {}", sle::to_utf8(opt.output));
        return false;
    }
    bool ok = true;
    {
        sle::SvgPainter painter(out, {size.x * opt.scale, size.y * opt.scale}, std::move(svg));
        ok = host.draw(painter, {0, 0, size.x * opt.scale, size.y * opt.scale}, opt.scale);
        painter.finish();
    }
    if (opt.dump)
        host.dump();
    return ok && out.good();
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Options opt;
    CLI::App app{"SimpleLayout viewer: renders a .layout file to SVG", "sle-viewer"};
    app.add_option("layout", opt.host.input, ".layout file")->required()->check(CLI::ExistingFile);
    app.add_option("-o,--output", opt.output, "Written SVG file (default: <name>.svg in the current directory)");
    app.add_option("-d,--data", opt.host.data, "JSON data document (default: <name>.json next to the .layout)")->check(CLI::ExistingFile);
    app.add_option("-s,--size", opt.size, "Size of the drawing rectangle in px, WIDTHxHEIGHT")->capture_default_str();
    app.add_option("-r,--root", opt.host.root, "Identifier of the node to draw (default: root of the file)");
    app.add_option("--scale", opt.scale, "Scale of the SVG output (density / 96 dpi)")->capture_default_str();
    app.add_option("--font-zoom", opt.host.font_zoom, "Host font factor")->capture_default_str();
    app.add_option("--fonts", opt.host.fonts_dir,
                   "Directory of the demo fonts (Inter-*.ttf: family 'ui', JetBrainsMono-*.ttf: family 'mono')")
        ->check(CLI::ExistingDirectory);
    app.add_option("--font", opt.host.fonts,
                   "Font face: family[:face]=file.ttf, face: regular (default), bold, italic, bold-italic or fallback");
    app.add_option("--action", opt.host.actions, "Additional action: name or name:types (bool, int, number, string)");
    app.add_flag("--strict", opt.host.strict, "Also fail on drawing warnings");
    app.add_flag("--no-embed-fonts", opt.no_embed_fonts, "Small SVG, whose text is drawn with a sans-serif font of the reader");
    app.add_flag("--dump", opt.dump, "Print the computed rectangles");
    argv = app.ensure_utf8(argv);   // paths with any character, on Windows too
    CLI11_PARSE(app, argc, argv);

    try {
        const sle::Vec2 size = parse_size(opt.size);
        if (opt.output.empty())
            opt.output = fs::path(opt.host.input.stem()).replace_extension(".svg");

        demo::Host host(opt.host, demo::load_fonts(opt.host, demo::executable_dir(argv[0])));
        if (!host.load())
            return 1;

        if (!write_svg(host, opt, size)) {
            return 1;
        }
        std::printf("%s\n", sle::to_utf8(opt.output).c_str());
        return 0;
    }
    catch (const std::exception& e) {
        fmt::println(stderr, "error: {}", e.what());
        return 1;
    }
}
