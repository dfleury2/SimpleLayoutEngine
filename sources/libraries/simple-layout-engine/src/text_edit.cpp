#include <sle/internal/text_edit.hpp>
#include <sle/internal/utf8.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace sle {

namespace {

// Text written for a tab.
constexpr std::string_view kTabText = "    ";

// --------------------------------------------------------------------------
// End (start) of the sequence of bytes of class `kind` that starts (ends) at `position`.
// --------------------------------------------------------------------------
std::size_t skip_forward(const std::string& text, std::size_t position, const CharClass kind)
{
    while (position < text.size() && char_class(text[position]) == kind) {
        ++position;
    }

    return position;
}

// --------------------------------------------------------------------------
std::size_t skip_backward(const std::string& text, std::size_t position, const CharClass kind)
{
    while (position > 0 && char_class(text[position - 1]) == kind) {
        --position;
    }

    return position;
}

}   // namespace

// --------------------------------------------------------------------------
bool is_multiline(const Widget& edit)
{
    const Value* multiline = edit.props.find(Property::multiline);

    return multiline && multiline->truthy();
}

// --------------------------------------------------------------------------
std::string clean_text(const std::string& text, const bool multiline)
{
    std::string cleaned;
    cleaned.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        const char character = text[index];
        const bool control = static_cast<unsigned char>(character) < 0x20 || character == 0x7F;

        // Line break, "\r\n" included: a '\n', or a space on a single line.
        if (character == '\r' || character == '\n') {
            const bool crlf = character == '\r' && index + 1 < text.size() && text[index + 1] == '\n';
            if (crlf) {
                ++index;
            }
            cleaned += multiline ? '\n' : ' ';
        }

        // Tab as spaces, other control characters removed.
        else if (character == '\t') {
            cleaned += kTabText;
        }
        else if (!control) {
            cleaned += character;
        }
    }

    return cleaned;
}

// --------------------------------------------------------------------------
std::string edit_value(const Widget& edit)
{
    const Value* value = edit.props.find(Property::value);
    if (!value) {
        return {};
    }

    return clean_text(value->to_text(), is_multiline(edit));
}

// --------------------------------------------------------------------------
EditLayout edit_layout(const FontMetrics& metrics, const Widget& edit, const std::string& text, const Vec2 position, const bool bars)
{
    const Font& font = edit.box.font;
    const float line_height = metrics.line_height(font);
    const bool multiline = is_multiline(edit);
    const float top = edit.box.padding[Box::Top];
    const float right = edit.box.padding[Box::Right];
    const float bottom = edit.box.padding[Box::Bottom];
    const float left = edit.box.padding[Box::Left];

    // Width of the widest line.
    float widest = 0;
    const auto lines = edit_lines(text);
    for (const auto& line : lines) {
        widest = std::max(widest, metrics.width(font, line.in(text)));
    }

    // Content: the lines and the caret, with the padding; the vertical padding scrolls with the text only when
    // `multiline`.
    const float padding_height = multiline ? top + bottom : 0;
    const Vec2 content{
        .x = widest + caret_width(edit) + left + right,
        .y = float(lines.size()) * line_height + padding_height,
    };

    // Single line: centered vertically in what the padding leaves.
    Rect area = edit.rect;
    if (!multiline) {
        area.y += top + (area.h - top - bottom - line_height) * 0.5f;
        area.h = line_height;
    }

    // Scroll bars when `multiline` only.
    const float thickness = multiline && bars ? kScrollBarThickness * edit.box.k : std::numeric_limits<float>::infinity();
    EditLayout layout;
    layout.scroll = scroll_layout(area, content, thickness, position);

    // Text area: the visible part minus the padding, lines minus the room of the caret.
    const Rect& view = layout.scroll.view;
    const float text_top = multiline ? top : 0;
    layout.text = {
        .x = view.x + left,
        .y = view.y + text_top,
        .w = std::max(0.0f, view.w - left - right),
        .h = std::max(0.0f, view.h - padding_height),
    };
    layout.lines = {
        .align = edit.box.text_align,
        .width = std::max(0.0f, layout.text.w - caret_width(edit)),
    };

    return layout;
}

// --------------------------------------------------------------------------
Vec2 reveal_caret(const FontMetrics& metrics, const Widget& edit, const std::string& text, const std::size_t position,
                  const EditLayout& layout)
{
    // On one axis: the scroll moved just enough to show [caret, caret + size] in `view`, its start first.
    const auto reveal = [](const float scroll, const float caret, const float size, const float view) {
        return std::min(std::max(scroll, caret + size - view), caret);
    };

    const Vec2 caret = caret_point(metrics, edit.box.font, text, position, layout.lines);
    const Vec2 scroll = layout.scroll.position;

    return layout.scroll.clamp({
        .x = reveal(scroll.x, caret.x, caret_width(edit), layout.text.w),
        .y = reveal(scroll.y, caret.y, metrics.line_height(edit.box.font), layout.text.h),
    });
}

