#pragma once

#include "source_edit.hpp"
#include "source_text.hpp"

#include <sle/internal/ast.hpp>
#include <sle/internal/schema.hpp>
#include <sle/node_state.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Properties of a node, of a style or of one of their state blocks, read and written in the text of its file. Only the edited property
// changes: the comments and the formatting around it are kept.
namespace editor {

// --------------------------------------------------------------------------
// Property that a node writes in its block, or could write.
// --------------------------------------------------------------------------
struct NodeProperty
{
    std::string name;
    sle::PropKind kind = sle::PropKind::Any;
    std::vector<std::string> keywords;   // of an enumeration, `true` and `false`
    std::string fallback;                // value without it, for the user
    bool parameter = false;              // of the component of the node
    bool written = false;
    std::string value;   // as it is written
};

// --------------------------------------------------------------------------
// Node written at the byte `begin` of its file, anywhere in the document; null if there is none.
// --------------------------------------------------------------------------
const sle::ast::Node* node_at(const sle::ast::Document& document, const SourceText& source, std::size_t begin);

// --------------------------------------------------------------------------
// Block whose properties are edited: that of the node or of the style written at the byte `begin` of its file, or its
// state block.
// --------------------------------------------------------------------------
struct BlockTarget
{
    std::size_t begin = 0;
    sle::NodeState state = sle::NodeState::None;
};

// --------------------------------------------------------------------------
// What a block writes directly, in its order; what an `if` writes is not there. A state written in several blocks is
// taken as a whole, `statement` being the last one.
// --------------------------------------------------------------------------
struct PropertyBlock
{
    TextRange statement;
    std::vector<const sle::ast::Property*> properties;
    std::vector<const sle::ast::Use*> uses;
    std::vector<const sle::ast::StateBlock*> states;   // none in a state block
};

// None if there is neither node nor style there, or if it does not write this state.
std::optional<PropertyBlock> block_at(const sle::ast::Document& document, const SourceText& source, const BlockTarget& target);

// --------------------------------------------------------------------------
// Properties of a block: those that it writes, in their order (the last one of a property written twice,
// the one that counts), then the others that it accepts: the parameters of its component, and the properties of
// `type`, the builtin type that is drawn.
// --------------------------------------------------------------------------
std::vector<NodeProperty> block_properties(const PropertyBlock& block, const SourceText& source, const std::string& type,
                                           const std::vector<std::string>& parameters);

// --------------------------------------------------------------------------
// Why `value` cannot be the value of a property, or an empty text: it would end its statement (`;`), open or close a
// block, or hide what follows it (comment, string not closed). Whether the property accepts it is for the engine to say.
// --------------------------------------------------------------------------
std::string value_error(std::string_view value);

// --------------------------------------------------------------------------
// Edit that writes `name: value;` in the block: in place of its value if it is written, otherwise after the
// last property or `use` of the block, on a line of its own if the block is written that way.
// --------------------------------------------------------------------------
TextEdit set_property(const SourceText& source, const PropertyBlock& block, const std::string& name, const std::string& value);

// --------------------------------------------------------------------------
// Value to write for a property.
// --------------------------------------------------------------------------
struct PropertyValue
{
    std::string name;
    std::string value;

    bool operator==(const PropertyValue&) const = default;
};

// --------------------------------------------------------------------------
// Text with the values written in the block, an empty one removed. A state block is added with its first property, and
// removed with its last one. The text must be correct.
// --------------------------------------------------------------------------
std::string with_properties(const SourceText& source, const BlockTarget& target, const std::vector<PropertyValue>& values);

// --------------------------------------------------------------------------
// Edit that removes the property from the block, with its line if nothing else is on it; none if it is not
// written.
// --------------------------------------------------------------------------
std::optional<TextEdit> remove_property(const SourceText& source, const PropertyBlock& block, const std::string& name);

// --------------------------------------------------------------------------
// `value`, a number with its unit (`12px`), with another number, rounded to what its unit needs: whole pixels and
// percents, tenths otherwise. Unchanged if it is not a number.
// --------------------------------------------------------------------------
std::string with_number(const std::string& value, double number);

// --------------------------------------------------------------------------
// A negative number has a meaning for the property: not for a size, a gap…, but for a position or a margin.
// --------------------------------------------------------------------------
bool allows_negative(const NodeProperty& property);

}   // namespace editor
