#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace editor {

// --------------------------------------------------------------------------
// Part of a text: bytes from `begin` to `end`, excluded.
// --------------------------------------------------------------------------
struct TextRange
{
    std::size_t begin = 0;
    std::size_t end = 0;

    [[nodiscard]] bool contains(const std::size_t offset) const { return offset >= begin && offset < end; }
    bool operator==(const TextRange&) const = default;
};

// --------------------------------------------------------------------------
// Text of a .layout file, by lines. Lines and columns start at 1, like those of the diagnostics; a column counts
// characters, an offset counts bytes.
// --------------------------------------------------------------------------
class SourceText
{
  public:
    SourceText(std::string name, std::string text);

    [[nodiscard]] const std::string& name() const { return name_; }
    [[nodiscard]] const std::string& text() const { return text_; }
    [[nodiscard]] int line_count() const { return static_cast<int>(lines_.size()); }

    // Bytes of the line, without its line break; an empty range at the end of the text for a line that does not exist.
    [[nodiscard]] TextRange line(int number) const;
    [[nodiscard]] std::string_view line_text(int number) const;

    // Byte of a position, at most the end of its line.
    [[nodiscard]] std::size_t offset(int line, int column) const;

    // Line of a byte, the last one after the end of the text.
    [[nodiscard]] int line_of(std::size_t offset) const;

    // Statement that starts at `begin`: up to the brace that closes its block, or to its `;` if it has no block. Braces
    // in the strings and in the comments are ignored. Up to the end of the text if it is not closed.
    [[nodiscard]] TextRange statement(std::size_t begin) const;

  private:
    std::string name_;
    std::string text_;
    std::vector<TextRange> lines_;
};

}   // namespace editor
