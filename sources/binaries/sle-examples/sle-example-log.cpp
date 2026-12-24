// sle-example-log: errors and warnings of the engine received by the host, in a class derived from sle::LogReporter. This
// one writes them on the console, like the default one, and keeps them for a panel of the window. A real application
// would give them to its logging library, a file or a database in the same way.
// Each button causes a diagnostic. Backend chosen by --sdl (default) or --glfw.
//
// Layout: layouts/sle-example-log.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <memory>
#include <string>

#include "check.hpp"
#include "embedded/sle-example-log.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Diagnostics on the console, and kept as the lines of the panel.
// --------------------------------------------------------------------------
class PanelReporter final : public sle::LogReporter
{
  public:
    void report(const sle::Diagnostic& diagnostic) override
    {
        LogReporter::report(diagnostic);
        lines_.push_back({
            {"text", diagnostic.to_string()},
            {"is_error", diagnostic.severity == sle::Diagnostic::Severity::Error},
        });
    }
    void clear() { lines_.clear(); }

    [[nodiscard]] const nlohmann::json& lines() const { return lines_; }

  private:
    nlohmann::json lines_ = nlohmann::json::array();
};

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // The reporter is given to the constructor; the host keeps it to read its lines.
    const auto reporter = std::make_shared<PanelReporter>();
    sle::Engine engine({}, reporter);
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout Log ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 760,
                       .height = 400,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    nlohmann::json data = {
        {"tint", "#4c8df6"},
        {"log", reporter->lines()},
    };
    const auto load = [&] { return engine.load_text(kLayout, data, "sle-example-log.layout"); };

    // Calls that fail: reported on each click. A layout that is rejected leaves the previous one in place.
    engine.on("show_unknown", [&engine] { engine.show("nowhere"); });
    engine.on("load_missing", [&engine] { engine.load_image_file("cover", "missing.png"); });
    engine.on("load_wrong", [&engine] { engine.load_text("Column #main {\n    gap: wide;\n    colour: red;\n}\n", "wrong.layout"); });

    // Wrong value in the data: a warning of the drawing, reported once until the next loading.
    engine.on("set_tint", [&data](const std::string& tint) { data["tint"] = tint; });
    engine.on("reload", [&load] { load(); });

    engine.on("clear", [&reporter] { reporter->clear(); });

    if (!load()) {
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    // The lines are copied between two frames: report() is called during a frame, which reads the data.
    return engine.run_loop([&](const float scale) {
        data["log"] = reporter->lines();
        engine.frame({}, data, {.draw = {.scale = scale}});
    });
}
