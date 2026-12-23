#pragma once

#include "property_edit.hpp"
#include "source_text.hpp"

#include <sle/internal/ast.hpp>

#include <cstddef>
#include <string>
#include <vector>

// Styles of a node in the text of its file: those it uses, and a new one made of its properties.
namespace editor {

// --------------------------------------------------------------------------
// Named styles used by the block, in their order. Those of an expression (`use ($wide ? large : null);`) are not there.
// --------------------------------------------------------------------------
std::vector<std::string> used_styles(const PropertyBlock& block);

// --------------------------------------------------------------------------
// Text where the block uses the style, after the others, or no longer uses it. The text must be correct.
// --------------------------------------------------------------------------
std::string with_style(const SourceText& source, const BlockTarget& target, const std::string& name, bool used);

// --------------------------------------------------------------------------
// Text where the properties of the node written at the byte `begin` are moved to a new style, which it uses, with their comments. The style
// is written before the file-level statement that contains the node. `node`: byte of the node in the new text.
// --------------------------------------------------------------------------
struct ExtractedStyle
{
    std::string text;
    std::size_t node = 0;
};

ExtractedStyle extract_style(const SourceText& source, std::size_t begin, const std::string& name,
                             const std::vector<std::string>& properties);

// --------------------------------------------------------------------------
// Byte of the file-level statement that contains the byte `offset`.
// --------------------------------------------------------------------------
std::size_t file_statement_at(const sle::ast::Document& document, const SourceText& source, std::size_t offset);

// --------------------------------------------------------------------------
// The language accepts this name for a named style, or for a component. The name may be used already.
// --------------------------------------------------------------------------
bool is_style_name(const std::string& name);
bool is_component_name(const std::string& name);

}   // namespace editor