// --------------------------------------------------------------------------
std::vector<EditLine> edit_lines(const std::string& text)
{
    std::vector<EditLine> lines;
    std::size_t begin = 0;
    for (std::size_t line_break = text.find('\n'); line_break != std::string::npos; line_break = text.find('\n', begin)) {
        lines.push_back({
            .begin = begin,
            .end = line_break,
        });
        begin = line_break + 1;
    }

    // Last line, empty after a final '\n'.
    lines.push_back({
        .begin = begin,
        .end = text.size(),
    });

    return lines;
}

// --------------------------------------------------------------------------
std::size_t line_at(const std::vector<EditLine>& lines, const std::size_t position)
{
    // Last line that starts at or before the position.
    const auto after = std::ranges::upper_bound(lines, position, {}, &EditLine::begin);
    if (after == lines.begin()) {
        return 0;
    }

    return std::size_t(after - lines.begin()) - 1;
}

// --------------------------------------------------------------------------
std::size_t caret_at(const FontMetrics& metrics, const Font& font, const std::string_view line, const float x)
{
    // Boundary between two characters whose distance to `x` is the smallest.
    std::size_t best = 0;
    float best_distance = std::abs(x);
    for (std::size_t position = 0; position < line.size();) {
        position = utf8_next(line, position);
        const float distance = std::abs(metrics.width(font, line.substr(0, position)) - x);
        if (distance < best_distance) {
            best = position;
            best_distance = distance;
        }
    }

    return best;
}

// --------------------------------------------------------------------------
std::size_t caret_at(const FontMetrics& metrics, const Font& font, const std::string& text, const Vec2 point, const LineAlign& align)
{
    // Line under the point, the first or the last one beyond the text.
    const auto lines = edit_lines(text);
    const float row = std::clamp(point.y / metrics.line_height(font), 0.0f, float(lines.size() - 1));
    const EditLine& line = lines[std::min(std::size_t(row), lines.size() - 1)];

    // Position in that line, from its aligned start.
    const std::string_view shown = line.in(text);
    const float x = point.x - align.x(metrics.width(font, shown));

    return line.begin + caret_at(metrics, font, shown, x);
}

// --------------------------------------------------------------------------
Vec2 caret_point(const FontMetrics& metrics, const Font& font, const std::string& text, const std::size_t position, const LineAlign& align)
{
    const auto lines = edit_lines(text);
    const std::size_t row = line_at(lines, position);
    const EditLine& line = lines[row];
    const EditLine before_caret{
        .begin = line.begin,
        .end = position,
    };

    return {
        .x = align.x(metrics.width(font, line.in(text))) + metrics.width(font, before_caret.in(text)),
        .y = float(row) * metrics.line_height(font),
    };
}

// --------------------------------------------------------------------------
CharClass char_class(const char byte)
{
    const bool digit = byte >= '0' && byte <= '9';
    const bool letter = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') || byte == '_';
    const bool non_ascii = static_cast<unsigned char>(byte) >= 0x80;
    if (byte == '\n') {
        return CharClass::LineBreak;
    }
    if (byte == ' ') {
        return CharClass::Space;
    }
    if (non_ascii || digit || letter) {
        return CharClass::Word;
    }

    return CharClass::Punctuation;
}

// --------------------------------------------------------------------------
std::pair<std::size_t, std::size_t> word_at(const std::string& text, std::size_t position)
{
    // At the end of a line: around its last character, nothing on an empty line.
    position = std::min(position, text.size());
    if (position == text.size() || text[position] == '\n') {
        if (position == 0 || text[position - 1] == '\n') {
            return {position, position};
        }
        --position;
    }

    const CharClass kind = char_class(text[position]);

    return {skip_backward(text, position, kind), skip_forward(text, position, kind)};
}

// --------------------------------------------------------------------------
std::size_t next_word(const std::string& text, const std::size_t position)
{
    if (position >= text.size()) {
        return text.size();
    }

    // A line break alone, otherwise the current sequence then the blanks that follow it.
    const CharClass kind = char_class(text[position]);
    if (kind == CharClass::LineBreak) {
        return position + 1;
    }

    return skip_forward(text, skip_forward(text, position, kind), CharClass::Space);
}

