// Lines, positions and statements of a text of the editor (source_text.hpp).
#include <source_text.hpp>

#include <doctest/doctest.h>

#include <ostream>   // string_view written by doctest
#include <string>

using editor::SourceText;

namespace {

// --------------------------------------------------------------------------
// Text of the statement that starts at the first `start` of `text`.
// --------------------------------------------------------------------------
std::string statement(const std::string& text, const std::string& start)
{
    const SourceText source("test", text);
    const auto range = source.statement(text.find(start));

    return text.substr(range.begin, range.end - range.begin);
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("SourceText: lines, with both line breaks")
{
    const SourceText source("test", "one\r\ntwo\n\nlast");
    REQUIRE_EQ(source.line_count(), 4);
    CHECK_EQ(source.line_text(1), "one");
    CHECK_EQ(source.line_text(2), "two");
    CHECK_EQ(source.line_text(3), "");
    CHECK_EQ(source.line_text(4), "last");
    CHECK_EQ(source.line_text(0), "");
    CHECK_EQ(source.line_text(5), "");

    CHECK_EQ(SourceText("empty", "").line_count(), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("SourceText: offset, a column counts characters")
{
    const SourceText source("test", "ab\n\"é\" x");
    CHECK_EQ(source.offset(1, 1), 0);
    CHECK_EQ(source.offset(2, 1), 3);
    CHECK_EQ(source.offset(2, 5), 8);    // x, after the two bytes of é
    CHECK_EQ(source.offset(1, 50), 2);   // end of the line
}

// --------------------------------------------------------------------------
TEST_CASE("SourceText: statement, up to its closing brace or its semicolon")
{
    CHECK_EQ(statement("Row { Label { text: \"a\"; } } Row {}", "Row"), "Row { Label { text: \"a\"; } }");
    CHECK_EQ(statement("Row { Label { text: \"a\"; } width: 1px; }", "Label"), "Label { text: \"a\"; }");
    CHECK_EQ(statement("Row { Label #title; width: 1px; }", "Label"), "Label #title;");

    // Braces of the strings and of the comments.
    CHECK_EQ(statement("Label { text: \"}{x}\\\"}\"; } Row {}", "Label"), "Label { text: \"}{x}\\\"}\"; }");
    CHECK_EQ(statement("Row { // }\n } Row {}", "Row"), "Row { // }\n }");

    // Not closed.
    CHECK_EQ(statement("Row { Label {", "Row"), "Row { Label {");
    CHECK_EQ(statement("Label { text: \"a\\", "Label"), "Label { text: \"a\\");
}

// --------------------------------------------------------------------------
TEST_CASE("SourceText: line of a byte")
{
    const SourceText source("test", "ab\n\ncd");
    CHECK_EQ(source.line_of(0), 1);
    CHECK_EQ(source.line_of(2), 1);   // the line break ends its line
    CHECK_EQ(source.line_of(3), 2);
    CHECK_EQ(source.line_of(4), 3);
    CHECK_EQ(source.line_of(50), 3);
}
