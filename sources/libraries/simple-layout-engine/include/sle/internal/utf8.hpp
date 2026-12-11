#pragma once

#include <cstddef>
#include <string>
#include <string_view>

// Walk through UTF-8 text, character by character, without decoding it; encoding of a code point.
namespace sle {

// --------------------------------------------------------------------------
// Continuation byte of a UTF-8 sequence (10xxxxxx): never the start of a character.
// --------------------------------------------------------------------------
[[nodiscard]] constexpr bool is_utf8_continuation(const char byte)
{
    return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}

// --------------------------------------------------------------------------
// Length of the sequence that the byte `lead` starts: 1 to 4, 0 for a byte that cannot start one.
// --------------------------------------------------------------------------
[[nodiscard]] int utf8_sequence_length(unsigned char lead);

// --------------------------------------------------------------------------
// Start of the character after the one at `index`, or the end of `text`; `index` is a character start or the end.
// --------------------------------------------------------------------------
[[nodiscard]] std::size_t utf8_next(std::string_view text, std::size_t index);

// --------------------------------------------------------------------------
// Start of the character before `index`, or 0; `index` is a character start or the end of `text`.
// --------------------------------------------------------------------------
[[nodiscard]] std::size_t utf8_previous(std::string_view text, std::size_t index);

// --------------------------------------------------------------------------
// `code_point` added to `text` in UTF-8, on 1 to 4 bytes (characters typed in ImGui, io.InputQueueCharacters).
// --------------------------------------------------------------------------
void append_utf8(std::string& text, char32_t code_point);

}   // namespace sle
