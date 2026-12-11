#pragma once

#include <sle/engine.hpp>
#include <sle/internal/assets.hpp>
#include <sle/internal/ast.hpp>
#include <sle/internal/stylesheet.hpp>

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Loaded program: files loaded together, references resolved, checked against the host registrations.
namespace sle {

// --------------------------------------------------------------------------
using Actions = std::unordered_map<std::string, ActionSpec>;

// --------------------------------------------------------------------------
// Files loaded together, references resolved.
// --------------------------------------------------------------------------
struct Program
{
    StyleSheet styles;   // style name { … } and style Type { … } of the files
    std::unordered_map<std::string, ast::Component> components;
    std::unordered_map<std::string, ast::Declaration> variables;   // file level
    std::unordered_map<std::string, ast::Node> nodes;              // file-level nodes, references resolved
    std::unordered_set<std::string> referenced;                    // file-level nodes that are referenced
    std::vector<std::string> roots;                                // nodes of the main file that are not referenced
    const TypeRegistry* types = &builtin_registry();               // types of the nodes, those of the Engine
};

// --------------------------------------------------------------------------
// Type of the root of a component, or nothing if its body does not start with a node (a reference not resolved
// gives its type).
// --------------------------------------------------------------------------
std::optional<std::string> component_root_type(const ast::Component& component);

// --------------------------------------------------------------------------
// Type drawn for a node of type `type`: its own, or that of the root of the instantiated component, through
// the components whose root is a component.
// --------------------------------------------------------------------------
std::string instance_type(const Program& program, const std::string& type);

// --------------------------------------------------------------------------
// "an Overlay", "a Dialog", "a ContextMenu", "a Menu" or "a MenuItem" if `node` is one, or an instance of a component
// whose root is one: not a root nor a screen. Empty otherwise.
// --------------------------------------------------------------------------
std::string floating_name(const Program& program, const ast::Node& node);

// --------------------------------------------------------------------------
// Data document of the strict mode, if requested.
// --------------------------------------------------------------------------
using StrictData = std::optional<std::reference_wrapper<const nlohmann::json>>;

// --------------------------------------------------------------------------
// Loading: reading of the files, imports, resolution of the references and checks against the types of `types`
// (kept by `out`, which must not outlive it), with those of the strict mode if `data` is given.
// --------------------------------------------------------------------------
bool load_program(const std::vector<ast::Document>& documents, const Assets& assets, const Actions& actions, const TypeRegistry& types,
                  const StrictData& data, Program& out, std::vector<Diagnostic>& diagnostics);

// --------------------------------------------------------------------------
// Strict mode: names and fields that are read, at all levels, looked up in `data` for the whole
// program, including branches not taken and components never instantiated. Errors are added to `diagnostics`,
// once each; returns true if there are none. `data` is not kept.
// --------------------------------------------------------------------------
bool check_data(const Program& program, const nlohmann::json& data, std::vector<Diagnostic>& diagnostics);

// --------------------------------------------------------------------------
// What an expression may refer to in the data document, for the strict mode: possible values, one per element of
// the traversed arrays. Empty: unknown (computation, literal, empty array), nothing to check below.
// --------------------------------------------------------------------------
using DataShape = std::vector<std::reference_wrapper<const nlohmann::json>>;

// --------------------------------------------------------------------------
// Possible values of either of two expressions; unknown if one of them is.
// --------------------------------------------------------------------------
DataShape either_shape(DataShape first, const DataShape& second);

// --------------------------------------------------------------------------
// Text of an expression that reads data, for diagnostics: `$song.title`, `$bars[…]`, `(…)` for another one.
// --------------------------------------------------------------------------
std::string data_path_text(const ast::Expr& expression);

}   // namespace sle
