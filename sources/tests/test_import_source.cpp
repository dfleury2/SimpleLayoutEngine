// Unit tests of internal/import_source.hpp: keys of the memory tree and places of the loaded files.
#include <sle/internal/import_source.hpp>

#include <doctest/doctest.h>

#include <string>

using namespace sle;

TEST_SUITE("import_source")
{
    // ----------------------------------------------------------------------
    TEST_CASE("memory_key: relative path normalized, with '/'")
    {
        CHECK_EQ(memory_key("main.layout"), "main.layout");
        CHECK_EQ(memory_key("shared/theme.layout"), "shared/theme.layout");
        CHECK_EQ(memory_key("shared/../main.layout"), "main.layout");
        CHECK_EQ(memory_key("./shared/./theme.layout"), "shared/theme.layout");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("memory_key: none for an empty path, the root, an absolute path or one above the root")
    {
        CHECK_FALSE(memory_key("").has_value());
        CHECK_FALSE(memory_key(".").has_value());
        CHECK_FALSE(memory_key("shared/..").has_value());
        CHECK_FALSE(memory_key("../main.layout").has_value());
        CHECK_FALSE(memory_key("/main.layout").has_value());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("SourceLocation::key: memory place or path")
    {
        const SourceLocation memory{
            .memory = true,
            .path = "shared/theme.layout",
        };
        const SourceLocation disk{
            .memory = false,
            .path = "folder/main.layout",
        };
        CHECK_EQ(memory_place("main.layout"), "memory:main.layout");
        CHECK_EQ(memory.key(), "memory:shared/theme.layout");
        CHECK_EQ(disk.key(), "folder/main.layout");
    }
}
