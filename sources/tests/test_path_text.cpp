// Unit tests of internal/path_text.hpp: paths from and to UTF-8, whatever the code page of the system.
#include <sle/internal/path_text.hpp>

#include <doctest/doctest.h>

#include <filesystem>
#include <string>

using namespace sle;

TEST_SUITE("path_text")
{
    // ----------------------------------------------------------------------
    TEST_CASE("to_utf8, path_from_utf8: accents, and characters out of the code pages")
    {
        const std::filesystem::path path(u8"\u00e9cran/\u65e5\u672c.layout");
        const std::string text = "\xC3\xA9"
                                 "cran/\xE6\x97\xA5\xE6\x9C\xAC.layout";
        CHECK_EQ(to_generic_utf8(path), text);
        CHECK(path_from_utf8(text) == path);
        CHECK_EQ(to_utf8(path.filename()), "\xE6\x97\xA5\xE6\x9C\xAC.layout");
        CHECK(path_from_utf8("").empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("to_utf8: separators of the system")
    {
        const std::filesystem::path path = std::filesystem::path("a") / "b";
        const std::string separator(1, static_cast<char>(std::filesystem::path::preferred_separator));
        CHECK_EQ(to_utf8(path), "a" + separator + "b");
        CHECK_EQ(to_generic_utf8(path), "a/b");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("path_from_utf8: invalid text, without an exception")
    {
        CHECK_FALSE(path_from_utf8("a\xE9.layout").empty());
        CHECK_EQ(path_from_utf8("a\xE9.layout").extension(), ".layout");
    }
}
