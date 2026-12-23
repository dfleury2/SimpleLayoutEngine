#include "demo_host.hpp"

#include <sle/internal/path_text.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace demo {

namespace {

// --------------------------------------------------------------------------
// Data document: --data, otherwise <file>.json next to the .layout if it exists, otherwise nothing.
// --------------------------------------------------------------------------
std::optional<nlohmann::json> load_data(const HostOptions& opt, const std::optional<std::string>& unsaved)
{
    const fs::path path = data_path(opt);
    if (!unsaved && opt.data.empty() && !fs::exists(path)) {
        return std::nullopt;
    }
    if (unsaved && unsaved->empty()) {
        return std::nullopt;
    }
    nlohmann::json data;
    if (unsaved) {
        data = nlohmann::json::parse(*unsaved);
    }
    else {
        std::ifstream in(path);
        if (!in)
            throw std::runtime_error(fmt::format("unreadable data: {}", sle::to_utf8(path)));
        data = nlohmann::json::parse(in);
    }
    if (!data.is_object())
        throw std::runtime_error(fmt::format("{}: the data document must be a JSON object", sle::to_utf8(path)));
    return data;
}

// --------------------------------------------------------------------------
// Diagnostics on the standard error, only once each (`printed`); returns true if the program must fail
// (error, or warning in strict mode).
// --------------------------------------------------------------------------
bool report(const sle::Engine& engine, bool strict, std::unordered_set<std::string>& printed)
{
    bool fail = false;
    for (const auto& d : engine.diagnostics()) {
        const std::string text = d.to_string();
        if (printed.insert(text).second) {
            fmt::println(stderr, "{}", text);
        }
        fail = fail || d.severity == sle::Diagnostic::Severity::Error || strict;
    }
    return fail;
}

}   // namespace

// --------------------------------------------------------------------------
fs::path executable_dir(const char* argv0)
{
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), DWORD(buffer.size()));
    if (n > 0 && n < buffer.size()) {
        buffer.resize(n);
        return fs::path(buffer).parent_path();
    }
#endif
    std::error_code ec;
    const fs::path p = fs::weakly_canonical(fs::path(argv0), ec);
    return ec ? fs::current_path() : p.parent_path();
}

// --------------------------------------------------------------------------
fs::path data_path(const HostOptions& opt)
{
    if (!opt.data.empty()) {
        return opt.data;
    }
    fs::path side = opt.input;
    side.replace_extension(".json");

    return side;
}

