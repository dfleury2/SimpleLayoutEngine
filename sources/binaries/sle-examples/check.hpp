// Option --check of the examples (ctest, tests check-sle-example-*): the example registers its actions and loads its
// layout as usual, then draws the screen shown at start once, in its initial state, to SVG, without a window, and
// stops. It fails on any diagnostic: error on loading, warning on loading or when drawing. Interactions and the states
// they lead to are not drawn.
#pragma once

#include <sle/engine.hpp>
#include <sle/painter_svg.hpp>

#include <nlohmann/json.hpp>

#include <memory>
#include <sstream>
#include <string>

namespace sle_example {

// --------------------------------------------------------------------------
// True if --check is one of the arguments.
// --------------------------------------------------------------------------
inline bool check_requested(const int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        if (argv[i] == std::string("--check")) {
            return true;
        }
    }
    return false;
}

// --------------------------------------------------------------------------
// Log of the check: diagnostics on the standard output, as by default, and whether there was one.
// --------------------------------------------------------------------------
class CheckLog final : public sle::LogReporter
{
  public:
    void report(const sle::Diagnostic& diagnostic) override
    {
        empty_ = false;
        LogReporter::report(diagnostic);
    }
    [[nodiscard]] bool empty() const { return empty_; }

  private:
    bool empty_ = true;
};

// --------------------------------------------------------------------------
// Draws the screen shown by `engine` once in an SVG of 800 × 600. True if there is no diagnostic.
// --------------------------------------------------------------------------
inline bool check(sle::Engine& engine, const nlohmann::json& data = nlohmann::json::object())
{
    const auto log = std::make_shared<CheckLog>();
    engine.log_reporter(log);

    std::ostringstream out;
    sle::SvgPainter painter(out, {800, 600}, {});
    engine.draw("", {0, 0, 800, 600}, data, painter);
    painter.finish();

    return log->empty();
}

}   // namespace sle_example
