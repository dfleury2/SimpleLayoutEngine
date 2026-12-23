#pragma once

#include <sle/internal/ast.hpp>

#include <sle/engine.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sle {

// --------------------------------------------------------------------------
// Parsing of a .layout file: syntax tree and syntax diagnostics. Returns false if at least one
// error was found.
// --------------------------------------------------------------------------
bool parse_document(const std::string& source, const std::string& file, ast::Document& out, std::vector<Diagnostic>& diagnostics);

// --------------------------------------------------------------------------
// Value of a number token with its unit (`12px`, `1dpx`, `50%`, `1.5em`, `3`), or nothing if it does not
// write a number.
// --------------------------------------------------------------------------
std::optional<Value> number_value(std::string_view token);

// --------------------------------------------------------------------------
// Text of a string literal written without its quotes: `\n` gives a line break, `\` followed by another
// character gives that character.
// --------------------------------------------------------------------------
std::string unescape(std::string_view raw);

// --------------------------------------------------------------------------
// Byte of `raw` that gives the byte `offset` of its text (unescape).
// --------------------------------------------------------------------------
std::size_t escaped_offset(std::string_view raw, std::size_t offset);

// --------------------------------------------------------------------------
// Piece of an interpolated string: a text, or the source of an expression written between braces.
// --------------------------------------------------------------------------
struct StringPiece
{
    std::string text;
    bool expression = false;
    std::size_t offset = 0;   // of an expression, in the string

    bool operator==(const StringPiece&) const = default;
};

// --------------------------------------------------------------------------
// Pieces of a string, `{{` and `}}` giving braces. On a lone '}' or an unclosed '{', the pieces before it and
// the message of the error.
// --------------------------------------------------------------------------
struct SplitString
{
    std::vector<StringPiece> pieces;
    std::string error;
};
SplitString split_interpolation(std::string_view text);

// --------------------------------------------------------------------------
// State of a block `:name`, or nothing for an unknown name.
// --------------------------------------------------------------------------
std::optional<ast::State> state_of(const std::string& name);

}   // namespace sle
