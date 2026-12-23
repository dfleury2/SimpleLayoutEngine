#include "source_text.hpp"

#include <sle/internal/utf8.hpp>

#include <algorithm>
#include <utility>

namespace editor {

namespace {

// --------------------------------------------------------------------------
// Byte after the string whose opening quote is at `quote`; a string ends on its line.
// --------------------------------------------------------------------------
std::size_t string_end(const std::string_view text, const std::size_t quote)
{
    std::size_t index = quote + 1;
    while (index < text.size() && text[index] != '"' && text[index] != '\n') {
        const std::size_t length = text[index] == '\\' ? 2 : 1;
        index += length;
    }

    return std::min(index + 1, text.size());
}

}   // namespace

// --------------------------------------------------------------------------
SourceText::SourceText(std::string name, std::string text) : name_(std::move(name)), text_(std::move(text))
{
    std::size_t begin = 0;
    while (begin <= text_.size()) {
        const std::size_t line_break = std::min(text_.find('\n', begin), text_.size());
        const bool carriage_return = line_break > begin && text_[line_break - 1] == '\r';
        lines_.push_back({
            .begin = begin,
            .end = carriage_return ? line_break - 1 : line_break,
        });
        begin = line_break + 1;
    }
}

// --------------------------------------------------------------------------
TextRange SourceText::line(const int number) const
{
    if (number < 1 || number > line_count()) {
        return {
            .begin = text_.size(),
            .end = text_.size(),
        };
    }

    return lines_[static_cast<std::size_t>(number) - 1];
}

// --------------------------------------------------------------------------
std::string_view SourceText::line_text(const int number) const
{
    const TextRange range = line(number);

    return std::string_view(text_).substr(range.begin, range.end - range.begin);
}

// --------------------------------------------------------------------------
std::size_t SourceText::offset(const int line_number, const int column) const
{
    const std::string_view characters = line_text(line_number);
    std::size_t index = 0;
    for (int current = 1; current < column && index < characters.size(); ++current) {
        index = sle::utf8_next(characters, index);
    }

    return line(line_number).begin + index;
}

// --------------------------------------------------------------------------
int SourceText::line_of(const std::size_t offset) const
{
    const auto next = std::ranges::upper_bound(lines_, offset, {}, &TextRange::begin);

    return static_cast<int>(next - lines_.begin());
}

// --------------------------------------------------------------------------
TextRange SourceText::statement(const std::size_t begin) const
{
    int depth = 0;
    std::size_t index = begin;
    while (index < text_.size()) {
        switch (text_[index]) {
            case '"':
                index = string_end(text_, index);
                continue;
            case '/':
                if (text_.compare(index, 2, "//") == 0) {
                    index = std::min(text_.find('\n', index), text_.size());
                    continue;
                }
                break;
            case '{':
                ++depth;
                break;
            case '}':
                --depth;
                if (depth <= 0) {
                    return {
                        .begin = begin,
                        .end = index + 1,
                    };
                }
                break;
            case ';':
                if (depth == 0) {
                    return {
                        .begin = begin,
                        .end = index + 1,
                    };
                }
                break;
            default:
                break;
        }
        ++index;
    }

    return {
        .begin = begin,
        .end = text_.size(),
    };
}

}   // namespace editor
