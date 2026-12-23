// sle-bench: time per frame of .layout files, with the demo theme and actions. For each file: loading
// (Engine::load_file), interactive frame (Engine::frame, Dear ImGui context without window), then the split of a
// static frame into its three stages (build_tree, layout_tree, draw_tree, internal API). Launched by
// scripts/bench.py, or by hand.
#include "demo_host.hpp"
#include "demo_theme.hpp"

#include <sle/internal/builder.hpp>
#include <sle/internal/parser.hpp>
#include <sle/internal/path_text.hpp>
#include <sle/internal/program.hpp>
#include <sle/internal/renderer.hpp>

#include <sle/engine.hpp>
#include <sle/painter.hpp>

#include <CLI/CLI.hpp>
#include <fmt/format.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;

// --------------------------------------------------------------------------
// Output without effect: only the engine is measured.
// --------------------------------------------------------------------------
class NullPainter final : public sle::Painter
{
  public:
    void rect(const sle::Rect&, const sle::Fill&, const sle::Stroke&, const sle::Corners&) override {}
    void circle(sle::Vec2, float, const sle::Fill&, const sle::Stroke&) override {}
    void path(std::span<const sle::PathCmd>, const sle::Fill&, const sle::Stroke&) override {}
    void text(sle::Vec2, const sle::Font&, sle::Color, std::string_view) override {}
    void image(const sle::ImageFile&, const sle::ImageFill&) override {}
    void push_clip(const sle::Rect&) override {}
    void pop_clip() override {}
};

// --------------------------------------------------------------------------
struct Options
{
    std::vector<fs::path> inputs;   // .layout files or directories
    int frames = 200;
    float width = 1280, height = 800;
    bool csv = false;
};

// --------------------------------------------------------------------------
// Measures of a file, in milliseconds; negative: not measured.
// --------------------------------------------------------------------------
struct Result
{
    std::string file;
    std::size_t nodes = 0;
    double load = -1, frame = -1, build = -1, layout = -1, draw = -1;
};

// --------------------------------------------------------------------------
double ms(Clock::duration d)
{
    return std::chrono::duration<double, std::milli>(d).count();
}

