#pragma once

#include <sle/internal/program.hpp>
#include <sle/internal/schema.hpp>

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Loading stage: Loader, called by load_program (resolve.cpp).
namespace sle {

// --------------------------------------------------------------------------
// True if `style` may write `name`: directly, in a state block, or through a used style; a style named by a
// variable may write anything. `depth`: styles already traversed, a circular use stopping the search.
// --------------------------------------------------------------------------
bool may_write(const StyleSheet& sheet, const ast::Style* style, const std::string& name, int depth = 0);

// --------------------------------------------------------------------------
class Loader
{
  public:
    Loader(const Assets& assets, const Actions& actions, Program& program, std::vector<Diagnostic>& diagnostics)
        : assets_(assets), actions_(actions), program_(program), diagnostics_(diagnostics)
    {
    }

    bool ok() const { return ok_; }

    // ----------------------------------------------------------------------
    // Collection of the file-level definitions of all the files (free order).
    // ----------------------------------------------------------------------
    void collect(const std::vector<ast::Document>& documents);

    // ----------------------------------------------------------------------
    // References: each definition is referenced at most once, with the same type.
    // ----------------------------------------------------------------------
    void resolve_references();

    // ----------------------------------------------------------------------
    // Checks: types, properties, symbols, styles, actions, units. Names that are read are only
    // checked in strict mode (check_data).
    // ----------------------------------------------------------------------
    void check();

    // ----------------------------------------------------------------------
    // Type of a value known on loading: unknown when it depends on the global scope, a parameter or
    // a loop.
    // ----------------------------------------------------------------------
    struct StaticType
    {
        enum class Kind { Unknown, Null, Number, Other };

        Kind kind = Kind::Unknown;
        Quantity unit;       // Number: only the unit matters, not the value
        bool zero = false;   // literal 0

        static StaticType unknown() { return {}; }
        static StaticType other() { return {.kind = Kind::Other}; }
        static StaticType number(const Quantity& quantity, const bool zero = false)
        {
            return {
                .kind = Kind::Number,
                .unit = quantity,
                .zero = zero,
            };
        }

        // Same kind and same unit.
        bool operator==(const StaticType& other) const { return kind == other.kind && same_unit(unit, other.unit) && zero == other.zero; }
    };
    using StaticTypes = std::vector<StaticType>;   // one per value of the variable

    // Visible variables per scope, with their types at the checked place (a single one, unknown: parameter,
    // loop variable, `$value`).
    using ScopeTypes = std::unordered_map<std::string, StaticTypes>;
    using Scopes = std::vector<ScopeTypes>;

