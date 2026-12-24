#pragma once

#include "demo_theme.hpp"

#include <sle/engine.hpp>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Demo host shared by the viewer and the player: fonts, data document, engine loaded with the demo theme.
namespace demo {

// --------------------------------------------------------------------------
struct HostOptions
{
    std::filesystem::path input;   // .layout file
    std::filesystem::path data;    // JSON document; default: <file>.json next to the .layout
    std::string root;              // drawn node; default: root of the file
    float font_zoom = 1.0f;
    std::filesystem::path fonts_dir;
    std::vector<std::string> fonts;     // family=file.ttf
    std::vector<std::string> actions;   // name or name:types (register_action)
    bool strict = false;                // also fails on drawing warnings
};

// --------------------------------------------------------------------------
// Directory of the executable, to find the fonts installed next to it (bin/fonts).
// --------------------------------------------------------------------------
std::filesystem::path executable_dir(const char* argv0);

// --------------------------------------------------------------------------
// Data document of the layout: `data`, otherwise <file>.json next to the .layout, which may not exist.
// --------------------------------------------------------------------------
std::filesystem::path data_path(const HostOptions& opt);

// --------------------------------------------------------------------------
// Faces: `--font family[:face]=file` first (face: regular, bold, italic, bold-italic or fallback), then the
// families of the demo not given that way, looked up in `fonts_dir`, next to the executable (fonts/) then in the
// sources (tests/data/fonts): "ui" = Inter, "mono" = JetBrains Mono, four faces each (Regular, Bold, Italic,
// BoldItalic). "ui" comes first. Throws std::runtime_error if no font is found.
// --------------------------------------------------------------------------
std::vector<LoadedFont> load_fonts(const HostOptions& opt, const std::filesystem::path& exe_dir);

// --------------------------------------------------------------------------
// Log of the engine of the demo: diagnostics on the standard error, the standard output being for the results of the
// programs, and kept since the last loading, for the panels of the editor.
// --------------------------------------------------------------------------
class DemoLog final : public sle::LogReporter
{
  public:
    void report(const sle::Diagnostic& diagnostic) override;
    void clear() { diagnostics_.clear(); }

    [[nodiscard]] const std::vector<sle::Diagnostic>& diagnostics() const { return diagnostics_; }

    // The program must fail: an error, or a warning too if `strict`.
    [[nodiscard]] bool failed(bool strict) const;

  private:
    std::vector<sle::Diagnostic> diagnostics_;
};

// --------------------------------------------------------------------------
// Engine, with the colors, fonts, icons and actions of the demo, and data; reloads on request.
// --------------------------------------------------------------------------
class Host
{
  public:
    Host(const HostOptions& opt, std::vector<LoadedFont> fonts);

    // Loads the .layout and the data document; on failure, keeps the previous state. The engine stays the
    // same: it can be reloaded from its loop (Engine::run_loop).
    bool load();

    // Static drawing in `area`; returns false if a diagnostic since the last loading must cause
    // a failure.
    bool draw(sle::Painter& painter, const sle::Rect& area, float scale);

    // Interactive Dear ImGui frame (Engine::frame: input, drawing, actions); returns false if a diagnostic
    // since the last loading must cause a failure. Without `input`, the layout ignores the pointer and the
    // keyboard. `preview`: node drawn in a state.
    bool frame(float scale, bool in_window, bool input = true, const sle::StatePreview& preview = {});

    // Window and loop of the engine (Engine::backend, run_loop, quit).
    sle::Engine& engine() { return engine_; }

    // Diagnostics since the last loading, included.
    const std::vector<sle::Diagnostic>& diagnostics() const { return log_->diagnostics(); }

    // Rectangles computed by the last draw (empty before the first one).
    std::span<const sle::LayoutBox> boxes() const;

    void dump() const;

    const std::vector<LoadedFont>& fonts() const { return fonts_; }
    nlohmann::json& data() { return data_; }

    // Text of the data document for the next loadings, instead of that of its file; none: that of the file. An empty
    // one: no data document.
    void set_unsaved_data(std::optional<std::string> text) { unsaved_data_ = std::move(text); }

  private:
    const HostOptions& opt_;
    std::vector<LoadedFont> fonts_;
    std::shared_ptr<DemoLog> log_ = std::make_shared<DemoLog>();
    sle::Engine engine_;
    nlohmann::json data_;
    std::optional<std::string> unsaved_data_;
};

}   // namespace demo
