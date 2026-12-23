#include "source_edit.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

namespace editor {

namespace {

constexpr std::string_view kBlanks = " \t\r\n";
constexpr std::string_view kIndentation = "    ";
constexpr std::string_view kComment = "//";

// --------------------------------------------------------------------------
std::string_view part(const SourceText& source, const std::size_t begin, const std::size_t end)
{
    return std::string_view(source.text()).substr(begin, end - begin);
}

// --------------------------------------------------------------------------
bool is_blank(const std::string_view text)
{
    return text.find_first_not_of(kBlanks) == std::string_view::npos;
}

// --------------------------------------------------------------------------
bool is_comment(const std::string_view text)
{
    const auto first = text.find_first_not_of(kBlanks);

    return first != std::string_view::npos && text.substr(first).starts_with(kComment);
}

// --------------------------------------------------------------------------
// Edit that only inserts.
// --------------------------------------------------------------------------
TextEdit insertion_at(const std::size_t offset, std::string text)
{
    return {
        .range =
            {
                .begin = offset,
                .end = offset,
            },
        .text = std::move(text),
    };
}

// --------------------------------------------------------------------------
// Byte of the statement of a fragment once indented.
// --------------------------------------------------------------------------
std::size_t indented_statement(const Fragment& fragment, const std::string& indentation, const std::string& line_break)
{
    // With its first character, for the indentation of its line.
    const std::string start = fragment.text.substr(0, fragment.statement + 1);

    return indented(start, indentation, line_break).size() - 1;
}

// --------------------------------------------------------------------------
// Fragment on the line of something else, `before` it and `after` it; a comment at its end needs a line break.
// --------------------------------------------------------------------------
Insertion insert_inline(const SourceText& source, const std::size_t offset, const Fragment& fragment, const std::string& before,
                        const std::string& after)
{
    const std::string indentation = indentation_at(source, offset);
    const std::string line_break = line_break_of(source);
    const std::string last_line = fragment.text.substr(fragment.text.rfind('\n') + 1);   // the whole text if it has one line
    const bool ends_with_comment = last_line.find(kComment) != std::string::npos;
    const std::string separator = ends_with_comment ? line_break + indentation : after;

    return {
        .edit = insertion_at(offset, before + indented(fragment.text, indentation, line_break) + separator),
        .statement = before.size() + indented_statement(fragment, indentation, line_break),
    };
}

// --------------------------------------------------------------------------
// Fragment on lines of its own, after the end of the line `number`.
// --------------------------------------------------------------------------
Insertion insert_after_line(const SourceText& source, const int number, const Fragment& fragment, const std::string& indentation)
{
    const std::string line_break = line_break_of(source);
    const std::string before = line_break + indentation;

    return {
        .edit = insertion_at(source.line(number).end, before + indented(fragment.text, indentation, line_break)),
        .statement = before.size() + indented_statement(fragment, indentation, line_break),
    };
}

// --------------------------------------------------------------------------
Fragment fragment_in(const SourceText& source, const TextRange& range, const std::size_t statement)
{
    const std::string indentation = indentation_at(source, statement);
    Fragment fragment;

    // Its lines without their common indentation; a line less indented keeps what it has.
    const int last = source.line_of(range.end - 1);
    for (int number = source.line_of(range.begin); number <= last; ++number) {
        const TextRange line = source.line(number);
        std::size_t begin = std::max(line.begin, range.begin);
        const bool indented_line = begin == line.begin && part(source, line.begin, line.end).starts_with(indentation);
        if (indented_line) {
            begin += indentation.size();
        }
        if (!fragment.text.empty()) {
            fragment.text += '\n';
        }
        if (statement >= begin && statement < line.end) {
            fragment.statement = fragment.text.size() + (statement - begin);
        }
        const std::size_t end = std::min(line.end, range.end);
        fragment.text += part(source, std::min(begin, end), end);
    }

    return fragment;
}

}   // namespace

// --------------------------------------------------------------------------
std::string edited(const std::string& text, const TextEdit& edit)
{
    return text.substr(0, edit.range.begin) + edit.text + text.substr(edit.range.end);
}

// --------------------------------------------------------------------------
std::string edited(const std::string& text, std::vector<TextEdit> edits)
{
    // From the last one: the positions of the others stay right. What is inserted where a removal starts stays before it.
    std::ranges::sort(edits, std::ranges::greater(), [](const TextEdit& edit) { return std::tuple(edit.range.begin, edit.range.end); });
    std::string result = text;
    for (const TextEdit& edit : edits) {
        result = edited(result, edit);
    }

    return result;
}

// --------------------------------------------------------------------------
std::size_t inserted_at(const std::vector<TextEdit>& edits, const Insertion& insertion)
{
    // Moved by the edits before it.
    std::size_t offset = insertion.edit.range.begin + insertion.statement;
    for (const TextEdit& edit : edits) {
        const bool is_removal = edit.range.end > edit.range.begin;
        if (is_removal && edit.range.end <= insertion.edit.range.begin) {
            offset -= edit.range.end - edit.range.begin;
        }
        if (edit.range.begin < insertion.edit.range.begin) {
            offset += edit.text.size();
        }
    }

    return offset;
}

// --------------------------------------------------------------------------
std::string indentation_at(const SourceText& source, const std::size_t offset)
{
    const std::string_view line = source.line_text(source.line_of(offset));

    return std::string(line.substr(0, std::min(line.find_first_not_of(" \t"), line.size())));
}

// --------------------------------------------------------------------------
std::string line_break_of(const SourceText& source)
{
    return source.text().find("\r\n") != std::string::npos ? "\r\n" : "\n";
}

// --------------------------------------------------------------------------
bool on_own_lines(const SourceText& source, const TextRange& statement)
{
    const TextRange first = source.line(source.line_of(statement.begin));
    const TextRange last = source.line(source.line_of(statement.end - 1));
    const std::string_view after = part(source, statement.end, std::max(last.end, statement.end));

    return is_blank(part(source, first.begin, statement.begin)) && (is_blank(after) || is_comment(after));
}

// --------------------------------------------------------------------------
TextRange statement_lines(const SourceText& source, const TextRange& statement)
{
    if (!on_own_lines(source, statement)) {
        return statement;
    }

    // Comment lines just above.
    int first = source.line_of(statement.begin);
    while (first > 1 && is_comment(source.line_text(first - 1))) {
        --first;
    }

    return {
        .begin = source.line(first).begin,
        .end = source.line(source.line_of(statement.end - 1)).end,
    };
}

// --------------------------------------------------------------------------
Fragment fragment_of(const SourceText& source, const TextRange& statement)
{
    return fragment_in(source, statement, statement.begin);
}

// --------------------------------------------------------------------------
Fragment commented_fragment_of(const SourceText& source, const TextRange& statement)
{
    return fragment_in(source, statement_lines(source, statement), statement.begin);
}

// --------------------------------------------------------------------------
std::string indented(const std::string& fragment, const std::string& indentation, const std::string& line_break)
{
    std::string result;
    for (std::size_t index = 0; index < fragment.size(); ++index) {
        if (fragment[index] != '\n') {
            result += fragment[index];
            continue;
        }

        // A blank line stays empty.
        result += line_break;
        const bool blank_line = index + 1 == fragment.size() || fragment[index + 1] == '\n';
        if (!blank_line) {
            result += indentation;
        }
    }

    return result;
}

// --------------------------------------------------------------------------
Insertion insert_before(const SourceText& source, const TextRange& statement, const Fragment& fragment)
{
    if (!on_own_lines(source, statement)) {
        return insert_inline(source, statement.begin, fragment, "", " ");
    }

    // Above its comments.
    const std::string indentation = indentation_at(source, statement.begin);
    const std::string line_break = line_break_of(source);

    return {
        .edit = insertion_at(statement_lines(source, statement).begin,
                             indentation + indented(fragment.text, indentation, line_break) + line_break),
        .statement = indentation.size() + indented_statement(fragment, indentation, line_break),
    };
}

// --------------------------------------------------------------------------
Insertion insert_after(const SourceText& source, const TextRange& statement, const Fragment& fragment)
{
    if (!on_own_lines(source, statement)) {
        return insert_inline(source, statement.end, fragment, " ", "");
    }

    return insert_after_line(source, source.line_of(statement.end - 1), fragment, indentation_at(source, statement.begin));
}

// --------------------------------------------------------------------------
Insertion insert_first(const SourceText& source, const TextRange& block, const Fragment& fragment)
{
    // The brace ends its line: a new line, indented like the next statement, otherwise more than the block.
    const std::size_t inside = source.text().find('{', block.begin) + 1;
    const int brace_line = source.line_of(inside - 1);
    const TextRange line = source.line(brace_line);
    const std::string_view after_brace = part(source, inside, std::max(line.end, inside));
    if (line.end < block.end && (is_blank(after_brace) || is_comment(after_brace))) {
        const std::size_t next = source.text().find_first_not_of(kBlanks, line.end);
        const bool has_next = next < block.end - 1;
        const std::string indentation =
            has_next ? indentation_at(source, next) : indentation_at(source, block.begin) + std::string(kIndentation);
        return insert_after_line(source, brace_line, fragment, indentation);
    }

    const std::string after = source.text()[inside] == '}' ? " " : "";

    return insert_inline(source, inside, fragment, " ", after);
}

// --------------------------------------------------------------------------
Insertion insert_in_empty(const SourceText& source, const TextRange& block, const Fragment& fragment)
{
    const std::size_t inside = source.text().find('{', block.begin) + 1;
    const std::string_view content = part(source, inside, block.end - 1);
    if (!is_blank(content) || content.find('\n') != std::string_view::npos) {
        return insert_first(source, block, fragment);
    }

    // `{}` opened.
    const std::string outer = indentation_at(source, inside - 1);
    const std::string inner = outer + std::string(kIndentation);
    const std::string line_break = line_break_of(source);
    const std::string before = line_break + inner;

    return {
        .edit =
            {
                .range =
                    {
                        .begin = inside,
                        .end = block.end - 1,
                    },
                .text = before + indented(fragment.text, inner, line_break) + line_break + outer,
            },
        .statement = before.size() + indented_statement(fragment, inner, line_break),
    };
}

// --------------------------------------------------------------------------
TextEdit remove_statement(const SourceText& source, const TextRange& statement)
{
    if (!on_own_lines(source, statement)) {
        const TextRange line = source.line(source.line_of(statement.begin));
        const std::string_view before = part(source, line.begin, statement.begin);
        const bool space_before = before.ends_with(' ') && !is_blank(before);
        return {
            .range =
                {
                    .begin = space_before ? statement.begin - 1 : statement.begin,
                    .end = statement.end,
                },
            .text = {},
        };
    }

    // Between two blank lines, or between a brace and a blank line: one of them goes too.
    const TextRange lines = statement_lines(source, statement);
    int first = source.line_of(lines.begin);
    int last = source.line_of(statement.end - 1);
    const std::string_view above = first > 1 ? source.line_text(first - 1) : std::string_view();
    const std::string_view below = last < source.line_count() ? source.line_text(last + 1) : std::string_view();
    const auto below_start = below.find_first_not_of(kBlanks);
    const bool closes = below_start != std::string_view::npos && below[below_start] == '}';
    const bool opens = above.ends_with('{');
    if (last < source.line_count() && is_blank(below) && (is_blank(above) || opens)) {
        ++last;
    }
    else if (first > 1 && is_blank(above) && closes) {
        --first;
    }

    return {
        .range =
            {
                .begin = source.line(first).begin,
                .end = source.line(last + 1).begin,
            },
        .text = {},
    };
}

}   // namespace editor
