// Diagnostics of an Engine (log_reporter.hpp): text, standard output by default, class of the host, what is reported and
// when.
#include "recording_log.hpp"

#include <sle/engine.hpp>
#include <sle/painter_svg.hpp>

#include <doctest/doctest.h>

#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Standard output kept in a text during the life of the object.
// --------------------------------------------------------------------------
class CapturedOutput
{
  public:
    CapturedOutput() : previous_(std::cout.rdbuf(text_.rdbuf())) {}
    ~CapturedOutput() { std::cout.rdbuf(previous_); }
    CapturedOutput(const CapturedOutput&) = delete;
    CapturedOutput& operator=(const CapturedOutput&) = delete;

    [[nodiscard]] std::string text() const { return text_.str(); }

  private:
    std::ostringstream text_;
    std::streambuf* previous_;
};

// --------------------------------------------------------------------------
// Static drawing of the root `id`.
// --------------------------------------------------------------------------
void draw(Engine& engine, const std::string& id = {})
{
    std::ostringstream out;
    SvgPainter painter(out, {100, 100}, {});
    engine.draw(id, {0, 0, 100, 100}, nlohmann::json::object(), painter);
}

// Reads a variable that the data does not have: a warning when drawing.
const std::string kMissingVariable = "Row #main { visible: $shown; }";
const std::string kWarning = "a.layout:1:22: warning: variable not found: $shown\n";

}   // namespace

TEST_SUITE("log_reporter")
{
    // ----------------------------------------------------------------------
    TEST_CASE("Diagnostic::to_string: with a position, with a file only, alone")
    {
        Diagnostic diagnostic{
            .severity = Diagnostic::Severity::Error,
            .file = "a.layout",
            .line = 3,
            .column = 7,
            .message = "';' expected",
        };
        CHECK_EQ(diagnostic.to_string(), "a.layout:3:7: error: ';' expected");

        diagnostic.line = 0;
        diagnostic.severity = Diagnostic::Severity::Warning;
        CHECK_EQ(diagnostic.to_string(), "a.layout: warning: ';' expected");

        diagnostic.file.clear();
        CHECK_EQ(diagnostic.to_string(), "warning: ';' expected");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Engine without a log: standard output")
    {
        const CapturedOutput output;
        Engine engine;
        CHECK_FALSE(engine.load_file("missing.layout"));
        CHECK_EQ(output.text(), "missing.layout: error: file not found\n");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("log of the host: nothing on the standard output")
    {
        const CapturedOutput output;
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        CHECK_FALSE(engine.load_file("missing.layout"));
        CHECK_EQ(log->take_text(), "missing.layout: error: file not found\n");
        CHECK_EQ(output.text(), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("call that fails: reported on each call")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        for (int call = 0; call < 2; ++call) {
            CHECK_FALSE(engine.show("nowhere"));
            CHECK_EQ(log->take_text(), "error: show: node #nowhere not found\n");
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("drawing: reported once, again after a loading")
    {
        const auto log = std::make_shared<test::RecordingLog>();
        Engine engine({}, log);
        for (int loading = 0; loading < 2; ++loading) {
            REQUIRE(engine.load_text(kMissingVariable, "a.layout"));
            CHECK_EQ(log->take_text(), "");

            draw(engine);
            CHECK_EQ(log->take_text(), kWarning);
            draw(engine);
            CHECK_EQ(log->take_text(), "");
        }

        // An error that prevents the drawing too.
        draw(engine, "nowhere");
        CHECK_EQ(log->take_text(), "error: node #nowhere not found\n");
        draw(engine, "nowhere");
        CHECK_EQ(log->take_text(), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("Engine::log_reporter: the new log receives the errors of the drawing again")
    {
        const auto first = std::make_shared<test::RecordingLog>();
        Engine engine({}, first);
        REQUIRE(engine.load_text(kMissingVariable, "a.layout"));
        draw(engine);
        CHECK_EQ(first->take_text(), kWarning);

        const auto second = std::make_shared<test::RecordingLog>();
        engine.log_reporter(second);
        draw(engine);
        CHECK_EQ(first->take_text(), "");
        CHECK_EQ(second->take_text(), kWarning);

        // Null: the standard output.
        const CapturedOutput output;
        engine.log_reporter(nullptr);
        draw(engine);
        CHECK_EQ(output.text(), kWarning);
    }
}
