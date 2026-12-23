// sle-example-fonts: a text drawn in several font faces, to see what they give. The text is typed at the top (several
// lines), the size chosen with a slider.
//
// Without argument, the faces of the fonts of the sources (sources/tests/data/fonts): `ui` (Inter) and `mono` (JetBrains
// Mono), regular, bold, italic and bold italic. With arguments, the faces given:
//   - `file.ttf`: a family of its own, named after the file, regular face;
//   - `family[:face]=file.ttf`: a face of `family`, face regular (default), bold, italic, bold-italic or fallback;
//   - `--dir folder`: every `.ttf` file of the folder (not its subfolders), each one as `file.ttf`, in name order.
// A file that cannot be loaded as a font is skipped with a warning.
// The interface keeps the family `ui` (Inter). Backend chosen by --sdl (default) or --glfw; --check draws once to SVG.
//
// Layout: layouts/sle-example-fonts.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>
#include <sle/internal/path_text.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   // SetConsoleOutputCP
// After windows.h, which it needs.
#include <shellapi.h>   // CommandLineToArgvW
#endif

#include "check.hpp"
#include "embedded/sle-example-fonts.layout.hpp"

namespace {

namespace fs = std::filesystem;

// --------------------------------------------------------------------------
// Face to load: its file and its place in a family.
// --------------------------------------------------------------------------
struct FaceFile
{
    fs::path path;
    sle::FontFace face;
};

// --------------------------------------------------------------------------
// Name of a face in the list: "ui", "ui bold", "ui bold italic"…
// --------------------------------------------------------------------------
std::string face_label(const sle::FontFace& face, const fs::path& path)
{
    std::string label = face.family;
    if (face.weight == sle::FontWeight::Bold) {
        label += " bold";
    }
    if (face.style == sle::FontStyle::Italic) {
        label += " italic";
    }
    return label + " (" + sle::to_utf8(path.filename()) + ")";
}

// --------------------------------------------------------------------------
// `file.ttf` or `family[:face]=file.ttf`. Throws std::runtime_error for an unknown face.
// --------------------------------------------------------------------------
FaceFile parse_face(const std::string& arg)
{
    const auto eq = arg.find('=');
    if (eq == std::string::npos) {
        const fs::path path = sle::path_from_utf8(arg);
        return {path, {.family = sle::to_utf8(path.stem())}};
    }
    const std::string name = arg.substr(0, eq);
    const auto colon = name.find(':');
    const std::string face = colon == std::string::npos ? "regular" : name.substr(colon + 1);
    FaceFile out{sle::path_from_utf8(arg.substr(eq + 1)), {.family = name.substr(0, colon)}};
    if (face == "bold" || face == "bold-italic") {
        out.face.weight = sle::FontWeight::Bold;
    }
    if (face == "italic" || face == "bold-italic") {
        out.face.style = sle::FontStyle::Italic;
    }
    out.face.fallback = face == "fallback";
    if (face != "regular" && face != "bold" && face != "italic" && face != "bold-italic" && face != "fallback") {
        throw std::runtime_error("unknown face '" + face + "' (regular, bold, italic, bold-italic, fallback): " + arg);
    }
    return out;
}

// --------------------------------------------------------------------------
// `.ttf` files of a folder (extension in any case), in name order, each one a family named after the file.
// Throws std::runtime_error if the folder cannot be read or holds no `.ttf` file.
// --------------------------------------------------------------------------
std::vector<FaceFile> dir_faces(const fs::path& dir)
{
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    if (ec) {
        throw std::runtime_error("cannot read the folder '" + sle::to_utf8(dir) + "'");
    }
    std::vector<fs::path> paths;
    for (const fs::directory_entry& entry : it) {
        std::string ext = sle::to_utf8(entry.path().extension());
        std::ranges::transform(ext, ext.begin(), [](const unsigned char c) { return std::tolower(c); });
        if (ext == ".ttf" && entry.is_regular_file(ec)) {
            paths.push_back(entry.path());
        }
    }
    if (paths.empty()) {
        throw std::runtime_error("no .ttf file in the folder '" + sle::to_utf8(dir) + "'");
    }
    std::ranges::sort(paths);
    std::vector<FaceFile> out;
    for (const fs::path& path : paths) {
        out.push_back({path, {.family = sle::to_utf8(path.stem())}});
    }
    return out;
}

// --------------------------------------------------------------------------
// Faces of the fonts of the sources: Inter (`ui`) and JetBrains Mono (`mono`), four faces each.
// --------------------------------------------------------------------------
std::vector<FaceFile> default_faces()
{
    const fs::path dir = SIMPLE_LAYOUT_EXAMPLE_FONT_DIR;
    std::vector<FaceFile> out;
    for (const auto& [family, prefix] : {std::pair{"ui", "Inter"}, std::pair{"mono", "JetBrainsMono"}}) {
        out.push_back({dir / (std::string(prefix) + "-Regular.ttf"), {.family = family}});
        out.push_back({dir / (std::string(prefix) + "-Bold.ttf"), {.family = family, .weight = sle::FontWeight::Bold}});
        out.push_back({dir / (std::string(prefix) + "-Italic.ttf"), {.family = family, .style = sle::FontStyle::Italic}});
        out.push_back({dir / (std::string(prefix) + "-BoldItalic.ttf"),
                       {.family = family, .weight = sle::FontWeight::Bold, .style = sle::FontStyle::Italic}});
    }
    return out;
}

// --------------------------------------------------------------------------
// Arguments of the command line in UTF-8, without the name of the program: on Windows, `argv` is in the code page of the
// system, which does not have every character.
// --------------------------------------------------------------------------
std::vector<std::string> utf8_arguments([[maybe_unused]] const int argc, [[maybe_unused]] char** argv)
{
    std::vector<std::string> arguments;
#ifdef _WIN32
    int count = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> wide(CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
    for (int index = 1; wide && index < count; ++index) {
        arguments.push_back(sle::to_utf8(wide.get()[index]));
    }
#else
    arguments.assign(argv + 1, argv + argc);
#endif

    return arguments;
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    bool is_sdl = true;
    std::vector<FaceFile> faces;
    try {
        const std::vector<std::string> arguments = utf8_arguments(argc, argv);
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            const std::string& arg = arguments[index];
            if (arg == "--glfw" || arg == "--sdl") {
                is_sdl = arg == "--sdl";
            }
            else if (arg == "--dir") {
                if (index + 1 >= arguments.size()) {
                    throw std::runtime_error("--dir needs a folder");
                }
                std::ranges::move(dir_faces(sle::path_from_utf8(arguments[++index])), std::back_inserter(faces));
            }
            else if (arg != "--check") {
                faces.push_back(parse_face(arg));
            }
        }
    }
    catch (const std::exception& e) {
        fmt::println(stderr, "error: {}", e.what());
        return EXIT_FAILURE;
    }
    if (faces.empty()) {
        faces = default_faces();
    }

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout Fonts ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 820,
                       .height = 720,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Interface in Inter; the faces given afterwards may replace those of `ui`.
    const fs::path inter = fs::path(SIMPLE_LAYOUT_EXAMPLE_FONT_DIR) / "Inter-Regular.ttf";
    if (!engine.load_font_file(inter, {.family = "ui"})) {
        for (const auto& d : engine.diagnostics()) {
            fmt::println(stderr, "{}", d.to_string());
        }
        return EXIT_FAILURE;
    }
    engine.default_font("ui", 14);

    nlohmann::json data = {
        {"text", "The quick brown fox jumps over the lazy dog.\n0123456789 éèàçœ « … » {} [] () -> != <= ≥"},
        {"size", 20},
        {"faces", nlohmann::json::array()},
    };
    for (const FaceFile& f : faces) {
        if (!engine.load_font_file(f.path, f.face)) {
            // A face that cannot be loaded is left out of the list, with a warning; the diagnostics are cleared by
            // load_text.
            for (const auto& d : engine.diagnostics()) {
                fmt::println(stderr, "warning: {}: {}, face skipped", d.file, d.message);
            }
            continue;
        }
        if (f.face.fallback) {
            continue;
        }
        data["faces"].push_back({
            {"label", face_label(f.face, f.path)},
            {"family", f.face.family},
            {"weight", f.face.weight == sle::FontWeight::Bold ? "bold" : "regular"},
            {"style", f.face.style == sle::FontStyle::Italic ? "italic" : "normal"},
        });
    }

    engine.on("edit", [&data](const std::string& text) { data["text"] = text; });
    engine.on("resize", [&data](const double size) { data["size"] = size; });

    if (!engine.load_text(kLayout, data, "sle-example-fonts.layout")) {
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
