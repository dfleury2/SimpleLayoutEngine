// Statements inserted in a text and removed from it (source_edit.hpp).
#include <source_edit.hpp>

#include <doctest/doctest.h>

#include <string>

using namespace editor;

namespace {

// --------------------------------------------------------------------------
// Text whose edited statement starts at the first `start`.
// --------------------------------------------------------------------------
struct Text
{
    SourceText source;
    TextRange statement;

    explicit Text(const std::string& text, const std::string& start = "Icon")
        : source("test", text), statement(source.statement(text.find(start)))
    {
    }

    [[nodiscard]] std::string with(const Insertion& insertion) const
    {
        // The inserted statement is where it is said to be.
        const std::string result = edited(source.text(), insertion.edit);
        CHECK_EQ(result.substr(inserted_at({}, insertion), 3), "New");

        return result;
    }

    [[nodiscard]] std::string without() const { return edited(source.text(), remove_statement(source, statement)); }
};

const Fragment kNew{
    .text = "New {\n    a: 1;\n\n}",
    .statement = 0,
};
const Fragment kCommented{
    .text = "// n\nNew {}   // end",
    .statement = 5,
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("edited: several edits, in any order")
{
    const TextEdit insertion{
        .range = {.begin = 2, .end = 2},
        .text = "-",
    };
    const TextEdit removal{
        .range = {.begin = 2, .end = 4},
        .text = "",
    };
    CHECK_EQ(edited("abcdef", std::vector{insertion, removal}), "ab-ef");
    CHECK_EQ(edited("abcdef", std::vector{removal, insertion}), "ab-ef");
}

// --------------------------------------------------------------------------
TEST_CASE("fragment_of: indentation removed, with or without the comments")
{
    const Text text("Row {\n    // home\n    // icon\n    Icon {\n        size: 1px;\n    }   // end\n}");
    CHECK_EQ(fragment_of(text.source, text.statement).text, "Icon {\n    size: 1px;\n}");

    const Fragment commented = commented_fragment_of(text.source, text.statement);
    CHECK_EQ(commented.text, "// home\n// icon\nIcon {\n    size: 1px;\n}   // end");
    CHECK_EQ(commented.text.substr(commented.statement, 4), "Icon");

    // Not alone on its line: without the comment, which is for the whole line.
    const Text inline_text("Row { Icon {} } // row");
    CHECK_EQ(commented_fragment_of(inline_text.source, inline_text.statement).text, "Icon {}");
}

// --------------------------------------------------------------------------
TEST_CASE("insert_before, insert_after: on lines of its own, beside the comments")
{
    const Text text("Row {\n  // home\n  Icon {}   // end\n}");
    CHECK_EQ(text.with(insert_before(text.source, text.statement, kNew)),
             "Row {\n  New {\n      a: 1;\n\n  }\n  // home\n  Icon {}   // end\n}");
    CHECK_EQ(text.with(insert_after(text.source, text.statement, kCommented)),
             "Row {\n  // home\n  Icon {}   // end\n  // n\n  New {}   // end\n}");

    // Line breaks of the text.
    const Text windows("Row {\r\n  Icon {}\r\n}");
    CHECK_EQ(windows.with(insert_after(windows.source, windows.statement, kCommented)),
             "Row {\r\n  Icon {}\r\n  // n\r\n  New {}   // end\r\n}");
}

// --------------------------------------------------------------------------
TEST_CASE("insert_before, insert_after: on the same line, a comment does not hide what follows")
{
    const Text text("Row { Icon {} }");
    const Fragment simple{
        .text = "New {}",
        .statement = 0,
    };
    CHECK_EQ(text.with(insert_before(text.source, text.statement, simple)), "Row { New {} Icon {} }");
    CHECK_EQ(text.with(insert_after(text.source, text.statement, simple)), "Row { Icon {} New {} }");
    CHECK_EQ(text.with(insert_after(text.source, text.statement, kCommented)), "Row { Icon {} // n\nNew {}   // end\n }");
}

// --------------------------------------------------------------------------
TEST_CASE("insert_in_empty: block opened")
{
    const Text text("Row {\n  Icon {}\n}");
    CHECK_EQ(text.with(insert_in_empty(text.source, text.statement, kNew)),
             "Row {\n  Icon {\n      New {\n          a: 1;\n\n      }\n  }\n}");

    const Text open("Row {\n  Icon {   // i\n  }\n}");
    const Fragment simple{
        .text = "New {}",
        .statement = 0,
    };
    CHECK_EQ(open.with(insert_in_empty(open.source, open.statement, simple)), "Row {\n  Icon {   // i\n      New {}\n  }\n}");
}

// --------------------------------------------------------------------------
TEST_CASE("remove_statement: with its comments, one blank line left")
{
    CHECK_EQ(Text("Row {\n    A {}\n    // i\n    Icon {\n    }  // end\n    B {}\n}").without(), "Row {\n    A {}\n    B {}\n}");
    CHECK_EQ(Text("Row {\n    A {}\n\n    Icon {}\n\n    B {}\n}").without(), "Row {\n    A {}\n\n    B {}\n}");
    CHECK_EQ(Text("Row {\n    Icon {}\n\n    B {}\n}").without(), "Row {\n    B {}\n}");
    CHECK_EQ(Text("Row {\n    A {}\n\n    Icon {}\n}").without(), "Row {\n    A {}\n}");
    CHECK_EQ(Text("A {}\n\nIcon {}").without(), "A {}\n\n");
    CHECK_EQ(Text("Row { A {} Icon {} B {} }").without(), "Row { A {} B {} }");
}
