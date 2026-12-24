#include <sle/log_reporter.hpp>

#include <fmt/format.h>

#include <iostream>

namespace sle {

// --------------------------------------------------------------------------
std::string Diagnostic::to_string() const
{
    const char* level = severity == Severity::Error ? "error" : "warning";
    if (file.empty()) {
        return fmt::format("{}: {}", level, message);
    }
    if (line <= 0) {
        return fmt::format("{}: {}: {}", file, level, message);
    }

    return fmt::format("{}:{}:{}: {}: {}", file, line, column, level, message);
}

// --------------------------------------------------------------------------
void LogReporter::report(const Diagnostic& diagnostic)
{
    std::cout << diagnostic.to_string() << std::endl;
}

}   // namespace sle