// --------------------------------------------------------------------------
std::string read_file(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// --------------------------------------------------------------------------
// Data document <file>.json next to the .layout, if it exists.
// --------------------------------------------------------------------------
std::optional<nlohmann::json> load_data(const fs::path& layout)
{
    fs::path json = layout;
    json.replace_extension(".json");
    if (!fs::exists(json)) {
        return std::nullopt;
    }
    std::ifstream in(json);
    return nlohmann::json::parse(in);
}

// --------------------------------------------------------------------------
// File and its imports, main file first, each one once (like Engine::load_file, without the diagnostics of a
// circular import, already reported by the loading).
// --------------------------------------------------------------------------
bool read_documents(const fs::path& path, std::vector<sle::ast::Document>& docs, std::set<fs::path>& done,
                    std::vector<sle::Diagnostic>& diagnostics)
{
    sle::ast::Document doc;
    if (!sle::parse_document(read_file(path), sle::to_utf8(path.filename()), doc, diagnostics)) {
        return false;
    }
    std::vector<fs::path> imports;
    for (const auto& st : doc.statements) {
        if (const auto* imp = std::get_if<sle::ast::Import>(&st)) {
            imports.push_back(fs::weakly_canonical(path.parent_path() / sle::path_from_utf8(imp->path)));
        }
    }
    docs.push_back(std::move(doc));
    for (const auto& target : imports) {
        if (done.insert(target).second && !read_documents(target, docs, done, diagnostics)) {
            return false;
        }
    }
    return true;
}

// --------------------------------------------------------------------------
std::size_t count_nodes(const sle::Widget& w)
{
    std::size_t n = 1;
    for (const auto& c : w.children) {
        n += count_nodes(c);
    }
    for (const auto& f : w.floating) {
        n += count_nodes(f);
    }
    return n;
}

// --------------------------------------------------------------------------
// Loading then interactive frames, through the public API.
// --------------------------------------------------------------------------
bool measure_engine(const fs::path& path, const std::optional<nlohmann::json>& data, const std::vector<demo::LoadedFont>& fonts,
                    const Options& opt, Result& r)
{
    sle::Engine engine(demo::colors());
    demo::register_theme(engine, fonts);
    constexpr int loads = 5;
    const auto t0 = Clock::now();
    for (int i = 0; i < loads; ++i) {
        const bool ok = data ? engine.load_file(path, *data) : engine.load_file(path);
        if (!ok) {
            for (const auto& d : engine.diagnostics()) {
                fmt::println(stderr, "{}", d.to_string());
            }
            return false;
        }
    }
    r.load = ms(Clock::now() - t0) / loads;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {opt.width, opt.height};
    io.DeltaTime = 1.0f / 60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.MousePos = {opt.width / 3, opt.height / 3};
    const nlohmann::json empty = nlohmann::json::object();
    Clock::time_point start;
    for (int i = 0; i < 10 + opt.frames; ++i) {
        if (i == 10) {
            start = Clock::now();
        }
        ImGui::NewFrame();
        engine.frame({}, data ? *data : empty);
        ImGui::Render();
    }
    r.frame = ms(Clock::now() - start) / opt.frames;
    ImGui::DestroyContext();
    return true;
}

// --------------------------------------------------------------------------
// Static frame split into its stages, through the internal API.
// --------------------------------------------------------------------------
bool measure_stages(const fs::path& path, const std::optional<nlohmann::json>& data, const std::vector<demo::LoadedFont>& fonts,
                    const Options& opt, Result& r)
{
    const sle::Assets assets = demo::assets(fonts);
    sle::Actions actions;
    for (auto& [name, spec] : demo::actions()) {
        actions.emplace(name, std::move(spec));
    }

    std::vector<sle::Diagnostic> diagnostics;
    std::vector<sle::ast::Document> docs;
    std::set<fs::path> done{fs::weakly_canonical(path)};
    sle::Program program;
    if (!read_documents(path, docs, done, diagnostics) ||
        !sle::load_program(docs, assets, actions, sle::builtin_registry(), data ? sle::StrictData(*data) : sle::StrictData{}, program,
                           diagnostics) ||
        program.roots.empty()) {
        for (const auto& d : diagnostics) {
            fmt::println(stderr, "{}", d.to_string());
        }
        return false;
    }
    const auto& root = program.nodes.at(program.roots.front());
    const nlohmann::json empty = nlohmann::json::object();
    const sle::DrawOptions options;
    NullPainter painter;
    Clock::duration build{}, layout{}, draw{};
    const int n = std::max(1, opt.frames / 4);
    for (int i = 0; i < 2 + n; ++i) {
        sle::RuntimeLog log;
        const sle::FrameContext frame{assets, options, log};
        std::vector<sle::LayoutBox> boxes;
        const auto t0 = Clock::now();
        sle::Widget tree = sle::build_tree(program, root, data ? *data : empty, log);
        sle::link_parents(tree, *program.types);
        sle::choose_tabs(tree, {});
        sle::open_tree_items(tree, {});
        const auto t1 = Clock::now();
        sle::layout_tree(tree, {0, 0, opt.width, opt.height}, frame);
        const auto t2 = Clock::now();
        sle::draw_tree(tree, frame, painter, boxes);
        const auto t3 = Clock::now();
        if (i >= 2) {   // the first ones warm the caches
            build += t1 - t0;
            layout += t2 - t1;
            draw += t3 - t2;
        }
        r.nodes = count_nodes(tree);
    }
    r.build = ms(build) / n;
    r.layout = ms(layout) / n;
    r.draw = ms(draw) / n;
    return true;
}

// --------------------------------------------------------------------------
std::string cell(double v, int precision)
{
    return v < 0 ? std::string("-") : fmt::format("{:.{}f}", v, precision);
}

// --------------------------------------------------------------------------
void print(const Result& r, bool csv)
{
    const double per_node = r.frame >= 0 && r.nodes > 0 ? r.frame * 1000 / double(r.nodes) : -1;
    if (csv) {
        fmt::print("{},{},{},{},{},{},{},{}\n", r.file, r.nodes, cell(r.load, 3), cell(r.frame, 4), cell(r.build, 4), cell(r.layout, 4),
                   cell(r.draw, 4), cell(per_node, 2));
    }
    else {
        fmt::print("{:<26} {:>7} {:>9} {:>9} {:>9} {:>9} {:>9} {:>8}\n", r.file, r.nodes, cell(r.load, 2), cell(r.frame, 3),
                   cell(r.build, 3), cell(r.layout, 3), cell(r.draw, 3), cell(per_node, 2));
    }
    std::fflush(stdout);
}

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    Options opt;
    std::string size = "1280x800";
    CLI::App app{"SimpleLayout bench: time per frame of .layout files (demo theme, <name>.json data if present)", "sle-bench"};
    app.add_option("inputs", opt.inputs, ".layout files, or directories whose .layout files are measured")->required();
    app.add_option("-n,--frames", opt.frames, "Measured interactive frames per file")->capture_default_str();
    app.add_option("-s,--size", size, "Size of the drawing rectangle in px, WIDTHxHEIGHT")->capture_default_str();
    app.add_flag("--csv", opt.csv, "CSV output, without header line");
    argv = app.ensure_utf8(argv);   // paths with any character, on Windows too
    CLI11_PARSE(app, argc, argv);
    if (std::sscanf(size.c_str(), "%fx%f", &opt.width, &opt.height) != 2) {
        fmt::println(stderr, "invalid size: {}", size);
        return 2;
    }

    std::vector<fs::path> files;
    for (const auto& input : opt.inputs) {
        if (fs::is_directory(input)) {
            std::vector<fs::path> in_dir;
            for (const auto& e : fs::directory_iterator(input)) {
                if (e.path().extension() == ".layout") {
                    in_dir.push_back(e.path());
                }
            }
            std::ranges::sort(in_dir);
            files.insert(files.end(), in_dir.begin(), in_dir.end());
        }
        else {
            files.push_back(input);
        }
    }

    const auto fonts = demo::load_fonts(demo::HostOptions{}, demo::executable_dir(argv[0]));
    if (!opt.csv) {
        fmt::print("{:<26} {:>7} {:>9} {:>9} {:>9} {:>9} {:>9} {:>8}\n", "file", "nodes", "load ms", "frame ms", "build ms", "layout ms",
                   "draw ms", "us/node");
    }
    int failures = 0;
    for (const auto& path : files) {
        Result r;
        r.file = sle::to_utf8(path.filename());
        try {
            const auto data = load_data(path);
            if (!measure_engine(path, data, fonts, opt, r) || !measure_stages(path, data, fonts, opt, r)) {
                ++failures;
                fmt::println(stderr, "{}: not measured", r.file);
                continue;
            }
        }
        catch (const std::exception& e) {
            ++failures;
            fmt::println(stderr, "{}: {}", r.file, e.what());
            continue;
        }
        print(r, opt.csv);
    }
    return failures == 0 ? 0 : 1;
}
