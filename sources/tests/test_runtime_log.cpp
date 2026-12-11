// Unit tests of internal/runtime_log.hpp: diagnostics once per cause.
#include <sle/internal/runtime_log.hpp>

#include <doctest/doctest.h>

using namespace sle;

TEST_SUITE("runtime_log")
{
    // ----------------------------------------------------------------------
    TEST_CASE("RuntimeLog: once per cause, cleared by take()")
    {
        RuntimeLog log;
        const ast::Pos p{"a.layout", 3, 4};
        log.warn(p, "absent");
        log.warn(p, "absent");
        log.warn(p, "other");
        log.warn({"a.layout", 5, 1}, "absent");
        auto d = log.take();
        REQUIRE_EQ(d.size(), 3);
        CHECK_EQ(d[0].severity, Diagnostic::Severity::Warning);
        CHECK_EQ(d[0].line, 3);
        CHECK(log.take().empty());
        log.warn(p, "absent");   // already seen: still ignored after take()
        CHECK(log.take().empty());
    }
}