// --------------------------------------------------------------------------
std::size_t previous_word(const std::string& text, std::size_t position)
{
    // A line break alone.
    if (position > 0 && text[position - 1] == '\n') {
        return position - 1;
    }

    // The blanks, then the sequence before them, without crossing a line break.
    position = skip_backward(text, position, CharClass::Space);
    if (position == 0 || text[position - 1] == '\n') {
        return position;
    }

    return skip_backward(text, position, char_class(text[position - 1]));
}

// --------------------------------------------------------------------------
void TextEditor::start(std::string text)
{
    text_ = std::move(text);
    caret_ = 0;
    anchor_ = 0;
    goal_x_.reset();
}

// --------------------------------------------------------------------------
std::string TextEditor::selected_text() const
{
    const auto [begin, end] = selection();

    return text_.substr(begin, end - begin);
}

// --------------------------------------------------------------------------
void TextEditor::move_to(const std::size_t position, const bool extend)
{
    caret_ = std::min(position, text_.size());
    if (!extend) {
        anchor_ = caret_;
    }
    goal_x_.reset();
}

// --------------------------------------------------------------------------
void TextEditor::select_all()
{
    move_to(0, false);
    move_to(text_.size(), true);
}

// --------------------------------------------------------------------------
void TextEditor::select_word(const std::size_t position)
{
    const auto [begin, end] = word_at(text_, position);
    move_to(begin, false);
    move_to(end, true);
}

// --------------------------------------------------------------------------
void TextEditor::left(const bool extend, const bool word)
{
    // A selection collapses to its start.
    if (!extend && !word && caret_ != anchor_) {
        move_to(selection().first, false);
        return;
    }

    const std::size_t target = word ? previous_word(text_, caret_) : utf8_previous(text_, caret_);
    move_to(target, extend);
}

// --------------------------------------------------------------------------
void TextEditor::right(const bool extend, const bool word)
{
    // A selection collapses to its end.
    if (!extend && !word && caret_ != anchor_) {
        move_to(selection().second, false);
        return;
    }

    const std::size_t target = word ? next_word(text_, caret_) : utf8_next(text_, caret_);
    move_to(target, extend);
}

// --------------------------------------------------------------------------
void TextEditor::home(const bool extend, const bool whole)
{
    const auto lines = edit_lines(text_);
    const std::size_t target = whole ? 0 : lines[line_at(lines, caret_)].begin;
    move_to(target, extend);
}

// --------------------------------------------------------------------------
void TextEditor::end(const bool extend, const bool whole)
{
    const auto lines = edit_lines(text_);
    const std::size_t target = whole ? text_.size() : lines[line_at(lines, caret_)].end;
    move_to(target, extend);
}

// --------------------------------------------------------------------------
void TextEditor::vertical(const int direction, const bool extend, const FontMetrics& metrics, const Font& font, const LineAlign& align)
{
    // No line in that direction: the caret stays, the selection follows `extend`.
    const auto lines = edit_lines(text_);
    const std::size_t row = line_at(lines, caret_);
    const bool up = direction < 0;
    const bool no_line = up ? row == 0 : row + 1 >= lines.size();
    if (no_line) {
        move_to(caret_, extend);
        return;
    }

    // Same abscissa as at the start of the vertical moves, on the line above or below.
    const float x = goal_x_ ? *goal_x_ : caret_point(metrics, font, text_, caret_, align).x;
    const EditLine& line = lines[up ? row - 1 : row + 1];
    const std::string_view shown = line.in(text_);
    move_to(line.begin + caret_at(metrics, font, shown, x - align.x(metrics.width(font, shown))), extend);
    goal_x_ = x;
}

// --------------------------------------------------------------------------
bool TextEditor::erase_selection()
{
    const auto [begin, end] = selection();
    if (begin == end) {
        return false;
    }

    text_.erase(begin, end - begin);
    move_to(begin, false);

    return true;
}

// --------------------------------------------------------------------------
bool TextEditor::insert(const std::string& text)
{
    if (text.empty()) {
        return false;
    }

    erase_selection();
    text_.insert(caret_, text);
    move_to(caret_ + text.size(), false);

    return true;
}

// --------------------------------------------------------------------------
bool TextEditor::backspace()
{
    // Without selection: the character before the caret.
    if (caret_ == anchor_) {
        anchor_ = utf8_previous(text_, caret_);
    }

    return erase_selection();
}

// --------------------------------------------------------------------------
bool TextEditor::erase()
{
    // Without selection: the character after the caret.
    if (caret_ == anchor_) {
        anchor_ = utf8_next(text_, caret_);
    }

    return erase_selection();
}

}   // namespace sle
