#pragma once

#include <sle/internal/scroll.hpp>
#include <sle/internal/widget.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Editing of a TextEdit: lines, caret position, selection and layout, without reading input
// (interaction.hpp) or drawing (render.cpp). A line only ends at '\n': no automatic wrapping. Positions in
// the text are in bytes, between two UTF-8 characters.
namespace sle {

// --------------------------------------------------------------------------
// `multiline` property of a TextEdit.
// --------------------------------------------------------------------------
bool is_multiline(const Widget& edit);

// --------------------------------------------------------------------------
// Text accepted by a TextEdit: line breaks as '\n' (a space without `multiline`), tab as four spaces, other
// control characters removed.
// --------------------------------------------------------------------------
std::string clean_text(const std::string& text, bool multiline);

// --------------------------------------------------------------------------
// `value` property of a TextEdit, passed through clean_text.
// --------------------------------------------------------------------------
std::string edit_value(const Widget& edit);

// --------------------------------------------------------------------------
// Alignment of the lines (`text-align`) in the visible width `width`; a wider line starts at the left.
// --------------------------------------------------------------------------
struct LineAlign
{
    Box::TextAlign align = Box::TextAlign::Left;
    float width = 0;

    // Start of a line of width `line_width`.
    [[nodiscard]] float x(float line_width) const { return align_offset(align, std::max(0.0f, width - line_width)); }
};

// --------------------------------------------------------------------------
// Layout of a TextEdit: visible part and bars, text area inside the padding. When `multiline`, the padding
// scrolls with the text; otherwise the visible part is a vertically centered line.
// --------------------------------------------------------------------------
struct EditLayout
{
    ScrollLayout scroll;
    Rect text;         // visible part minus the padding
    LineAlign lines;   // in `text`, minus the room for the caret

    // Top-left corner of the text, scrolled.
    [[nodiscard]] Vec2 origin() const { return {text.x - scroll.position.x, text.y - scroll.position.y}; }
};

// --------------------------------------------------------------------------
// `bars`: scroll bars when `multiline` if the text overflows; never on a single line.
// --------------------------------------------------------------------------
EditLayout edit_layout(const FontMetrics& metrics, const Widget& edit, const std::string& text, Vec2 position, bool bars);

// --------------------------------------------------------------------------
// Width of the caret: one output pixel at least.
// --------------------------------------------------------------------------
inline float caret_width(const Widget& edit)
{
    return std::max(1.0f, edit.box.k);
}

// --------------------------------------------------------------------------
// Scroll closest to that of `layout` where the caret at position `position` is visible; in an area that is too
// small, the start of the caret wins.
// --------------------------------------------------------------------------
Vec2 reveal_caret(const FontMetrics& metrics, const Widget& edit, const std::string& text, std::size_t position, const EditLayout& layout);

// --------------------------------------------------------------------------
// Line of a text, without its '\n'.
// --------------------------------------------------------------------------
struct EditLine
{
    std::size_t begin = 0;
    std::size_t end = 0;

    // Text of the line in `text`.
    [[nodiscard]] std::string_view in(const std::string_view text) const { return text.substr(begin, end - begin); }

    bool operator==(const EditLine&) const = default;
};

// --------------------------------------------------------------------------
// Lines of the text, at least one; a final '\n' is followed by an empty line.
// --------------------------------------------------------------------------
std::vector<EditLine> edit_lines(const std::string& text);

// --------------------------------------------------------------------------
// Index of the line that contains the position `position`.
// --------------------------------------------------------------------------
std::size_t line_at(const std::vector<EditLine>& lines, std::size_t position);

// --------------------------------------------------------------------------
// Caret position closest to `x`, measured from the start of a single-line text.
// --------------------------------------------------------------------------
std::size_t caret_at(const FontMetrics& metrics, const Font& font, std::string_view line, float x);

// --------------------------------------------------------------------------
// Caret position closest to `point`, measured from the top-left corner of the text: always in the text (first or
// last line, start or end of line).
// --------------------------------------------------------------------------
std::size_t caret_at(const FontMetrics& metrics, const Font& font, const std::string& text, Vec2 point, const LineAlign& align = {});

// --------------------------------------------------------------------------
// Top of the caret at position `position`, from the top-left corner of the text.
// --------------------------------------------------------------------------
Vec2 caret_point(const FontMetrics& metrics, const Font& font, const std::string& text, std::size_t position, const LineAlign& align = {});

// --------------------------------------------------------------------------
// Class of a byte for words; any non-ASCII character is a letter.
// --------------------------------------------------------------------------
enum class CharClass { Space, LineBreak, Word, Punctuation };
CharClass char_class(char byte);

// --------------------------------------------------------------------------
// Word, punctuation or blanks (start, end) around the character that starts at `position`; at the end of a line,
// around the last one; empty on an empty line.
// --------------------------------------------------------------------------
std::pair<std::size_t, std::size_t> word_at(const std::string& text, std::size_t position);

// --------------------------------------------------------------------------
// Start of the next word, after the blanks that follow the current one, and start of the previous word; a line
// break counts as a word.
// --------------------------------------------------------------------------
std::size_t next_word(const std::string& text, std::size_t position);
std::size_t previous_word(const std::string& text, std::size_t position);

// --------------------------------------------------------------------------
// Text being edited: caret and selection (between the anchor and the caret). The methods that move the caret
// extend the selection with `extend`, otherwise they drop it.
// --------------------------------------------------------------------------
class TextEditor
{
  public:
    // Starts editing `text` (already passed through clean_text), caret at the start.
    void start(std::string text);

    [[nodiscard]] const std::string& text() const { return text_; }
    [[nodiscard]] std::size_t caret() const { return caret_; }

    // Selection (start, end), empty if both are equal.
    [[nodiscard]] std::pair<std::size_t, std::size_t> selection() const { return std::minmax(caret_, anchor_); }
    [[nodiscard]] std::string selected_text() const;

    void move_to(std::size_t position, bool extend);
    void select_all();
    void select_word(std::size_t position);

    // Previous and next character or word; without `extend` or `word`, a selection collapses to its edge.
    void left(bool extend, bool word);
    void right(bool extend, bool word);

    // Start and end of the line, or of the text with `whole`.
    void home(bool extend, bool whole);
    void end(bool extend, bool whole);

    // Line above (-1) or below (1), at the starting abscissa even across a short line; the caret does not
    // move if there is no such line.
    void vertical(int direction, bool extend, const FontMetrics& metrics, const Font& font, const LineAlign& align = {});

    // Modifications of the text, true if it changed. The selection is replaced or erased.
    bool insert(const std::string& text);
    bool backspace();
    bool erase();

  private:
    bool erase_selection();

    std::string text_;
    std::size_t caret_ = 0;
    std::size_t anchor_ = 0;
    std::optional<float> goal_x_;   // abscissa kept by vertical()
};

}   // namespace sle
