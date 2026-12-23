#pragma once

#include "source_text.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Edits of a text by whole statements, in the style of what is around: a statement on its own lines stays on its own
// lines, with the indentation of its new place. The rest of the text is kept as it is.
namespace editor {

// --------------------------------------------------------------------------
// Replacement of a part of a text.
// --------------------------------------------------------------------------
struct TextEdit
{
    TextRange range;
    std::string text;
};

std::string edited(const std::string& text, const TextEdit& edit);

// Several edits of the same text, whose ranges do not overlap, in any order.
std::string edited(const std::string& text, std::vector<TextEdit> edits);

// --------------------------------------------------------------------------
// Statement out of its text, to insert elsewhere: without the indentation of its first line, `\n` between its lines. May
// have comment lines before it, and a comment after it.
// --------------------------------------------------------------------------
struct Fragment
{
    std::string text;
    std::size_t statement = 0;   // byte of the statement in `text`, after its comments
};

// --------------------------------------------------------------------------
// Edit that inserts a fragment. `statement`: byte of the inserted statement in `edit.text`.
// --------------------------------------------------------------------------
struct Insertion
{
    TextEdit edit;
    std::size_t statement = 0;
};

// Byte, in the text once edited, of the statement inserted by `insertion`, one of the edits.
std::size_t inserted_at(const std::vector<TextEdit>& edits, const Insertion& insertion);

// --------------------------------------------------------------------------
// Blanks at the start of the line of a byte.
// --------------------------------------------------------------------------
std::string indentation_at(const SourceText& source, std::size_t offset);

// Line break of the text: that of Windows if it has one.
std::string line_break_of(const SourceText& source);

// --------------------------------------------------------------------------
// Lines of a statement that is alone on them: with the comment that follows it on its last line, and the comment lines
// just above it. The range of the statement itself if something else is on its lines.
// --------------------------------------------------------------------------
TextRange statement_lines(const SourceText& source, const TextRange& statement);

// Nothing else but a comment on the lines of the statement.
bool on_own_lines(const SourceText& source, const TextRange& statement);

// --------------------------------------------------------------------------
// The statement, alone or with its comments (statement_lines).
// --------------------------------------------------------------------------
Fragment fragment_of(const SourceText& source, const TextRange& statement);
Fragment commented_fragment_of(const SourceText& source, const TextRange& statement);

// `fragment` with `indentation` at the start of its lines, except the first one, which follows something.
std::string indented(const std::string& fragment, const std::string& indentation, const std::string& line_break);

// --------------------------------------------------------------------------
// Insertion next to a statement: on lines of its own if that one is, otherwise on the same line.
// --------------------------------------------------------------------------
Insertion insert_before(const SourceText& source, const TextRange& statement, const Fragment& fragment);
Insertion insert_after(const SourceText& source, const TextRange& statement, const Fragment& fragment);

// --------------------------------------------------------------------------
// Insertion as the first statement of a block; `block`: statement that has it. Same place as the opening brace if the
// block is on one line.
// --------------------------------------------------------------------------
Insertion insert_first(const SourceText& source, const TextRange& block, const Fragment& fragment);

// --------------------------------------------------------------------------
// Insertion in a block that has no statement, opened on several lines.
// --------------------------------------------------------------------------
Insertion insert_in_empty(const SourceText& source, const TextRange& block, const Fragment& fragment);

// --------------------------------------------------------------------------
// Removal of a statement: with its lines (statement_lines) and the blank line that would be left twice, if it is alone
// on them; otherwise with the space before it.
// --------------------------------------------------------------------------
TextEdit remove_statement(const SourceText& source, const TextRange& statement);

}   // namespace editor
