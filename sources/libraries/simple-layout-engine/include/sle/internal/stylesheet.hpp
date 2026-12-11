#pragma once

#include <sle/internal/ast.hpp>
#include <sle/internal/schema.hpp>

#include <sle/engine.hpp>

#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

// Style sheet: styles as they are written, named (`style name { … }`) and of a type (`style Type { … }`). Static: no
// expression is evaluated, the Builder evaluates the values and applies the styles.
namespace sle {

// --------------------------------------------------------------------------
class StyleSheet
{
  public:
    using Table = std::unordered_map<std::string, ast::Style>;

    // ----------------------------------------------------------------------
    // Check of the value of a property written in a style, against the property of the type that uses it.
    // Returns false if it adds an error.
    // ----------------------------------------------------------------------
    using CheckValue = std::function<bool(const ast::Property& prop, const PropSpec& spec)>;

    // ----------------------------------------------------------------------
    // Style of a type: its name starts with an uppercase letter.
    // ----------------------------------------------------------------------
    static bool is_type_style(const std::string& name);

    // ----------------------------------------------------------------------
    // Adds a named style or a style of a type; a name already defined is an error, the first definition stays.
    // ----------------------------------------------------------------------
    bool add(const ast::Style& style, std::vector<Diagnostic>& diagnostics);

    // ----------------------------------------------------------------------
    // Named style, or style of a type; null if absent.
    // ----------------------------------------------------------------------
    [[nodiscard]] const ast::Style* find(const std::string& name) const;
    [[nodiscard]] const ast::Style* find_type(const std::string& type) const;

    [[nodiscard]] bool contains(const std::string& name) const { return find(name) != nullptr; }
    [[nodiscard]] const Table& named() const { return named_; }
    [[nodiscard]] const Table& typed() const { return typed_; }
    [[nodiscard]] bool empty() const { return named_.empty() && typed_.empty(); }

    // ----------------------------------------------------------------------
    // Calls `f` on the `use` of a style, including those of its state blocks.
    // ----------------------------------------------------------------------
    template <class F>
    static void for_each_use(const ast::Style& style, F&& f);

    // ----------------------------------------------------------------------
    // Calls `f` on the name and place of the styles written in `use`, including branches not taken; a name read
    // from a variable is not known here.
    // ----------------------------------------------------------------------
    template <class F>
    static void for_each_style(const ast::Use& use, F&& f);

    // ----------------------------------------------------------------------
    // Named styles that use each other in a loop, through written names: one error per loop.
    // ----------------------------------------------------------------------
    bool check_cycles(std::vector<Diagnostic>& diagnostics) const;

    // ----------------------------------------------------------------------
    // Styles written in `use`, and those they use, for a node of type `type`: properties applicable to the type,
    // their values checked by `check`, state blocks allowed (neither in a state block, `in_state`, nor in an
    // Overlay or a Dialog). A style reached twice is checked once; unknown names are ignored (reported where
    // `use` is written). The type is looked up in `types`.
    // ----------------------------------------------------------------------
    bool check_used(const ast::Use& use, const std::string& type, bool in_state, const CheckValue& check,
                    std::vector<Diagnostic>& diagnostics, const TypeRegistry& types = builtin_registry()) const;

  private:
    // ----------------------------------------------------------------------
    // `origin`: place of the checked `use`; `chain`: styles traversed since, for messages.
    // ----------------------------------------------------------------------
    bool check_used(const ast::Use& use, const ast::Pos& origin, const std::string& type, const std::string& chain, bool in_state,
                    std::unordered_set<std::string>& seen, const CheckValue& check, std::vector<Diagnostic>& diagnostics,
                    const TypeRegistry& types) const;

    // ----------------------------------------------------------------------
    static bool check_property(const ast::Property& prop, const std::string& path, const ast::Pos& origin, const std::string& type,
                               const CheckValue& check, std::vector<Diagnostic>& diagnostics, const TypeRegistry& types);

    Table named_;
    Table typed_;
};

// --------------------------------------------------------------------------
template <class F>
void StyleSheet::for_each_use(const ast::Style& style, F&& f)
{
    for (const auto& item : style.body) {
        if (const auto* use = std::get_if<ast::Use>(&item)) {
            f(*use);
        }
        else if (const auto* block = std::get_if<ast::StateBlock>(&item)) {
            for (const auto& nested : block->items) {
                if (const auto* state_use = std::get_if<ast::Use>(&nested)) {
                    f(*state_use);
                }
            }
        }
    }
}

// --------------------------------------------------------------------------
template <class F>
void StyleSheet::for_each_style(const ast::Use& use, F&& f)
{
    for (const auto& value : use.values) {
        ast::for_each_alternative(value, [&](const ast::Expr& e) {
            if (const auto* symbol = e.get<ast::Symbol>()) {
                f(symbol->name, e.pos);
            }
        });
    }
}

}   // namespace sle
