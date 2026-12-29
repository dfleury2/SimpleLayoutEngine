#pragma once

#include <sle/internal/ast.hpp>
#include <sle/internal/stylesheet.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Tags in a displayed text, read with `markup: true;` (language, `markup`): `<name>` … `</name>`, the name being that of
// a style, and `<style …>` … `</style>`. Only the structure of the text: the styles are applied by the Builder.
namespace sle {

// --------------------------------------------------------------------------
// Tags that exist without a style of the layout: `b`, `i`, `u` and `s`.
// --------------------------------------------------------------------------
[[nodiscard]] bool is_predefined_tag(std::string_view name);

// --------------------------------------------------------------------------
// Piece of a text: characters, or a well-formed tag, known or not.
// --------------------------------------------------------------------------
struct MarkupToken
{
    enum class Kind { Text, Open, Close };

    Kind kind = Kind::Text;
    std::string source;       // as written, `&lt;` and `&amp;` included
    std::string name;         // of a tag
    std::string properties;   // of `<style …>`, between `style` and `>`

    bool operator==(const MarkupToken&) const = default;
};

// --------------------------------------------------------------------------
// Well-formed tag at the start of `text`, or nothing: the `<` is then an ordinary character.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<MarkupToken> read_tag(std::string_view text);

// --------------------------------------------------------------------------
// Pieces of `text`, in order; their sources, end to end, give the text back.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<MarkupToken> split_markup(std::string_view text);

// --------------------------------------------------------------------------
// Characters of a text without tags: `&lt;` gives `<`, `&amp;` gives `&`, any other `&` stays.
// --------------------------------------------------------------------------
[[nodiscard]] std::string unescape_markup(std::string_view text);

// --------------------------------------------------------------------------
// Properties written in a `<style …>`, each one ended by `;`. One that is badly written, or whose values are not
// literal (variable, computation), is ignored with a warning. Their names and the types of their values are not
// checked; their positions are not those of the layout.
// --------------------------------------------------------------------------
struct TagProperties
{
    std::vector<ast::Property> properties;
    std::vector<std::string> warnings;
};
[[nodiscard]] TagProperties parse_tag_properties(std::string_view source);

// --------------------------------------------------------------------------
// Results of parse_tag_properties already computed: the tree is built again at each frame, with the same texts. The
// oldest ones are forgotten, `capacity` of them at a time, when the texts keep changing.
// --------------------------------------------------------------------------
class TagPropertiesMemory
{
  public:
    explicit TagPropertiesMemory(const std::size_t capacity) : capacity_(capacity) {}

    // Properties of `source`, valid until the next call.
    const TagProperties& read(const std::string& source);

    // Number of results kept: twice the capacity at most.
    [[nodiscard]] std::size_t size() const { return recent_.size() + older_.size(); }

  private:
    using Results = std::unordered_map<std::string, TagProperties>;

    std::size_t capacity_;
    Results recent_;
    Results older_;   // replaced by `recent_` when it is full; a result read again goes back to `recent_`
};

// --------------------------------------------------------------------------
// Tag opened and closed in a text. `name`: that of a style, a predefined one, or `style`.
// --------------------------------------------------------------------------
struct MarkupTag
{
    std::string name;
    std::vector<ast::Property> properties;   // of `<style …>`
    std::optional<std::size_t> parent;       // tag that contains it, in Markup::tags, before it
};

// --------------------------------------------------------------------------
// Characters that share the same tags, line breaks included; never empty.
// --------------------------------------------------------------------------
struct MarkupRun
{
    std::string text;
    std::optional<std::size_t> tag;   // innermost one, in Markup::tags; none outside the tags

    bool operator==(const MarkupRun&) const = default;
};

// --------------------------------------------------------------------------
// Text read with its tags. Two tags of the same name are two elements of `tags`: each one has its own frame.
// --------------------------------------------------------------------------
struct Markup
{
    std::vector<MarkupTag> tags;         // in the order of their opening
    std::vector<MarkupRun> runs;         // in the order of the text
    std::vector<std::string> warnings;   // each one once
};

// --------------------------------------------------------------------------
// Reads the tags of `text`, whose names are those of `styles` or predefined. An unknown tag, one never closed, or a
// closing one that does not match the last open tag, stays in the text as it is written, with a warning.
// --------------------------------------------------------------------------
[[nodiscard]] Markup parse_markup(std::string_view text, const StyleSheet& styles);

}   // namespace sle
