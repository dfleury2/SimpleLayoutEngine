// sle-example-richtext: parts of a text with their own appearance (`markup`), and lines on a text (`text-decoration`).
// Left, the basic cases: predefined tags, tags named after the styles, properties in the tag, several lines. Right, the
// advanced ones: text typed with its tags, typed name escaped by the host, color of a run computed from the data, search
// marked by the host, tags in the other types (Button, Toggle, TreeItem, menus), in the
// items of a Combo and in a tooltip.
// A tag that cannot be read is shown as it is, with a warning on the console. The clicks are written on the console.
// Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-richtext.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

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
#include "embedded/sle-example-richtext.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Track of the list: its title may hold the characters of the tags.
// --------------------------------------------------------------------------
struct Track
{
    std::string_view title;
    std::string_view length;
};

constexpr std::array kTracks{
    Track{.title = "Autumn Leaves", .length = "4:12"},
    Track{.title = "R&B <live>", .length = "3:05"},
    Track{.title = "Leaving home", .length = "2:48"},
};

// --------------------------------------------------------------------------
// Text shown as it is in a `text` with `markup`: its `&` and its `<` are not read as tags.
// --------------------------------------------------------------------------
std::string escape_markup(const std::string_view text)
{
    std::string escaped;
    for (const char character : text) {
        switch (character) {
            case '&':
                escaped += "&amp;";
                break;
            case '<':
                escaped += "&lt;";
                break;
            default:
                escaped += character;
                break;
        }
    }

    return escaped;
}

// --------------------------------------------------------------------------
// `text` escaped, with the tag <match> around each place of `query`, in upper or lower case (ASCII letters only).
// --------------------------------------------------------------------------
std::string mark_matches(std::string_view text, const std::string_view query)
{
    const auto lower = [](const char character) {
        const bool is_upper = character >= 'A' && character <= 'Z';
        return is_upper ? static_cast<char>(character - 'A' + 'a') : character;
    };

    std::string marked;
    while (!query.empty()) {
        const auto match = std::ranges::search(text, query, {}, lower, lower);
        if (match.empty()) {
            break;
        }

        // Text before the match, then the match in its tag. Each part is escaped on its own, after the search.
        const auto start = static_cast<std::size_t>(match.begin() - text.begin());
        marked += escape_markup(text.substr(0, start));
        marked += "<match>" + escape_markup(text.substr(start, query.size())) + "</match>";
        text.remove_prefix(start + query.size());
    }

    return marked + escape_markup(text);
}

// --------------------------------------------------------------------------
// Tracks of the data, their titles marked by `query`.
// --------------------------------------------------------------------------
nlohmann::json tracks_for(const std::string_view query)
{
    nlohmann::json tracks = nlohmann::json::array();
    for (const Track& track : kTracks) {
        tracks.push_back({
            {"title", mark_matches(track.title, query)},
            {"length", track.length},
        });
    }

    return tracks;
}

// --------------------------------------------------------------------------
// Color of the level, as it is written in a tag: green, orange, then red.
// --------------------------------------------------------------------------
std::string level_color(const double level)
{
    constexpr double kMediumLevel = 50;
    constexpr double kHighLevel = 80;

    if (level >= kHighLevel) {
        return "#e5534b";
    }
    if (level >= kMediumLevel) {
        return "#f2a541";
    }

    return "#57c27a";
}

// --------------------------------------------------------------------------
// Faces used by the tags: Inter (`ui`) and JetBrains Mono (`mono`), regular, bold, italic and bold italic.
// --------------------------------------------------------------------------
bool load_fonts(sle::Engine& engine)
{
    struct Family
    {
        std::string name;
        std::string file_prefix;
    };
    const std::array families{
        Family{.name = "ui", .file_prefix = "Inter"},
        Family{.name = "mono", .file_prefix = "JetBrainsMono"},
    };

    const std::filesystem::path folder = SIMPLE_LAYOUT_EXAMPLE_FONT_DIR;
    bool is_loaded = true;
    for (const Family& family : families) {
        const auto load = [&](const std::string& face, const sle::FontWeight weight, const sle::FontStyle style) {
            const sle::FontFace font_face{
                .family = family.name,
                .weight = weight,
                .style = style,
            };
            is_loaded = engine.load_font_file(folder / (family.file_prefix + "-" + face + ".ttf"), font_face) && is_loaded;
        };
        load("Regular", sle::FontWeight::Regular, sle::FontStyle::Normal);
        load("Bold", sle::FontWeight::Bold, sle::FontStyle::Normal);
        load("Italic", sle::FontWeight::Regular, sle::FontStyle::Italic);
        load("BoldItalic", sle::FontWeight::Bold, sle::FontStyle::Italic);
    }

    return is_loaded;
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
                       .title = std::string("SimpleLayout rich text ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 1080,
                       .height = 540,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // The tags need the bold and italic faces.
    if (!load_fonts(engine)) {
        return EXIT_FAILURE;
    }
    engine.default_font("ui", 14);

    // State of the host: what is typed, and what it computes from it for the tags.
    const std::string name = "Tom & <Jerry>";
    const std::string query = "lea";
    const double level = 65;
    nlohmann::json data = {
        {"source", "Type <b>here</b>: <key>F1</key>, <link>a link</link>,\n<style color: #c586c0;>a color</style>"},
        {"name", name},
        {"escaped_name", escape_markup(name)},
        {"level", level},
        {"level_color", level_color(level)},
        {"query", query},
        {"tracks", tracks_for(query)},
        {"is_recording", true},
        {"keys", {"C major", "G major <note>1 sharp</note>", "F major <note>1 flat</note>", "C# <badge>7 sharps</badge>"}},
        {"key", 1},
    };

    engine.on("set_text", [&data](const std::string& key, const std::string& text) {
        data[key] = text;
        data["escaped_name"] = escape_markup(data["name"].get<std::string>());
    });
    engine.on("set_level", [&data](const double value) {
        data["level"] = value;
        data["level_color"] = level_color(value);
    });
    engine.on("search", [&data](const std::string& text) {
        data["query"] = text;
        data["tracks"] = tracks_for(text);
    });
    engine.on("set_recording", [&data](const bool is_recording) { data["is_recording"] = is_recording; });
    engine.on("set_key", [&data](const int index) { data["key"] = index; });
    engine.on("log", [](const std::string& text) { fmt::println("{}", text); });

    if (!engine.load_text(kLayout, data, "sle-example-richtext.layout")) {
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
