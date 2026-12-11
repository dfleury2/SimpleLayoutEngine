// Unit tests of internal/text_edit.hpp: lines, caret position, words, selection, modifications and scrolling.
#include <sle/internal/assets.hpp>
#include <sle/internal/text_edit.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <iterator>

#include <string>
#include <utility>
#include <vector>

using namespace sle;

namespace {

using Range = std::pair<std::size_t, std::size_t>;

// --------------------------------------------------------------------------
FontMetrics metrics()
{
    static const Assets theme = [] {
        Assets t;
        (void)t.load_font(FontFile::load(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf"), {.family = "ui"});
        return t;
    }();
    return FontMetrics{theme.fonts};
}

// --------------------------------------------------------------------------
Font font()
{
    return metrics().font("ui", 12);
}

// --------------------------------------------------------------------------
TextEditor make_editor(std::string text, std::size_t caret = 0)
{
    TextEditor e;
    e.start(std::move(text));
    e.move_to(caret, false);
    return e;
}

// --------------------------------------------------------------------------
// Default padding of a TextEdit, set by the layout.
// --------------------------------------------------------------------------
void pad_edit(Widget& edit, const float vertical)
{
    edit.box.padding[0] = edit.box.padding[2] = vertical;
    edit.box.padding[1] = edit.box.padding[3] = 5;
}

// --------------------------------------------------------------------------
// TextEdit node main/edit0 at `rect`.
// --------------------------------------------------------------------------
Widget text_edit(const Rect& rect)
{
    Widget w;
    w.type = "TextEdit";
    w.path = "main/edit0";
    w.rect = rect;
    return w;
}

}   // namespace

TEST_SUITE("text_edit")
{
    // ----------------------------------------------------------------------
    TEST_CASE("clean_text: line breaks, tabs, control characters")
    {
        CHECK_EQ(clean_text("a\r\nb\rc\nd", true), "a\nb\nc\nd");
        CHECK_EQ(clean_text("a\r\nb\nc", false), "a b c");
        CHECK_EQ(clean_text("\ta\x01\x7F", true), "    a");
        CHECK_EQ(clean_text("é…", false), "é…");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("edit_layout: one centered line without bars, multiline with bars when the text overflows")
    {
        const std::string lines = "a\nb\nc\nd";
        Widget edit = text_edit({10, 20, 100, 40});
        edit.box.font = font();
        pad_edit(edit, 0);
        EditLayout l = edit_layout(metrics(), edit, "abc", {}, true);
        CHECK_EQ(l.text.x, 15);
        CHECK_EQ(l.text.w, 90);
        CHECK_EQ(l.text.y, 34);
        CHECK_EQ(l.text.h, 12);
        l = edit_layout(metrics(), edit, std::string(80, 'a'), {20, 0}, true);
        CHECK_FALSE(l.scroll.horizontal.visible);
        CHECK_EQ(l.origin().x, -5);

        // Padding specific to each side: the line is centered in what it leaves.
        const float sides[] = {10, 7, 2, 20};
        std::copy(std::begin(sides), std::end(sides), std::begin(edit.box.padding));
        l = edit_layout(metrics(), edit, "abc", {}, true);
        CHECK_EQ(l.text.x, 30);
        CHECK_EQ(l.text.w, 73);
        CHECK_EQ(l.text.y, 38);

        edit.props["multiline"] = Value::Bool(true);
        pad_edit(edit, 3);
        l = edit_layout(metrics(), edit, "abc", {}, true);
        CHECK_EQ(l.text.y, 23);
        CHECK_EQ(l.text.h, 34);
        CHECK_FALSE(l.scroll.vertical.visible);
        l = edit_layout(metrics(), edit, lines, {0, 10}, true);   // height 48, plus 6 of padding
        CHECK(l.scroll.vertical.visible);
        CHECK_FALSE(l.scroll.horizontal.visible);
        CHECK_EQ(l.text.w, 78);
        CHECK_EQ(l.scroll.max_position().y, 14);
        CHECK_EQ(l.origin().y, 13);
        CHECK_FALSE(edit_layout(metrics(), edit, lines, {}, false).scroll.vertical.visible);   // static output
        l = edit_layout(metrics(), edit, std::string(80, 'a'), {}, true);
        CHECK(l.scroll.horizontal.visible);
        CHECK_EQ(l.text.h, 22);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("edit_lines and line_at: at least one line, empty line after a final line break")
    {
        CHECK_EQ(edit_lines(""), (std::vector<EditLine>{{0, 0}}));
        CHECK_EQ(edit_lines("ab"), (std::vector<EditLine>{{0, 2}}));
        const auto lines = edit_lines("ab\n\nc\n");
        CHECK_EQ(lines, (std::vector<EditLine>{{0, 2}, {3, 3}, {4, 5}, {6, 6}}));
        CHECK_EQ(line_at(lines, 0), 0);
        CHECK_EQ(line_at(lines, 2), 0);   // before the line break
        CHECK_EQ(line_at(lines, 3), 1);
        CHECK_EQ(line_at(lines, 5), 2);
        CHECK_EQ(line_at(lines, 6), 3);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("caret_at on one line: nearest boundary between UTF-8 characters")
    {
        const Font f = font();
        CHECK_EQ(caret_at(metrics(), f, "abc", -5.0f), 0);
        CHECK_EQ(caret_at(metrics(), f, "abc", 500.0f), 3);
        CHECK_EQ(caret_at(metrics(), f, "abc", metrics().width(f, "a")), 1);
        CHECK_EQ(caret_at(metrics(), f, "é", 500.0f), 2);
        CHECK_EQ(caret_at(metrics(), f, "", 10.0f), 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("caret_at and caret_point on several lines: always in the text")
    {
        const Font f = font();
        const std::string text = "abc\nd\n\nefgh";
        CHECK_EQ(caret_at(metrics(), f, text, Vec2{0, -50}), 0);
        CHECK_EQ(caret_at(metrics(), f, text, Vec2{500, 5}), 3);    // end of the first line
        CHECK_EQ(caret_at(metrics(), f, text, Vec2{500, 17}), 5);   // end of "d"
        CHECK_EQ(caret_at(metrics(), f, text, Vec2{500, 29}), 6);   // empty line
        CHECK_EQ(caret_at(metrics(), f, text, Vec2{500, 900}), text.size());
        CHECK_EQ(caret_at(metrics(), f, text, Vec2{-500, 900}), 7);

        CHECK_EQ(caret_point(metrics(), f, text, 3).x, metrics().width(f, "abc"));
        CHECK_EQ(caret_point(metrics(), f, text, 3).y, 0);
        CHECK_EQ(caret_point(metrics(), f, text, 4).x, 0);
        CHECK_EQ(caret_point(metrics(), f, text, 4).y, 12);
        CHECK_EQ(caret_point(metrics(), f, text, text.size()).x, metrics().width(f, "efgh"));
        CHECK_EQ(caret_point(metrics(), f, text, text.size()).y, 36);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("word_at: word, blanks, punctuation, end of line")
    {
        const std::string text = "été, a_1\n\nx";   // "é": two bytes
        CHECK_EQ(word_at(text, 0), (Range{0, 5}));
        CHECK_EQ(word_at(text, 5), (Range{5, 6}));
        CHECK_EQ(word_at(text, 6), (Range{6, 7}));
        CHECK_EQ(word_at(text, 8), (Range{7, 10}));
        CHECK_EQ(word_at(text, 10), (Range{7, 10}));    // end of line: the last word
        CHECK_EQ(word_at(text, 11), (Range{11, 11}));   // empty line
        CHECK_EQ(word_at(text, 99), (Range{12, 13}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEditor: selection extended, reduced to its edge, replaced")
    {
        TextEditor e = make_editor("abcd", 1);
        e.right(true, false);
        e.right(true, false);
        CHECK_EQ(e.selected_text(), "bc");
        CHECK_EQ(e.caret(), 3);
        e.left(false, false);
        CHECK_EQ(e.caret(), 1);
        CHECK(e.selected_text().empty());

        e.right(true, false);
        e.right(false, false);
        CHECK_EQ(e.caret(), 2);

        e.left(true, false);   // selection to the left
        CHECK_EQ(e.selection(), (Range{1, 2}));
        CHECK(e.insert("é\n"));
        CHECK_EQ(e.text(), "aé\ncd");
        CHECK_EQ(e.caret(), 4);
        CHECK(e.selected_text().empty());
        CHECK_FALSE(e.insert(""));

        e.select_all();
        CHECK_EQ(e.selected_text(), e.text());
        CHECK(e.backspace());
        CHECK(e.text().empty());
        CHECK_FALSE(e.backspace());
        CHECK_FALSE(e.erase());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEditor: line breaks erased, whole UTF-8 characters erased")
    {
        TextEditor e = make_editor("é\nb", 3);
        CHECK(e.backspace());
        CHECK_EQ(e.text(), "éb");
        CHECK(e.backspace());
        CHECK_EQ(e.text(), "b");
        CHECK(e.erase());
        CHECK(e.text().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEditor: words, line and text boundaries")
    {
        TextEditor e = make_editor("ab  cd\nef", 0);
        e.right(false, true);
        CHECK_EQ(e.caret(), 4);
        e.right(false, true);
        CHECK_EQ(e.caret(), 6);
        e.right(false, true);
        CHECK_EQ(e.caret(), 7);
        e.left(false, true);
        CHECK_EQ(e.caret(), 6);
        e.left(false, true);
        CHECK_EQ(e.caret(), 4);
        e.left(true, true);
        CHECK_EQ(e.selected_text(), "ab  ");

        e.move_to(5, false);
        e.home(false, false);
        CHECK_EQ(e.caret(), 0);
        e.end(false, false);
        CHECK_EQ(e.caret(), 6);
        e.end(true, true);
        CHECK_EQ(e.selected_text(), "\nef");
        e.home(false, false);
        CHECK_EQ(e.caret(), 7);
        e.home(false, true);
        CHECK_EQ(e.caret(), 0);

        e.select_word(5);
        CHECK_EQ(e.selected_text(), "cd");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("TextEditor: vertical moves keep the starting x through a short line")
    {
        TextEditor e = make_editor("aaaa\nb\naaaa", 3);
        e.vertical(-1, false, metrics(), font());   // no line above
        CHECK_EQ(e.caret(), 3);
        e.vertical(1, false, metrics(), font());
        CHECK_EQ(e.caret(), 6);   // end of "b"
        e.vertical(1, true, metrics(), font());
        CHECK_EQ(e.caret(), 10);
        CHECK_EQ(e.selected_text(), "\naaa");
        e.vertical(1, true, metrics(), font());   // no line below
        CHECK_EQ(e.selected_text(), "\naaa");
    }

    // ----------------------------------------------------------------------
    TEST_CASE("text-align: caret and vertical moves on aligned lines, a long line starts on the left")
    {
        const Font f = font();
        const std::string text = "abcd\n\nb";
        const float wide = metrics().width(f, "abcd"), narrow = metrics().width(f, "b");
        for (const auto align : {Box::TextAlign::Center, Box::TextAlign::Right}) {
            Widget edit = text_edit({0, 0, 110, 60});
            edit.box.font = f;
            edit.box.text_align = align;
            pad_edit(edit, 3);
            edit.props["multiline"] = Value::Bool(true);
            const LineAlign lines = edit_layout(metrics(), edit, text, {}, true).lines;
            CHECK_EQ(lines.width, 99);   // 100 minus the caret
            const float room = align == Box::TextAlign::Right ? 1.0f : 0.5f;
            CHECK_EQ(caret_point(metrics(), f, text, 0, lines).x, doctest::Approx((99 - wide) * room));
            CHECK_EQ(caret_point(metrics(), f, text, 4, lines).x, doctest::Approx((99 - wide) * room + wide));
            CHECK_EQ(caret_point(metrics(), f, text, 5, lines).x, doctest::Approx(99 * room));   // empty line
            CHECK_EQ(caret_point(metrics(), f, text, 7, lines).x, doctest::Approx((99 - narrow) * room + narrow));

            // Round trip: the point of each position gives the position back.
            for (std::size_t i = 0; i <= text.size(); ++i) {
                CHECK_EQ(caret_at(metrics(), f, text, caret_point(metrics(), f, text, i, lines), lines), i);
            }

            // Vertical: same abscissa on screen, across the empty line.
            TextEditor e = make_editor(text, 4);
            e.vertical(1, false, metrics(), f, lines);
            CHECK_EQ(e.caret(), 5);
            e.vertical(1, false, metrics(), f, lines);
            CHECK_EQ(e.caret(), 7);

            const std::string longer(80, 'a');
            CHECK_EQ(caret_point(metrics(), f, longer, 0, edit_layout(metrics(), edit, longer, {}, true).lines).x, 0);
        }
    }

    // ----------------------------------------------------------------------
    TEST_CASE("reveal_caret: scroll just enough to show the caret")
    {
        Widget edit = text_edit({0, 0, 60, 36});   // 50 × 30: two and a half lines
        edit.box.font = font();
        edit.props["multiline"] = Value::Bool(true);
        pad_edit(edit, 3);
        std::string text = "a\nb\nc\nd\ne";
        Vec2 position;
        const auto reveal = [&](std::size_t pos) {
            position = reveal_caret(metrics(), edit, text, pos, edit_layout(metrics(), edit, text, position, false));
        };
        reveal(0);
        CHECK_EQ(position.y, 0);
        reveal(4);   // third line
        CHECK_EQ(position.y, 6);
        reveal(2);   // second line, already visible
        CHECK_EQ(position.y, 6);
        reveal(text.size());
        CHECK_EQ(position.y, 30);
        reveal(0);
        CHECK_EQ(position.y, 0);

        text = std::string(20, 'a');
        reveal(text.size());
        CHECK_EQ(position.x, metrics().width(font(), text) + 1 - 50);
        reveal(0);
        CHECK_EQ(position.x, 0);

        edit.rect = {0, 0, 0, 0};   // area smaller than the line: the top of the caret
        reveal(0);
        CHECK_EQ(position.x, 0);
        CHECK_EQ(position.y, 0);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("char_class, next_word and previous_word: words, punctuation, blanks, line breaks")
    {
        CHECK_EQ(char_class('a'), CharClass::Word);
        CHECK_EQ(char_class('_'), CharClass::Word);
        CHECK_EQ(char_class('7'), CharClass::Word);
        CHECK_EQ(char_class('\xC3'), CharClass::Word);
        CHECK_EQ(char_class(' '), CharClass::Space);
        CHECK_EQ(char_class('\n'), CharClass::LineBreak);
        CHECK_EQ(char_class(','), CharClass::Punctuation);

        // "ab, cd\nef": words, punctuation and the line break.
        const std::string text = "ab, cd\nef";
        CHECK_EQ(next_word(text, 0), 2);   // after "ab"
        CHECK_EQ(next_word(text, 2), 4);   // after ", "
        CHECK_EQ(next_word(text, 4), 6);   // after "cd", before the line break
        CHECK_EQ(next_word(text, 6), 7);   // the line break alone
        CHECK_EQ(next_word(text, 9), 9);   // end of the text
        CHECK_EQ(previous_word(text, 9), 7);
        CHECK_EQ(previous_word(text, 7), 6);   // the line break alone
        CHECK_EQ(previous_word(text, 6), 4);
        CHECK_EQ(previous_word(text, 4), 2);   // the blank, then ","
        CHECK_EQ(previous_word(text, 2), 0);
        CHECK_EQ(previous_word(text, 0), 0);

        // Text of a line.
        const EditLine second{
            .begin = 7,
            .end = 9,
        };
        CHECK_EQ(second.in(text), "ef");
    }
}
