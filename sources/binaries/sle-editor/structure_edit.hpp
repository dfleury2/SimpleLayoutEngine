#pragma once

#include "source_edit.hpp"
#include "source_text.hpp"

#include <sle/internal/ast.hpp>

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Nodes added, removed, moved and copied in the texts of the files. A node written apart (`Row #bar;` in its parent, `Row
// #bar { … }` at file level) is moved by its reference, removed with its definition, and copied in one piece.
namespace editor {

// --------------------------------------------------------------------------
// Text of a file, with its syntax tree.
// --------------------------------------------------------------------------
struct ParsedSource
{
    const SourceText* text = nullptr;
    const sle::ast::Document* tree = nullptr;
};

// --------------------------------------------------------------------------
// Member of a block, in the text of a file: a node or its reference in the block that contains it.
// --------------------------------------------------------------------------
struct MemberPlace
{
    ParsedSource source;
    const std::vector<sle::ast::Member>* block = nullptr;
    std::size_t index = 0;

    [[nodiscard]] TextRange range() const;
};

// --------------------------------------------------------------------------
// Where a node goes: next to another one, or in it, after the others.
// --------------------------------------------------------------------------
enum class Place { Before, After, Inside };

enum class Direction { Up, Down };

// --------------------------------------------------------------------------
// Edits of the files, by the name of the source. `node`: byte of the node to select in the text of `file`, once edited;
// `file` is empty if there is none.
// --------------------------------------------------------------------------
struct FileEdit
{
    std::string file;
    TextEdit edit;
};

struct StructureEdit
{
    std::vector<FileEdit> edits;
    std::string file;
    std::size_t node = 0;
};

// --------------------------------------------------------------------------
// Statement of a member: an `if` with its `else`.
// --------------------------------------------------------------------------
TextRange member_range(const SourceText& source, const sle::ast::Member& member);

// --------------------------------------------------------------------------
// Files of a layout, for the edits below. A node is given by the byte of its statement (that of its definition if it is
// written apart), as in LayoutNode::place. The texts must be correct: the edits are not checked here, the engine does it.
// --------------------------------------------------------------------------
class Structure
{
  public:
    explicit Structure(std::vector<ParsedSource> sources) : sources_(std::move(sources)) {}

    // Node written at the byte `begin` of the file; null if there is none.
    [[nodiscard]] const sle::ast::Node* node(const std::string& file, std::size_t begin) const;

    // Place of the node in the block of its parent: its statement, or its reference. None for a root.
    [[nodiscard]] std::optional<MemberPlace> member(const std::string& file, std::size_t begin) const;

    // Text of the node in one piece, those written apart put back in it.
    [[nodiscard]] std::string copy(const std::string& file, std::size_t begin) const;

    // Edits; none (empty) if it cannot be done: next to a root, a root itself, no neighbor in this direction.
    // `insert`: nodes of `text`, without the identifiers already used.
    [[nodiscard]] StructureEdit insert(const std::string& text, const std::string& file, std::size_t begin, Place place) const;
    [[nodiscard]] StructureEdit remove(const std::string& file, std::size_t begin) const;
    [[nodiscard]] StructureEdit move(const std::string& file, std::size_t begin, const std::string& target_file, std::size_t target_begin,
                                     Place place) const;
    // Past the next node, `if` or `for` of its block.
    [[nodiscard]] StructureEdit shift(const std::string& file, std::size_t begin, Direction direction) const;
    // In a new node of type `type`, which takes its place.
    [[nodiscard]] StructureEdit wrap(const std::string& file, std::size_t begin, const std::string& type) const;
    // Made the root of a new component, written before the file-level statement that contained it; an instance with its
    // identifier takes its place. The local variables that it reads and the events that it triggers become parameters.
    [[nodiscard]] StructureEdit extract(const std::string& file, std::size_t begin, const std::string& component) const;

    // Variables that the node sees and that a style or a component would not: parameters, loops and declarations of the
    // blocks around it.
    [[nodiscard]] std::vector<std::string> locals(const std::string& file, std::size_t begin) const;

  private:
    [[nodiscard]] const ParsedSource* source(const std::string& file) const;

    // Definition, at file level, of a node written apart, and its file.
    struct Definition
    {
        ParsedSource source;
        const sle::ast::Node* node = nullptr;
    };
    [[nodiscard]] std::optional<Definition> definition(const std::string& id) const;

    // What the members of a block read: names of the variables, and events with whether they give a value.
    struct Reads
    {
        std::vector<std::string> variables;
        std::map<std::string, bool> events;
    };
    void add_reads(const std::vector<sle::ast::Member>& block, Reads& reads) const;
    [[nodiscard]] StructureEdit replaced(const MemberPlace& place, const std::string& text) const;

    [[nodiscard]] Fragment whole(const ParsedSource& source, const sle::ast::Node& node) const;
    [[nodiscard]] std::optional<Insertion> insertion(const Fragment& fragment, const ParsedSource& source, const sle::ast::Node& target,
                                                     Place place, std::string& file) const;
    void remove_definitions(const std::vector<sle::ast::Member>& body, std::vector<FileEdit>& edits) const;
    [[nodiscard]] StructureEdit moved(const MemberPlace& from, const Insertion& to, const std::string& to_file, const std::string& file,
                                      std::size_t begin) const;
    [[nodiscard]] std::string with_free_ids(const std::string& text) const;

    std::vector<ParsedSource> sources_;
};

// --------------------------------------------------------------------------
// Names of the variables read by an expression.
// --------------------------------------------------------------------------
std::vector<std::string> variables_of(const sle::ast::Expr& expression);

// --------------------------------------------------------------------------
// The text has one node or more, and nothing else: it can be pasted.
// --------------------------------------------------------------------------
bool has_only_nodes(const std::string& text);

// --------------------------------------------------------------------------
// `id`, or with the first free number after it (`bar-2`).
// --------------------------------------------------------------------------
std::string free_id(const std::string& id, std::span<const std::string> used);

// --------------------------------------------------------------------------
// Builtin type whose children are drawn.
// --------------------------------------------------------------------------
bool takes_children(const std::string& type);

// --------------------------------------------------------------------------
// The language allows a node of builtin type `type` in a `parent`: the rules of the menus, of the tabs and of the trees.
// --------------------------------------------------------------------------
bool allows_child(const std::string& parent, const std::string& type);

// --------------------------------------------------------------------------
// Builtin types that can be added to a layout, and the text of a new node, with what it needs to be seen.
// --------------------------------------------------------------------------
std::vector<std::string> new_node_types();
std::string new_node(const std::string& type);

}   // namespace editor