    // ----------------------------------------------------------------------
    // Type of an expression known on loading, in `scopes`; the file-level variables are typed on demand.
    // ----------------------------------------------------------------------
    StaticType infer(const ast::Expr& expression, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Colors of a call `lighten`, `darken` or `mix` (names of the engine), amount in %.
    // ----------------------------------------------------------------------
    void check_color_function(const ast::ColorFunction& function, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // After an `if`: types of `scope` and `other`, the scopes left by its two branches; unknown for a
    // variable created by only one or whose types differ.
    // ----------------------------------------------------------------------
    static void merge_branches(ScopeTypes& scope, const ScopeTypes& other);

  private:
    static StaticTypes unknown_types() { return {StaticType::unknown()}; }

    using OptComponent = std::optional<std::reference_wrapper<const ast::Component>>;

    static inline const std::string kBindMessage = "bind: not supported yet, use value and on change";

    // ----------------------------------------------------------------------
    void error(const ast::Pos& pos, std::string message);

    // ----------------------------------------------------------------------
    // Definition added to its table, unless its name is already defined.
    // ----------------------------------------------------------------------
    template <class T>
    void add(std::unordered_map<std::string, T>& map, const std::string& name, const T& definition, const std::string& what);

    // ----------------------------------------------------------------------
    // References written in `members`: defined, with the same type, referenced once.
    // ----------------------------------------------------------------------
    void count_references(const std::vector<ast::Member>& members);

    // ----------------------------------------------------------------------
    // References of `members` replaced by their node; `stack`: nodes being resolved, against cycles.
    // ----------------------------------------------------------------------
    void resolve(std::vector<ast::Member>& members, std::vector<std::string>& stack);

    // ----------------------------------------------------------------------
    // True if the component `name` is the root of its own body, directly or through the roots of other components.
    // ----------------------------------------------------------------------
    bool roots_itself(const std::string& name) const;

    // ----------------------------------------------------------------------
    // Circular dependencies between file-level variables; the name of a variable in its own value
    // refers to the global scope.
    // ----------------------------------------------------------------------
    void check_cycles();

    // ----------------------------------------------------------------------
    // Units of the computations and comparisons of an expression, and the colors of its color functions.
    // ----------------------------------------------------------------------
    void check_expr(const ast::Expr& expression, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Units of a computation or a comparison, when those of both operands are known.
    // ----------------------------------------------------------------------
    template <class Node, class Compatible>
    void check_operands(const Node& node, const ast::Pos& pos, const Scopes& scopes, Compatible&& compatible);

    // ----------------------------------------------------------------------
    // Types of a variable: scopes from the innermost to the outermost, then file level; unknown for the
    // global scope.
    // ----------------------------------------------------------------------
    StaticTypes variable_types(const std::string& name, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Types of the values of a list, a variable declared with several values giving its own.
    // ----------------------------------------------------------------------
    std::vector<StaticType> infer_list(const std::vector<ast::Expr>& values, const Scopes& scopes);

    // ----------------------------------------------------------------------
    StaticType infer_var(const ast::Var& variable, const Scopes& scopes);

    // ----------------------------------------------------------------------
    StaticType infer_arithmetic(const ast::Arithmetic& arithmetic, const Scopes& scopes);

    // ----------------------------------------------------------------------
    StaticType infer_coalesce(const ast::Coalesce& coalesce, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Type common to both values; something other than a number if they differ.
    // ----------------------------------------------------------------------
    StaticType infer_conditional(const ast::Conditional& conditional, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Units of the numbers of a property, when they are known on loading; the others are checked
    // when drawing.
    // ----------------------------------------------------------------------
    void check_units(const ast::Property& property, const PropSpec& spec, const Scopes& scopes);

    // ----------------------------------------------------------------------
    void check_values(const std::vector<ast::Expr>& values, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Type used to check the properties of a node: its own, or the root of the instantiated component.
    // ----------------------------------------------------------------------
    std::string effective_type(const ast::Node& node, OptComponent& instance) const;

    // ----------------------------------------------------------------------
    // Property of a node of type `type`, or parameter of the instantiated component.
    // ----------------------------------------------------------------------
    void check_property(const ast::Property& property, const std::string& type, const OptComponent& instance, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // `max - min` of a Slider multiple of its `step`, when the three are known on loading.
    // ----------------------------------------------------------------------
    void check_slider(const ast::Node& node);

    // ----------------------------------------------------------------------
    // Values of a `use`: known style names or `null`; a variable is only checked when drawing.
    // ----------------------------------------------------------------------
    void check_use(const ast::Use& use, const Scopes& scopes);

    // ----------------------------------------------------------------------
    // Body of a style: its `use`, its properties, and the uniqueness of the latter; its state blocks in the same
    // way, `on_use` then being called with true.
    // ----------------------------------------------------------------------
    template <class OnUse, class OnProperty>
    void check_style_body(const ast::Style& style, OnUse&& on_use, OnProperty&& on_property);

    // ----------------------------------------------------------------------
    template <class OnUse, class OnProperty>
    void check_state_block(const ast::StateBlock& block, const Scopes& scopes, OnUse&& on_use, OnProperty&& on_property);

    // ----------------------------------------------------------------------
    // An Overlay or a Dialog has no state.
    // ----------------------------------------------------------------------
    void check_state_type(const ast::StateBlock& block, const std::string& type);

    // ----------------------------------------------------------------------
    // Place of `child` written in a node of type `parent`: a ContextMenu and a Menu only contain MenuItem, Menu and
    // Separator nodes, a MenuItem nothing; a MenuItem or a Menu is only in one of them; a ContextMenu is neither in
    // an Overlay nor in a Dialog, and once per block (`context_menus`: those already written in it).
    // ----------------------------------------------------------------------
    void check_menu_child(const ast::Node& child, const std::string& parent, int& context_menus);

    // ----------------------------------------------------------------------
    // Place of `child` written in a node of type `parent`: a Tabs only contains Tab nodes and floating nodes, and a
    // Tab is only in a Tabs.
    // ----------------------------------------------------------------------
    void check_tab_child(const ast::Node& child, const std::string& parent);

    // ----------------------------------------------------------------------
    // Place of `child` written in a node of type `parent`: a Tree only contains TreeItem nodes and floating nodes,
    // and a TreeItem is only in a Tree or another TreeItem.
    // ----------------------------------------------------------------------
    void check_tree_child(const ast::Node& child, const std::string& parent);

    // ----------------------------------------------------------------------
    void check_once(const ast::Property& property, std::unordered_set<std::string>& names);

    // ----------------------------------------------------------------------
    // Properties of the styles written in `use`, and of those they use, checked on `type`.
    // ----------------------------------------------------------------------
    void check_used_styles(const ast::Use& use, const std::string& type, bool in_state = false);

    // ----------------------------------------------------------------------
    // Block read from top to bottom: its variables are created in the last scope.
    // ----------------------------------------------------------------------
    void check_members(const std::vector<ast::Member>& members, const std::string& type, const OptComponent& instance, Scopes& scopes,
                       const OptComponent& component);

    // ----------------------------------------------------------------------
    void check_handler(const ast::Handler& handler, const std::string& type, const OptComponent& instance, const Scopes& scopes,
                       const OptComponent& component);

    // ----------------------------------------------------------------------
    // Type of an action argument when it is known on loading: literal, interpolated string, symbol,
    // color, `$value` of a builtin type, number whose unit is known. Returns the rejection, or nothing if the
    // argument is suitable or will only be checked on the call.
    // ----------------------------------------------------------------------
    std::optional<std::string> arg_type_error(const ast::Expr& expression, ParamType expected, IntRange range, const std::string& type,
                                              const std::string& event, const Scopes& scopes);

    // ----------------------------------------------------------------------
    void check_node(const ast::Node& node, Scopes& scopes, const OptComponent& component);

    const Assets& assets_;
    const Actions& actions_;
    Program& program_;
    std::vector<Diagnostic>& diagnostics_;
    std::vector<std::string> main_nodes_;
    std::unordered_set<std::string> inferring_;   // file-level variables being typed
    bool ok_ = true;
};

}   // namespace sle
