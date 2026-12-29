// Unit tests of internal/markup.hpp: tags of a text, their nesting, properties written in `<style …>`, warnings.
#include <sle/internal/markup.hpp>

#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Style sheet with the empty named styles `key` and `big`.
// --------------------------------------------------------------------------
StyleSheet key_and_big()
{
    StyleSheet styles;
    std::vector<Diagnostic> diagnostics;
    for (const char* name : {"key", "big"}) {
        styles.add(
            {
                .pos = {},
                .name = name,
                .body = {},
            },
            diagnostics);
    }

    return styles;
}

// --------------------------------------------------------------------------
Markup parse(const std::string& text)
{
    return parse_markup(text, key_and_big());
}

// --------------------------------------------------------------------------
// Text of the runs, end to end.
// --------------------------------------------------------------------------
std::string shown(const Markup& markup)
{
    std::string text;
    for (const MarkupRun& run : markup.runs) {
        text += run.text;
    }

    return text;
}

using Runs = std::vector<MarkupRun>;
using Warnings = std::vector<std::string>;

}   // namespace

TEST_SUITE("markup")
{
    // ----------------------------------------------------------------------
    TEST_CASE("is_predefined_tag: b, i, u and s")
    {
        for (const char* name : {"b", "i", "u", "s"}) {
            CAPTURE(name);
            CHECK(is_predefined_tag(name));
        }
        CHECK_FALSE(is_predefined_tag("style"));
        CHECK_FALSE(is_predefined_tag("B"));
        CHECK_FALSE(is_predefined_tag(""));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("read_tag: opening, closing, and `<style …>` with its properties")
    {
        const auto open = read_tag("<big-title2>text");
        REQUIRE(open);
        CHECK(open->kind == MarkupToken::Kind::Open);
        CHECK_EQ(open->name, "big-title2");
        CHECK_EQ(open->source, "<big-title2>");
        CHECK_EQ(open->properties, "");

        const auto close = read_tag("</b> text");
        REQUIRE(close);
        CHECK(close->kind == MarkupToken::Kind::Close);
        CHECK_EQ(close->name, "b");

        const auto style = read_tag("<style color: #e04040;>-3 dB</style>");
        REQUIRE(style);
        CHECK(style->kind == MarkupToken::Kind::Open);
        CHECK_EQ(style->name, "style");
        CHECK_EQ(style->properties, " color: #e04040;");
        CHECK_EQ(style->source, "<style color: #e04040;>");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("read_tag: nothing for a '<' that does not start a tag")
    {
        for (const char* text : {"", "b>", "<", "</", "<>", "</>", "< b>", "<b", "<b >", "<b/>", "<3>", "<B>", "<b color: red;>", "</b >",
                                 "</style color: red;>", "<style:x>", "<style color: red;", "<style color: <b>"}) {
            CAPTURE(text);
            CHECK_FALSE(read_tag(text));
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("split_markup: characters and tags, whose sources give the text back")
    {
        const std::string text = "a < b <b>c</b>&lt;<style color: red;>d</style>";
        const std::vector<MarkupToken> tokens = split_markup(text);

        std::string joined;
        std::vector<std::string> sources;
        for (const MarkupToken& token : tokens) {
            joined += token.source;
            sources.push_back(token.source);
        }
        CHECK_EQ(joined, text);
        CHECK_EQ(sources, std::vector<std::string>{"a < b ", "<b>", "c", "</b>", "&lt;", "<style color: red;>", "d", "</style>"});

        CHECK(split_markup("").empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("unescape_markup: &lt; and &amp; only, read once")
    {
        CHECK_EQ(unescape_markup("a &lt;b> &amp; c"), "a <b> & c");
        CHECK_EQ(unescape_markup("&amp;lt;"), "&lt;");
        CHECK_EQ(unescape_markup("R&D &gt; &lt &"), "R&D &gt; &lt &");
        CHECK_EQ(unescape_markup(""), "");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_tag_properties: literal values")
    {
        const TagProperties read = parse_tag_properties(" color: #e04040; font: mono bold 12px;\n border: 1dpx rgb(1, 2, 3); ");
        CHECK_EQ(read.warnings, Warnings{});
        REQUIRE_EQ(read.properties.size(), 3);

        CHECK_EQ(read.properties[0].name, "color");
        CHECK(read.properties[0].values.at(0).is<ast::Literal>());

        const ast::Property& font = read.properties[1];
        CHECK_EQ(font.name, "font");
        REQUIRE_EQ(font.values.size(), 3);
        REQUIRE(font.values[0].is<ast::Symbol>());
        CHECK_EQ(font.values[0].get<ast::Symbol>()->name, "mono");
        REQUIRE(font.values[2].is<ast::Literal>());
        CHECK_EQ(font.values[2].get<ast::Literal>()->value, Value::Px(12));

        CHECK(read.properties[2].values.at(1).is<ast::Rgb>());

        CHECK(parse_tag_properties("").properties.empty());
        CHECK(parse_tag_properties("  ").warnings.empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_tag_properties: only the property at fault is ignored")
    {
        // Written, then the only property kept.
        for (const char* source :
             {"color red; opacity: 0.5;", "color: $red; opacity: 0.5;", "font-size: (2 * 6px); opacity: 0.5;",
              "color: lighten(#102030, 10%); opacity: 0.5;", "color: rgb($r, 0, 0); opacity: 0.5;", "use key; opacity: 0.5;",
              "color: red } style other { gap: 0; opacity: 0.5;", "opacity: 0.5; color: red"}) {
            CAPTURE(source);
            const TagProperties read = parse_tag_properties(source);
            REQUIRE_EQ(read.properties.size(), 1);
            CHECK_EQ(read.properties[0].name, "opacity");
            CHECK_EQ(read.warnings.size(), 1);
        }

        CHECK_EQ(parse_tag_properties("color: red").warnings, Warnings{"markup: ';' expected after 'color: red': property ignored"});
        CHECK_EQ(parse_tag_properties("color red;").warnings, Warnings{"markup: 'color red' is not a property: ignored"});
        CHECK_EQ(parse_tag_properties("color: $red;").warnings,
                 Warnings{"markup: literal value expected in 'color: $red': property ignored"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: a text without tags is a single run")
    {
        CHECK(parse("").runs.empty());

        const Markup markup = parse("a < b &amp; c\nd");
        CHECK_EQ(markup.runs, Runs{{"a < b & c\nd", std::nullopt}});
        CHECK(markup.tags.empty());
        CHECK_EQ(markup.warnings, Warnings{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: predefined tags and styles, two tags of the same name kept apart")
    {
        const Markup markup = parse("Press <b>Record</b> or <key>Ctrl</key><key>R</key>");
        CHECK_EQ(markup.runs, Runs{{"Press ", std::nullopt}, {"Record", 0}, {" or ", std::nullopt}, {"Ctrl", 1}, {"R", 2}});
        REQUIRE_EQ(markup.tags.size(), 3);
        CHECK_EQ(markup.tags[0].name, "b");
        CHECK_EQ(markup.tags[1].name, "key");
        CHECK_EQ(markup.tags[2].name, "key");
        CHECK_EQ(markup.warnings, Warnings{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: nested tags, over a line break")
    {
        const Markup markup = parse("<b>very <i>impor\ntant</i>!</b> <b><b>x</b></b>");
        CHECK_EQ(markup.runs, Runs{{"very ", 0}, {"impor\ntant", 1}, {"!", 0}, {" ", std::nullopt}, {"x", 3}});
        REQUIRE_EQ(markup.tags.size(), 4);
        CHECK_FALSE(markup.tags[0].parent);
        CHECK_EQ(markup.tags[1].parent, std::optional<std::size_t>(0));
        CHECK_FALSE(markup.tags[2].parent);
        CHECK_EQ(markup.tags[3].parent, std::optional<std::size_t>(2));
        CHECK_EQ(markup.warnings, Warnings{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: <style …> with its properties, or none")
    {
        const Markup markup = parse("Level <style color: #e04040; font-size: 20px;>-3 dB</style><style>.</style>");
        CHECK_EQ(markup.runs, Runs{{"Level ", std::nullopt}, {"-3 dB", 0}, {".", 1}});
        REQUIRE_EQ(markup.tags.size(), 2);
        CHECK_EQ(markup.tags[0].name, "style");
        REQUIRE_EQ(markup.tags[0].properties.size(), 2);
        CHECK_EQ(markup.tags[0].properties[1].name, "font-size");
        CHECK(markup.tags[1].properties.empty());
        CHECK_EQ(markup.warnings, Warnings{});

        // A wrong property does not lose the tag.
        const Markup wrong = parse("<style color: $red;>x</style>");
        CHECK_EQ(wrong.runs, Runs{{"x", 0}});
        CHECK_EQ(wrong.warnings.size(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: an escaped tag is a text")
    {
        const Markup markup = parse("&lt;b>x&lt;/b>");
        CHECK_EQ(markup.runs, Runs{{"<b>x</b>", std::nullopt}});
        CHECK_EQ(markup.warnings, Warnings{});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: UTF-8 characters of 2, 3 and 4 bytes kept whole, next to the tags and inside them")
    {
        const std::string accent = "\xC3\xA9";          // é
        const std::string japanese = "\xE6\x97\xA5";    // 日
        const std::string emoji = "\xF0\x9F\x8E\xB5";   // musical note

        const Markup markup = parse(accent + "<b>" + japanese + "</b>" + emoji + "&lt;" + accent);
        CHECK_EQ(markup.runs, Runs{{accent, std::nullopt}, {japanese, 0}, {emoji + "<" + accent, std::nullopt}});
        CHECK_EQ(markup.warnings, Warnings{});

        // The name of a style is in ASCII: a tag with another character is a text.
        const std::string not_a_tag = "<cl" + accent + ">x</cl" + accent + ">";
        CHECK_EQ(parse(not_a_tag).runs, Runs{{not_a_tag, std::nullopt}});
        CHECK_EQ(parse(not_a_tag).warnings, Warnings{});

        // In the value of a property.
        const Markup named = parse("<style font-name: \"" + japanese + "\";>" + emoji + "</style>");
        CHECK_EQ(named.runs, Runs{{emoji, 0}});
        CHECK_EQ(named.warnings, Warnings{});
        REQUIRE_EQ(named.tags.at(0).properties.size(), 1);
        const auto* name = named.tags[0].properties[0].values.at(0).get<ast::Literal>();
        REQUIRE(name);
        CHECK_EQ(name->value.to_text(), japanese);

        // Invalid bytes: given back as they are, the text measurement replaces them.
        CHECK_EQ(shown(parse("a\xE9<b>\xFF</b>\xC3")), "a\xE9\xFF\xC3");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TagPropertiesMemory: same result as a reading, the oldest ones forgotten")
    {
        TagPropertiesMemory memory(2);
        const auto count = [&](const std::string& source) { return memory.read(source).properties.size(); };
        CHECK_EQ(count("color: red;"), 1);
        CHECK_EQ(count("color: red; font-size: 12px;"), 2);
        CHECK_EQ(memory.size(), 2);
        CHECK_EQ(&memory.read("color: red;"), &memory.read("color: red;"));
        CHECK_EQ(memory.size(), 2);
        CHECK_EQ(memory.read("color red;").warnings, parse_tag_properties("color red;").warnings);

        // One read again is kept, the size is bounded.
        CHECK_EQ(count("color: red;"), 1);
        for (int size = 1; size < 20; ++size) {
            CHECK_EQ(count("font-size: " + std::to_string(size) + "px;"), 1);
            CHECK_EQ(count("color: red;"), 1);
            CHECK_LE(memory.size(), 4);
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: an unknown tag stays in the text, one warning")
    {
        const Markup markup = parse("<b>a <what>b</what></b>");
        CHECK_EQ(markup.runs, Runs{{"a <what>b</what>", 0}});
        CHECK_EQ(markup.warnings, Warnings{"markup: unknown tag 'what', neither a style nor b, i, u, s or style"});
    }

    // ----------------------------------------------------------------------
    TEST_CASE("parse_markup: badly closed tags stay in the text")
    {
        // Never closed: the tags inside it still apply.
        const Markup unclosed = parse("<b>a <i>b</i> c");
        CHECK_EQ(unclosed.runs, Runs{{"<b>a ", std::nullopt}, {"b", 0}, {" c", std::nullopt}});
        CHECK_EQ(unclosed.warnings, Warnings{"markup: '<b>' is never closed"});

        // Never opened.
        const Markup unopened = parse("a</b>");
        CHECK_EQ(unopened.runs, Runs{{"a</b>", std::nullopt}});
        CHECK_EQ(unopened.warnings, Warnings{"markup: '</b>' does not close the last open tag"});

        // Crossed: only the inner one has both ends.
        const Markup crossed = parse("<b>a<i>b</b>c</i>");
        CHECK_EQ(crossed.runs, Runs{{"<b>a", std::nullopt}, {"b</b>c", 0}});
        CHECK_EQ(crossed.tags.at(0).name, "i");
        CHECK_EQ(crossed.warnings.size(), 2);

        // Nothing of the text is lost.
        CHECK_EQ(shown(parse("</i><b><key>&amp;")), "</i><b><key>&");
    }
}
