// Styles of a node, used and extracted in the text (style_edit.hpp).
#include <style_edit.hpp>

#include <sle/internal/parser.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace editor;

// --------------------------------------------------------------------------
TEST_CASE("used_styles, with_style: names of the use, those of an expression left")
{
    const auto with = [](const std::string& text, const std::string& name, const bool used) {
        return with_style(SourceText("test", text), {}, name, used);
    };
    CHECK_EQ(with("Row { gap: 1px; }", "a", true), "Row { use a; gap: 1px; }");
    CHECK_EQ(with("Row {}", "a", true), "Row { use a; }");
    CHECK_EQ(with("Row { use a; gap: 1px; use b ($c ? d : null); }", "e", true), "Row { use a; gap: 1px; use b ($c ? d : null) e; }");
    CHECK_EQ(with("Row { use a b c; }", "b", false), "Row { use a c; }");
    CHECK_EQ(with("Row { use a b; }", "a", false), "Row { use b; }");
    CHECK_EQ(with("Row {\n    use a;\n    use b a;\n    gap: 1px;\n}", "a", false), "Row {\n    use b;\n    gap: 1px;\n}");
    CHECK_EQ(with("Row { use b; }", "a", false), "Row { use b; }");

    const SourceText source("test", "Row { use a b; use ($c ? d : null) e; }");
    sle::ast::Document document;
    std::vector<sle::Diagnostic> diagnostics;
    REQUIRE(sle::parse_document(source.text(), "test", document, diagnostics));
    CHECK_EQ(used_styles(block_at(document, source, {}).value()), std::vector<std::string>{"a", "b", "e"});
}

// --------------------------------------------------------------------------
TEST_CASE("extract_style: before the file-level statement, the other properties stay")
{
    const std::string text =
        "$x = 1;\n\n// Page.\nColumn #main {\n    Row #bar {\n        gap: 4px;   // tight\n        padding: 2px 4px;\n"
        "        width: 10px;\n    }\n}\n";
    const auto extracted = extract_style(SourceText("test", text), text.find("Row"), "dense", {"gap", "padding"});
    CHECK_EQ(extracted.text,
             "$x = 1;\n\nstyle dense {\n    gap: 4px;   // tight\n    padding: 2px 4px;\n}\n\n// Page.\nColumn #main {\n    Row #bar {\n"
             "        use dense;\n        width: 10px;\n    }\n}\n");
    CHECK_EQ(extracted.text.substr(extracted.node, 8), "Row #bar");

    // After the styles already used, over which the properties won.
    CHECK_EQ(extract_style(SourceText("test", "Row { use a; gap: 1px; }"), 0, "b", {"gap"}).text.substr(27), "Row { use a b; }");
}

// --------------------------------------------------------------------------
TEST_CASE("is_style_name, is_component_name: neither a keyword nor a type")
{
    CHECK(is_style_name("dense-2"));
    CHECK_FALSE(is_style_name("use"));
    CHECK_FALSE(is_style_name("Card"));
    CHECK_FALSE(is_style_name(""));
    CHECK_FALSE(is_style_name("a {} style b"));
    CHECK(is_component_name("Card"));
    CHECK_FALSE(is_component_name("Row"));
    CHECK_FALSE(is_component_name("card"));
    CHECK_FALSE(is_component_name("My-Card"));
}
