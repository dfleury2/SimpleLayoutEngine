#include <sle/internal/markup.hpp>
#include <sle/internal/parser.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <utility>
#include <variant>

namespace sle {

namespace {

// Name of the tag that contains its properties: a keyword, so never the name of a style.
constexpr std::string_view kStyleTag = "style";

constexpr std::string_view kSpaces = " \t\r\n";

// Tags `<style …>` remembered from a frame to the next one: more than a screen shows.
constexpr std::size_t kRememberedTags = 4096;

// --------------------------------------------------------------------------
bool is_name_start(const char c)
{
    return (c >= 'a' && c <= 'z') || c == '_';
}

// --------------------------------------------------------------------------
bool is_name_character(const char c)
{
    return is_name_start(c) || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
}

// --------------------------------------------------------------------------
void warn_once(std::vector<std::string>& warnings, std::string message)
{
    if (std::ranges::find(warnings, message) == warnings.end()) {
        warnings.push_back(std::move(message));
    }
}

}   // namespace

// --------------------------------------------------------------------------
bool is_predefined_tag(const std::string_view name)
{
    static constexpr std::array<std::string_view, 4> kNames{"b", "i", "u", "s"};

    return std::ranges::find(kNames, name) != kNames.end();
}

// --------------------------------------------------------------------------
std::optional<MarkupToken> read_tag(const std::string_view text)
{
    if (!text.starts_with('<')) {
        return std::nullopt;
    }

    // Name, after `<` or `</`.
    const bool closing = text.starts_with("</");
    const std::size_t name_start = closing ? 2 : 1;
    if (name_start >= text.size() || !is_name_start(text[name_start])) {
        return std::nullopt;
    }
    std::size_t name_end = name_start + 1;
    while (name_end < text.size() && is_name_character(text[name_end])) {
        ++name_end;
    }
    const std::string_view name = text.substr(name_start, name_end - name_start);

    // End of the tag: a '<' before it starts something else.
    const std::size_t tag_end = text.find_first_of("<>", name_end);
    if (tag_end == std::string_view::npos || text[tag_end] == '<') {
        return std::nullopt;
    }

    // Only `<style …>` has something after its name, separated by a space.
    const std::string_view properties = text.substr(name_end, tag_end - name_end);
    if (!properties.empty()) {
        const bool separated = kSpaces.find(properties.front()) != std::string_view::npos;
        if (closing || name != kStyleTag || !separated) {
            return std::nullopt;
        }
    }

    return MarkupToken{
        .kind = closing ? MarkupToken::Kind::Close : MarkupToken::Kind::Open,
        .source = std::string(text.substr(0, tag_end + 1)),
        .name = std::string(name),
        .properties = std::string(properties),
    };
}

// --------------------------------------------------------------------------
std::vector<MarkupToken> split_markup(const std::string_view text)
{
    std::vector<MarkupToken> tokens;
    std::size_t text_start = 0;   // characters not yet in a token

    // Characters up to `end`, if any.
    const auto add_text = [&](const std::size_t end) {
        if (end > text_start) {
            tokens.push_back({
                .kind = MarkupToken::Kind::Text,
                .source = std::string(text.substr(text_start, end - text_start)),
            });
        }
    };

    // Each '<' starts a tag, or is a character of the text.
    std::size_t index = text.find('<');
    while (index != std::string_view::npos) {
        std::size_t next = index + 1;
        if (auto tag = read_tag(text.substr(index))) {
            add_text(index);
            next = index + tag->source.size();
            text_start = next;
            tokens.push_back(std::move(*tag));
        }
        index = text.find('<', next);
    }
    add_text(text.size());

    return tokens;
}

// --------------------------------------------------------------------------
std::string unescape_markup(const std::string_view text)
{
    static constexpr std::array<std::pair<std::string_view, char>, 2> kEscapes{{{"&lt;", '<'}, {"&amp;", '&'}}};

    std::string result;
    result.reserve(text.size());
    for (std::size_t index = 0; index < text.size();) {
        const std::string_view rest = text.substr(index);
        const auto escape = std::ranges::find_if(kEscapes, [&](const auto& candidate) { return rest.starts_with(candidate.first); });
        if (escape != kEscapes.end()) {
            result += escape->second;
            index += escape->first.size();
        }
        else {
            result += rest.front();
            ++index;
        }
    }

    return result;
}

// --------------------------------------------------------------------------
TagProperties parse_tag_properties(std::string_view source)
{
    // Literal value: a number, a color, a string, a symbol, or `rgb(…)` of literals.
    const auto is_literal = [](const ast::Expr& value, const auto& self) -> bool {
        if (const auto* rgb = value.get<ast::Rgb>()) {
            return std::ranges::all_of(rgb->args, [&](const ast::Expr& argument) { return self(argument, self); });
        }
        return value.is<ast::Literal>() || value.is<ast::Symbol>();
    };

    TagProperties result;
    while (true) {
        // Next property, without the spaces before it; only spaces: the end.
        const std::size_t start = source.find_first_not_of(kSpaces);
        if (start == std::string_view::npos) {
            return result;
        }
        source.remove_prefix(start);
        const std::size_t end = source.find(';');
        const std::string_view written = source.substr(0, end);
        source.remove_prefix(std::min(source.size(), written.size() + 1));

        if (end == std::string_view::npos) {
            warn_once(result.warnings, fmt::format("markup: ';' expected after '{}': property ignored", written));
            continue;
        }

        // Read alone by the parser of the layouts, in a style, so that an error only loses this property.
        ast::Document document;
        std::vector<Diagnostic> diagnostics;
        const bool parsed = parse_document(fmt::format("style tag {{ {}; }}", written), {}, document, diagnostics);
        const auto* style = parsed && document.statements.size() == 1 ? std::get_if<ast::Style>(&document.statements.front()) : nullptr;
        auto* property = style && style->body.size() == 1 ? std::get_if<ast::Property>(&style->body.front()) : nullptr;
        if (!property) {
            warn_once(result.warnings, fmt::format("markup: '{}' is not a property: ignored", written));
            continue;
        }

        if (!std::ranges::all_of(property->values, [&](const ast::Expr& value) { return is_literal(value, is_literal); })) {
            warn_once(result.warnings, fmt::format("markup: literal value expected in '{}': property ignored", written));
            continue;
        }
        result.properties.push_back(*property);
    }
}

// --------------------------------------------------------------------------
const TagProperties& TagPropertiesMemory::read(const std::string& source)
{
    if (const auto known = recent_.find(source); known != recent_.end()) {
        return known->second;
    }

    // Room for one more: the older results are forgotten.
    if (recent_.size() >= capacity_) {
        older_ = std::exchange(recent_, {});
    }

    // Read before, or for the first time.
    if (auto known = older_.extract(source)) {
        return recent_.insert(std::move(known)).position->second;
    }

    return recent_.emplace(source, parse_tag_properties(source)).first->second;
}

// --------------------------------------------------------------------------
Markup parse_markup(const std::string_view text, const StyleSheet& styles)
{
    Markup markup;
    const std::vector<MarkupToken> tokens = split_markup(text);

    // Tags that have both ends; the others stay in the text.
    std::vector<bool> paired(tokens.size(), false);
    std::vector<std::size_t> open;   // tokens of the open tags, the innermost last
    for (std::size_t index = 0; index < tokens.size(); ++index) {
        const MarkupToken& token = tokens[index];
        if (token.kind == MarkupToken::Kind::Text) {
            continue;
        }

        if (token.name != kStyleTag && !is_predefined_tag(token.name) && !styles.contains(token.name)) {
            warn_once(markup.warnings, fmt::format("markup: unknown tag '{}', neither a style nor b, i, u, s or style", token.name));
        }
        else if (token.kind == MarkupToken::Kind::Open) {
            open.push_back(index);
        }
        else if (!open.empty() && tokens[open.back()].name == token.name) {
            paired[open.back()] = true;
            paired[index] = true;
            open.pop_back();
        }
        else {
            warn_once(markup.warnings, fmt::format("markup: '{}' does not close the last open tag", token.source));
        }
    }
    for (const std::size_t index : open) {
        warn_once(markup.warnings, fmt::format("markup: '{}' is never closed", tokens[index].source));
    }

    // Characters added to the last run if it has the same tag.
    std::optional<std::size_t> current;   // innermost open tag
    const auto add_text = [&](const std::string& added) {
        if (!markup.runs.empty() && markup.runs.back().tag == current) {
            markup.runs.back().text += added;
            return;
        }
        markup.runs.push_back({
            .text = added,
            .tag = current,
        });
    };

    // Tags and runs, in the order of the text.
    for (std::size_t index = 0; index < tokens.size(); ++index) {
        const MarkupToken& token = tokens[index];
        if (token.kind == MarkupToken::Kind::Text) {
            add_text(unescape_markup(token.source));
        }
        else if (!paired[index]) {
            add_text(token.source);
        }
        else if (token.kind == MarkupToken::Kind::Close) {
            current = markup.tags[*current].parent;
        }
        else {
            thread_local TagPropertiesMemory memory(kRememberedTags);
            const TagProperties& written = memory.read(token.properties);
            for (const std::string& warning : written.warnings) {
                warn_once(markup.warnings, warning);
            }
            markup.tags.push_back({
                .name = token.name,
                .properties = written.properties,
                .parent = current,
            });
            current = markup.tags.size() - 1;
        }
    }

    return markup;
}

}   // namespace sle
