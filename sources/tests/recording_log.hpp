#pragma once

// Log of an Engine that keeps the diagnostics, for the tests.
#include <sle/log_reporter.hpp>

#include <string>
#include <utility>
#include <vector>

namespace sle::test {

// --------------------------------------------------------------------------
class RecordingLog final : public LogReporter
{
  public:
    void report(const Diagnostic& diagnostic) override { diagnostics_.push_back(diagnostic); }

    // Diagnostics since the previous call of take() or take_text().
    std::vector<Diagnostic> take() { return std::exchange(diagnostics_, {}); }

    // The same, one per line.
    std::string take_text()
    {
        std::string lines;
        for (const Diagnostic& diagnostic : take()) {
            lines += diagnostic.to_string() + "\n";
        }

        return lines;
    }

  private:
    std::vector<Diagnostic> diagnostics_;
};

}   // namespace sle::test