// --------------------------------------------------------------------------
std::vector<LoadedFont> load_fonts(const HostOptions& opt, const fs::path& exe_dir)
{
    using sle::FontStyle;
    using sle::FontWeight;
    std::vector<LoadedFont> fonts;
    for (const auto& spec : opt.fonts) {
        const auto eq = spec.find('=');
        if (eq == std::string::npos || eq == 0) {
            throw std::runtime_error(fmt::format("--font expects family[:face]=file: {}", spec));
        }
        const std::string name = spec.substr(0, eq);
        const auto colon = name.find(':');
        const std::string face = colon == std::string::npos ? "regular" : name.substr(colon + 1);
        sle::FontFace f{.family = name.substr(0, colon)};
        if (face == "bold" || face == "bold-italic") {
            f.weight = FontWeight::Bold;
        }
        if (face == "italic" || face == "bold-italic") {
            f.style = FontStyle::Italic;
        }
        f.fallback = face == "fallback";
        if (face != "regular" && face != "bold" && face != "italic" && face != "bold-italic" && face != "fallback") {
            throw std::runtime_error(fmt::format("--font: unknown face '{}' (regular, bold, italic, bold-italic, fallback)", face));
        }
        fonts.push_back({std::move(f), sle::FontFile::load(sle::path_from_utf8(spec.substr(eq + 1)))});
    }

    // Families of the demo not given by --font, from the first folder that has their regular face.
    std::vector<fs::path> dirs;
    if (!opt.fonts_dir.empty()) {
        dirs.push_back(opt.fonts_dir);
    }
    dirs.push_back(exe_dir / "fonts");
#ifdef SIMPLE_LAYOUT_DEMO_FONT_DIR
    dirs.push_back(fs::path(SIMPLE_LAYOUT_DEMO_FONT_DIR));
#endif
    struct Face
    {
        const char* suffix;
        FontWeight weight;
        FontStyle style;
    };
    static constexpr Face faces[] = {
        {"Regular", FontWeight::Regular, FontStyle::Normal},
        {"Bold", FontWeight::Bold, FontStyle::Normal},
        {"Italic", FontWeight::Regular, FontStyle::Italic},
        {"BoldItalic", FontWeight::Bold, FontStyle::Italic},
    };
    std::vector<LoadedFont> found;
    for (const auto& [family, prefix] : {std::pair{"ui", "Inter"}, std::pair{"mono", "JetBrainsMono"}}) {
        if (std::ranges::any_of(fonts, [&](const LoadedFont& f) { return f.face.family == family; })) {
            continue;
        }
        for (const auto& d : dirs) {
            if (!fs::exists(d / fmt::format("{}-Regular.ttf", prefix))) {
                continue;
            }
            for (const Face& face : faces) {
                const fs::path p = d / fmt::format("{}-{}.ttf", prefix, face.suffix);
                if (fs::exists(p)) {
                    found.push_back({{.family = family, .weight = face.weight, .style = face.style}, sle::FontFile::load(p)});
                }
            }
            break;
        }
    }
    fonts.insert(fonts.begin(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    if (fonts.empty()) {
        throw std::runtime_error("no font found: pass --fonts <directory containing Inter-Regular.ttf> or --font ui=<file>");
    }
    std::ranges::stable_partition(fonts, [](const LoadedFont& f) { return f.face.family == "ui"; });
    return fonts;
}

// --------------------------------------------------------------------------
Host::Host(const HostOptions& opt, std::vector<LoadedFont> fonts) : opt_(opt), fonts_(std::move(fonts)), engine_(colors())
{
    register_theme(engine_, fonts_);
    for (const auto& a : opt_.actions) {
        register_action(engine_, a);
    }
}

// --------------------------------------------------------------------------
bool Host::load()
{
    std::optional<nlohmann::json> data = load_data(opt_, unsaved_data_);
    // With a document, strict mode: a missing variable or field is an error on loading.
    const bool ok = data ? engine_.load_file(opt_.input, *data) : engine_.load_file(opt_.input);
    printed_.clear();
    if (report(engine_, false, printed_) || !ok) {
        return false;
    }
    data_ = data ? std::move(*data) : nlohmann::json::object();
    return true;
}

// --------------------------------------------------------------------------
bool Host::draw(sle::Painter& painter, const sle::Rect& area, float scale)
{
    sle::DrawOptions options;
    options.scale = scale;
    options.font_scale = opt_.font_zoom;
    engine_.draw(opt_.root, area, data_, painter, options);
    return !report(engine_, opt_.strict, printed_);
}

// --------------------------------------------------------------------------
bool Host::frame(float scale, bool in_window, bool input, const sle::StatePreview& preview)
{
    sle::FrameOptions options;
    options.draw.scale = scale;
    options.draw.font_scale = opt_.font_zoom;
    options.draw.preview = preview;
    options.in_window = in_window;
    options.input = input;
    engine_.frame(opt_.root, data_, options);
    return !report(engine_, opt_.strict, printed_);   // drawing, then arguments rejected on the call
}

// --------------------------------------------------------------------------
std::span<const sle::LayoutBox> Host::boxes() const
{
    return engine_.boxes();
}

// --------------------------------------------------------------------------
void Host::dump() const
{
    for (const auto& b : boxes())
        std::printf("%*s%s %s [%g %g %g %g] %s\n", b.depth * 2, "", b.type.c_str(), b.path.c_str(), b.rect.x, b.rect.y, b.rect.w, b.rect.h,
                    b.source.c_str());
}

}   // namespace demo
