#pragma once

#include <string>

// Where an Engine reports its errors and its warnings.
namespace sle {

// --------------------------------------------------------------------------
// Diagnostic: "file:line:column: message".
// --------------------------------------------------------------------------
struct Diagnostic
{
    enum class Severity { Error, Warning };
    Severity severity = Severity::Error;
    std::string file;
    int line = 0;
    int column = 0;
    std::string message;

    [[nodiscard]] std::string to_string() const;
};

// --------------------------------------------------------------------------
// Receives the diagnostics of an Engine, one by one, as soon as they are known. This class writes them on the standard
// output; a host derives from it to send them elsewhere (logging library, file, database…) and gives its object to the
// constructor of the Engine. An object may be shared by several engines.
// --------------------------------------------------------------------------
class LogReporter
{
  public:
    LogReporter() = default;
    virtual ~LogReporter() = default;
    LogReporter(const LogReporter&) = delete;
    LogReporter& operator=(const LogReporter&) = delete;

    // Called in the thread of the engine, during the call that causes the diagnostic: it must not call the engine.
    virtual void report(const Diagnostic& diagnostic);
};

}   // namespace sle
