#include <sle/internal/call_action.hpp>
#include <sle/internal/loader.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/widget_type.hpp>
#include <sle/theme.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <algorithm>
#include <array>
#include <iterator>
#include <set>
#include <tuple>
#include <utility>

namespace sle {

namespace {

// Components whose root is a component followed at most: beyond, a cycle already reported.
constexpr int kMaxComponentNesting = 32;

// Styles that use each other followed at most: beyond, a circular use already reported.
constexpr int kMaxStyleDepth = 32;

// --------------------------------------------------------------------------
// Calls `function` on each block contained in a member.
// --------------------------------------------------------------------------
template <class M, class F>
void for_each_block(M& member, F&& function)
{
    std::visit(
        [&]<class T>(T& contained) {
            if constexpr (requires { contained.body; }) {
                function(contained.body);
            }
            if constexpr (requires { contained.else_body; }) {
                function(contained.else_body);
            }
        },
        member.variant);
}

// --------------------------------------------------------------------------
bool contains(const std::vector<std::string>& names, const std::string& name)
{
    return std::ranges::find(names, name) != names.end();
}

}   // namespace

// --------------------------------------------------------------------------
void Loader::collect(const std::vector<ast::Document>& documents)
{
    for (std::size_t document = 0; document < documents.size(); ++document) {
        for (const auto& statement : documents[document].statements) {
            std::visit(Overloaded{
                           // Already read.
                           [](const ast::Import&) {},
                           [&](const ast::Style& style) {
                               if (!program_.styles.add(style, diagnostics_)) {
                                   ok_ = false;
                               }
                           },
                           [&](const ast::Component& component) { add(program_.components, component.name, component, "component"); },
                           [&](const ast::Declaration& declaration) { add(program_.variables, declaration.name, declaration, "variable"); },

                           // File-level node: with an identifier; those of the main file may be roots.
                           [&](const ast::Node& node) {
                               if (node.id.empty()) {
                                   error(node.pos, fmt::format("a file-level node must have an identifier ({})", node.type));
                                   return;
                               }
                               add(program_.nodes, node.id, node, "node");
                               if (document == 0) {
                                   main_nodes_.push_back(node.id);
                               }
                           },
                       },
                       statement);
        }
    }
}

// --------------------------------------------------------------------------
void Loader::resolve_references()
{
    // References counted in the nodes and the components.
    for (const auto& [id, node] : program_.nodes) {
        count_references(node.body);
    }
    for (const auto& [name, component] : program_.components) {
        count_references(component.body);
    }

    // References replaced by their node.
    std::unordered_map<std::string, ast::Node> resolved;
    for (const auto& [id, node] : program_.nodes) {
        std::vector<std::string> stack{id};
        ast::Node copy = node;
        resolve(copy.body, stack);
        resolved.emplace(id, std::move(copy));
    }
    for (auto& [name, component] : program_.components) {
        std::vector<std::string> stack;
        resolve(component.body, stack);
    }
    program_.nodes = std::move(resolved);

    // Roots: the nodes of the main file that are not referenced.
    for (const auto& id : main_nodes_) {
        if (!program_.referenced.contains(id)) {
            program_.roots.push_back(id);
        }
    }
}

// --------------------------------------------------------------------------
void Loader::check()
{
    // Components: one root node, its parameters of unknown types, not their own root. An instance in the content of
    // the root may be recursive: the data stops it when drawing.
    for (const auto& [name, component] : program_.components) {
        const auto* root = component.body.size() == 1 ? component.body.front().get<ast::Node>() : nullptr;
        if (!root) {
            error(component.pos, fmt::format("component {} must contain exactly one root node", name));
            continue;
        }
        Scopes scopes(1);
        for (const auto& parameter : component.params) {
            scopes.back().emplace(parameter, unknown_types());
        }
        check_node(*root, scopes, component);
        if (roots_itself(name)) {
            error(component.pos,
                  fmt::format("component {} is its own root: a recursive instance is only allowed inside the root node", name));
        }
    }

    // Each drawable node once: those that are not referenced (the referenced ones are in their parent).
    for (const auto& [id, node] : program_.nodes) {
        if (!program_.referenced.contains(id)) {
            Scopes scopes;
            check_node(node, scopes, std::nullopt);
        }
    }

    // A floating node is not a root.
    for (const auto& id : main_nodes_) {
        const auto& node = program_.nodes.at(id);
        const std::string floating = floating_name(program_, node);
        if (!program_.referenced.contains(id) && !floating.empty()) {
            error(node.pos, fmt::format("#{} is {}, it cannot be a root: reference it in a node", id, floating));
        }
        if (!program_.referenced.contains(id) && instance_type(program_, node.type) == "Tab") {
            error(node.pos, fmt::format("#{} is a Tab, it cannot be a root: reference it in a Tabs", id));
        }
        if (!program_.referenced.contains(id) && instance_type(program_, node.type) == "TreeItem") {
            error(node.pos, fmt::format("#{} is a TreeItem, it cannot be a root: reference it in a Tree", id));
        }
    }

    // File-level variables: their own name refers to the global scope.
    for (const auto& [name, declaration] : program_.variables) {
        inferring_.insert(name);
        check_values(declaration.values, Scopes{});
        inferring_.erase(name);
    }
    check_cycles();
    if (!program_.styles.check_cycles(diagnostics_)) {
        ok_ = false;
    }

    // Named styles: used names, variables and computations once; their properties are checked on each node
    // that uses them. `bind` here and not per node: the style may be named by a variable.
    for (const auto& [name, style] : program_.styles.named()) {
        check_style_body(
            style, [](const ast::Use&, bool) {},
            [&](const ast::Property& property) {
                check_values(property.values, Scopes{});
                if (property.name == Property::bind) {
                    error(property.pos, std::string(kBindMessage));
                }
            });
    }

    // Type styles: a known type that is not a component, their properties checked on that type.
    for (const auto& [type, style] : program_.styles.typed()) {
        if (program_.components.contains(type)) {
            error(style.pos, fmt::format("style {}: a component cannot have a type style", type));
            continue;
        }
        if (!program_.types->contains(type)) {
            error(style.pos, fmt::format("unknown type: {}", type));
            continue;
        }
        for (const auto& item : style.body) {
            if (const auto* block = std::get_if<ast::StateBlock>(&item)) {
                check_state_type(*block, type);
            }
        }
        check_style_body(
            style, [&](const ast::Use& use, const bool in_state) { check_used_styles(use, type, in_state); },
            [&](const ast::Property& property) { check_property(property, type, std::nullopt, Scopes{}); });
    }
}

// --------------------------------------------------------------------------
void Loader::error(const ast::Pos& pos, std::string message)
{
    diagnostics_.push_back({Diagnostic::Severity::Error, pos.file, pos.line, pos.column, std::move(message)});
    ok_ = false;
}

// --------------------------------------------------------------------------
template <class T>
void Loader::add(std::unordered_map<std::string, T>& map, const std::string& name, const T& definition, const std::string& what)
{
    const auto [it, inserted] = map.emplace(name, definition);
    if (!inserted) {
        error(definition.pos, fmt::format("{} '{}' already defined at {}", what, name, it->second.pos.to_string()));
    }
}

// --------------------------------------------------------------------------
void Loader::count_references(const std::vector<ast::Member>& members)
{
    for (const auto& member : members) {
        // Reference: a definition of the same type, referenced once.
        if (const auto* reference = member.get<ast::NodeRef>()) {
            const auto it = program_.nodes.find(reference->id);
            if (it == program_.nodes.end()) {
                error(reference->pos, fmt::format("reference without definition: {} #{}", reference->type, reference->id));
            }
            else if (it->second.type != reference->type) {
                error(reference->pos, fmt::format("reference {} #{}: the definition has type {} ({})", reference->type, reference->id,
                                                  it->second.type, it->second.pos.to_string()));
            }
            if (!program_.referenced.insert(reference->id).second) {
                error(reference->pos, fmt::format("#{} is already referenced: write a component to reuse a subtree", reference->id));
            }
        }

        for_each_block(member, [&](const auto& block) { count_references(block); });
    }
}

// --------------------------------------------------------------------------
void Loader::resolve(std::vector<ast::Member>& members, std::vector<std::string>& stack)
{
    for (auto& member : members) {
        const auto* reference = member.get<ast::NodeRef>();
        if (!reference) {
            for_each_block(member, [&](auto& block) { resolve(block, stack); });
            continue;
        }

        // Without definition or of another type: already reported.
        const auto it = program_.nodes.find(reference->id);
        if (it == program_.nodes.end() || it->second.type != reference->type) {
            continue;
        }
        if (contains(stack, reference->id)) {
            error(reference->pos, fmt::format("circular reference to #{}", reference->id));
            continue;
        }

        // The tree is the same as if the child were written in place.
        stack.push_back(reference->id);
        auto& node = member.variant.emplace<ast::Node>(it->second);
        resolve(node.body, stack);
        stack.pop_back();
    }
}

// --------------------------------------------------------------------------
bool Loader::roots_itself(const std::string& name) const
{
    // Types of the roots, from component to component, until one that is not a component or one already seen.
    std::vector<std::string> seen{name};
    std::optional<std::string> type = component_root_type(program_.components.at(name));
    while (type && program_.components.contains(*type)) {
        if (*type == name) {
            return true;
        }
        if (contains(seen, *type)) {
            return false;
        }
        seen.push_back(*type);
        type = component_root_type(program_.components.at(*type));
    }

    return false;
}

// --------------------------------------------------------------------------
void Loader::check_cycles()
{
    std::unordered_set<std::string> done;
    std::vector<std::string> stack;

    // Variables read by the value of `name`, depth first; one already on the stack closes a cycle.
    const auto visit = [&](const std::string& name, const auto& self) -> void {
        const auto& declaration = program_.variables.at(name);
        stack.push_back(name);
        const auto visit_expression = [&](const ast::Expr& expression, const auto& self_expression) -> void {
            const auto* variable = expression.get<ast::Var>();
            if (variable && variable->name != name && program_.variables.contains(variable->name)) {
                if (const auto it = std::ranges::find(stack, variable->name); it != stack.end()) {
                    error(declaration.pos, fmt::format("circular dependency between variables: ${} -> ${}",
                                                       fmt::join(std::vector(it, stack.end()), " -> $"), variable->name));
                }
                else if (!done.contains(variable->name)) {
                    self(variable->name, self);
                }
            }
            ast::for_each_operand(expression, [&](const ast::Expr& operand) { self_expression(operand, self_expression); });
        };
        for (const auto& value : declaration.values) {
            visit_expression(value, visit_expression);
        }
        stack.pop_back();
        done.insert(name);
    };

    // Order of names: diagnostics independent of that of the table.
    std::set<std::string, std::less<>> names;
    for (const auto& [name, declaration] : program_.variables) {
        names.insert(name);
    }
    for (const auto& name : names) {
        if (!done.contains(name)) {
            visit(name, visit);
        }
    }
}

// --------------------------------------------------------------------------
void Loader::check_expr(const ast::Expr& expression, const Scopes& scopes)
{
    ast::for_each_operand(expression, [&](const ast::Expr& operand) { check_expr(operand, scopes); });

    // Units of a computation or a comparison, colors of a color function.
    if (const auto* arithmetic = expression.get<ast::Arithmetic>()) {
        check_operands(*arithmetic, expression.pos, scopes, [&](const Quantity& left, const Quantity& right) {
            return sle::arithmetic(arithmetic->op, left, right).has_value();
        });
    }
    else if (const auto* comparison = expression.get<ast::Comparison>()) {
        check_operands(*comparison, expression.pos, scopes, same_unit);
    }
    else if (const auto* function = expression.get<ast::ColorFunction>()) {
        check_color_function(*function, scopes);
    }
}

// --------------------------------------------------------------------------
void Loader::check_color_function(const ast::ColorFunction& function, const Scopes& scopes)
{
    // Colors: names of the engine, not numbers.
    for (std::size_t index = 0; index < function.colors(); ++index) {
        ast::for_each_choice(function.args[index], [&](const ast::Expr& choice) {
            if (const auto* symbol = choice.get<ast::Symbol>(); symbol && !find_engine_color(symbol->name)) {
                error(choice.pos, fmt::format("{}(): invalid color '{}'", function.name(), symbol->name));
            }
            else if (infer(choice, scopes).kind == StaticType::Kind::Number) {
                error(choice.pos, fmt::format("{}(): color expected, not a number", function.name()));
            }
        });
    }

    // Amount: a number in %.
    if (!function.has_amount() || function.args.empty()) {
        return;
    }
    ast::for_each_choice(function.args.back(), [&](const ast::Expr& choice) {
        const StaticType type = infer(choice, scopes);
        const bool number = type.kind == StaticType::Kind::Number;
        const bool percent = number && std::holds_alternative<Percent>(type.unit);
        const bool color = choice.is<ast::Symbol>() || choice.is<ast::Rgb>() || choice.is<ast::ColorFunction>();
        if (color || (number && !percent)) {
            error(choice.pos, fmt::format("{}(): amount in % expected (write for example 10%)", function.name()));
        }
    });
}

// --------------------------------------------------------------------------
template <class Node, class Compatible>
void Loader::check_operands(const Node& node, const ast::Pos& pos, const Scopes& scopes, Compatible&& compatible)
{
    const StaticType left = infer(*node.left, scopes);
    const StaticType right = infer(*node.right, scopes);
    const bool numbers = left.kind == StaticType::Kind::Number && right.kind == StaticType::Kind::Number;
    if (numbers && !compatible(left.unit, right.unit)) {
        error(pos, fmt::format("incompatible units: {} {} {}", unit_name(left.unit), op_text(node.op), unit_name(right.unit)));
    }
}

// --------------------------------------------------------------------------
Loader::StaticTypes Loader::variable_types(const std::string& name, const Scopes& scopes)
{
    // Scopes, from the innermost.
    for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
        if (const auto it = scope->find(name); it != scope->end()) {
            return it->second;
        }
    }

    // File level, unless being typed: then the global scope.
    const auto it = program_.variables.find(name);
    if (it == program_.variables.end() || inferring_.contains(name)) {
        return unknown_types();
    }
    inferring_.insert(name);
    auto types = infer_list(it->second.values, Scopes{});
    inferring_.erase(name);

    return types;
}

// --------------------------------------------------------------------------
std::vector<Loader::StaticType> Loader::infer_list(const std::vector<ast::Expr>& values, const Scopes& scopes)
{
    std::vector<StaticType> types;
    for (const auto& value : values) {
        // A variable of several values gives its own.
        if (const auto* variable = value.get<ast::Var>()) {
            if (const auto variable_list = variable_types(variable->name, scopes); variable_list.size() > 1) {
                types.insert(types.end(), variable_list.begin(), variable_list.end());
                continue;
            }
        }
        types.push_back(infer(value, scopes));
    }

    return types;
}

// --------------------------------------------------------------------------
Loader::StaticType Loader::infer(const ast::Expr& expression, const Scopes& scopes)
{
    return std::visit(Overloaded{
                          // A literal: a number, with or without unit, null or another value.
                          [](const ast::Literal& literal) {
                              if (const auto quantity = literal.value.quantity()) {
                                  const bool zero = std::holds_alternative<double>(*quantity) && magnitude(*quantity) == 0;
                                  return StaticType::number(*quantity, zero);
                              }
                              if (literal.value.is_null()) {
                                  return StaticType{.kind = StaticType::Kind::Null};
                              }
                              return StaticType::other();
                          },
                          [&](const ast::Var& variable) { return infer_var(variable, scopes); },
                          [](const ast::Not&) { return StaticType::other(); },
                          [&](const ast::Negate& negate) { return infer(*negate.operand, scopes); },
                          [&](const ast::Arithmetic& arithmetic) { return infer_arithmetic(arithmetic, scopes); },
                          [](const ast::Comparison&) { return StaticType::other(); },
                          [](const ast::Equality&) { return StaticType::other(); },
                          [](const ast::Logical&) { return StaticType::other(); },
                          [&](const ast::Coalesce& coalesce) { return infer_coalesce(coalesce, scopes); },
                          [&](const ast::Conditional& conditional) { return infer_conditional(conditional, scopes); },
                          [](const ast::Symbol&) { return StaticType::other(); },
                          [](const ast::Interp&) { return StaticType::other(); },
                          [](const ast::Rgb&) { return StaticType::other(); },
                          [](const ast::ColorFunction&) { return StaticType::other(); },

                          // Field or index of the global scope.
                          [](const ast::Field&) { return StaticType::unknown(); },
                          [](const ast::Index&) { return StaticType::unknown(); },
                      },
                      expression.variant);
}

// --------------------------------------------------------------------------
Loader::StaticType Loader::infer_var(const ast::Var& variable, const Scopes& scopes)
{
    const auto types = variable_types(variable.name, scopes);
    if (types.size() != 1) {
        return StaticType::other();
    }

    // Only the literal 0 needs no unit.
    StaticType type = types.front();
    type.zero = false;

    return type;
}

// --------------------------------------------------------------------------
Loader::StaticType Loader::infer_arithmetic(const ast::Arithmetic& arithmetic, const Scopes& scopes)
{
    const StaticType left = infer(*arithmetic.left, scopes);
    const StaticType right = infer(*arithmetic.right, scopes);
    if (left.kind != StaticType::Kind::Number || right.kind != StaticType::Kind::Number) {
        return StaticType::unknown();
    }

    // Incompatible units: already reported by check_expr.
    if (const auto unit = sle::arithmetic(arithmetic.op, left.unit, right.unit)) {
        return StaticType::number(*unit);
    }

    return StaticType::unknown();
}

// --------------------------------------------------------------------------
Loader::StaticType Loader::infer_coalesce(const ast::Coalesce& coalesce, const Scopes& scopes)
{
    const StaticType left = infer(*coalesce.left, scopes);
    const StaticType right = infer(*coalesce.right, scopes);
    const bool numbers = left.kind == StaticType::Kind::Number && right.kind == StaticType::Kind::Number;
    if (numbers && same_unit(left.unit, right.unit)) {
        return StaticType::number(left.unit);
    }

    return StaticType::unknown();
}

// --------------------------------------------------------------------------
Loader::StaticType Loader::infer_conditional(const ast::Conditional& conditional, const Scopes& scopes)
{
    const StaticType then_type = infer(*conditional.then_value, scopes);
    const StaticType else_type = infer(*conditional.else_value, scopes);
    if (then_type == else_type || then_type.kind == StaticType::Kind::Unknown) {
        return then_type;
    }
    if (else_type.kind == StaticType::Kind::Unknown) {
        return else_type;
    }

    // Two numbers of the same unit.
    const bool numbers = then_type.kind == StaticType::Kind::Number && else_type.kind == StaticType::Kind::Number;
    if (numbers && same_unit(then_type.unit, else_type.unit)) {
        return StaticType::number(then_type.unit);
    }

    return StaticType::other();
}

// --------------------------------------------------------------------------
void Loader::check_units(const ast::Property& property, const PropSpec& spec, const Scopes& scopes)
{
    const auto types = infer_list(property.values, scopes);
    const bool expanded = types.size() != property.values.size();
    for (std::size_t index = 0; index < types.size(); ++index) {
        // An unknown type: the following slots are uncertain.
        const bool unknown = types[index].kind == StaticType::Kind::Unknown;
        if (unknown && (expanded || !property.values[index].is<ast::Conditional>())) {
            break;
        }

        // Unit of a number against its slot.
        const Slot slot = property_slot(spec.kind, index, types.size());
        const auto check = [&](const StaticType& type, const ast::Pos& pos) {
            if (type.kind != StaticType::Kind::Number) {
                return;
            }
            if (const auto message = slot_error(slot, type.unit, type.zero)) {
                error(pos, fmt::format("{}: {}", property.name, *message));
            }
        };

        // A variable of several values at the place of the property, otherwise each choice of the value.
        if (expanded) {
            check(types[index], property.pos);
        }
        else {
            ast::for_each_choice(property.values[index], [&](const ast::Expr& choice) { check(infer(choice, scopes), choice.pos); });
        }
    }
}

// --------------------------------------------------------------------------
void Loader::check_values(const std::vector<ast::Expr>& values, const Scopes& scopes)
{
    for (const auto& value : values) {
        check_expr(value, scopes);
    }
}

// --------------------------------------------------------------------------
std::string Loader::effective_type(const ast::Node& node, OptComponent& instance) const
{
    // The instantiated component, if it has a root.
    const auto component = program_.components.find(node.type);
    if (!instance && component != program_.components.end() && component_root_type(component->second)) {
        instance = std::cref(component->second);
    }

    return instance_type(program_, node.type);
}

// --------------------------------------------------------------------------
void Loader::check_property(const ast::Property& property, const std::string& type, const OptComponent& instance, const Scopes& scopes)
{
    check_values(property.values, scopes);

    // Parameter of the instantiated component.
    if (instance && contains(instance->get().params, property.name)) {
        return;
    }

    // Property of the type, `bind` specified but without effect: rejected rather than ignored.
    const auto spec = property_spec(type, property.name, *program_.types);
    if (!spec) {
        error(property.pos, fmt::format("unknown property for {}: {}", type, property.name));
        return;
    }
    if (property.name == Property::bind) {
        error(property.pos, std::string(kBindMessage));
        return;
    }

    // Its literal values and its units.
    if (!check_literal(property, *spec, assets_, diagnostics_)) {
        ok_ = false;
    }
    check_units(property, *spec, scopes);
}

// --------------------------------------------------------------------------
void Loader::check_use(const ast::Use& use, const Scopes& scopes)
{
    check_values(use.values, scopes);

    // Each possible value: a known style, null, or a name read when drawing.
    for (const auto& value : use.values) {
        ast::for_each_alternative(value, [&](const ast::Expr& alternative) {
            if (const auto* symbol = alternative.get<ast::Symbol>()) {
                if (!program_.styles.contains(symbol->name)) {
                    error(alternative.pos, fmt::format("unknown style '{}'", symbol->name));
                }
                return;
            }
            const auto* literal = alternative.get<ast::Literal>();
            const bool null = literal && literal->value.is_null();
            const bool read = alternative.is<ast::Var>() || alternative.is<ast::Field>() || alternative.is<ast::Index>();
            if (!null && !read) {
                error(alternative.pos, "use: style name expected");
            }
        });
    }
}

// --------------------------------------------------------------------------
template <class OnUse, class OnProperty>
void Loader::check_style_body(const ast::Style& style, OnUse&& on_use, OnProperty&& on_property)
{
    std::unordered_set<std::string> names;
    for (const auto& item : style.body) {
        std::visit(Overloaded{
                       [&](const ast::Use& use) {
                           check_use(use, Scopes{});
                           on_use(use, false);
                       },
                       [&](const ast::Property& property) {
                           check_once(property, names);
                           on_property(property);
                       },
                       [&](const ast::StateBlock& block) {
                           check_state_block(block, Scopes{}, [&](const ast::Use& use) { on_use(use, true); }, on_property);
                       },
                   },
                   item);
    }
}

// --------------------------------------------------------------------------
template <class OnUse, class OnProperty>
void Loader::check_state_block(const ast::StateBlock& block, const Scopes& scopes, OnUse&& on_use, OnProperty&& on_property)
{
    std::unordered_set<std::string> names;
    for (const auto& item : block.items) {
        std::visit(Overloaded{
                       [&](const ast::Use& use) {
                           check_use(use, scopes);
                           on_use(use);
                       },
                       [&](const ast::Property& property) {
                           check_once(property, names);
                           if (property.name == Property::enabled) {
                               error(property.pos, "enabled not allowed in a state block");
                           }
                           on_property(property);
                       },
                   },
                   item);
    }
}

// --------------------------------------------------------------------------
void Loader::check_state_type(const ast::StateBlock& block, const std::string& type)
{
    if (has_no_states(type, *program_.types)) {
        error(block.pos, fmt::format("state block not allowed in {}", type));
    }
    else if (block.state == ast::State::Pressed && (type == "Menu" || type == "MenuItem")) {
        error(block.pos, fmt::format("state :pressed not allowed in {}: only :hover, while it is highlighted", type));
    }
    else if (!allows_state(type, block.state)) {
        error(block.pos, fmt::format("state :checked not allowed in {}: only in a Tab or a TreeItem", type));
    }
}

// --------------------------------------------------------------------------
void Loader::check_menu_child(const ast::Node& child, const std::string& parent, int& context_menus)
{
    OptComponent instance;
    const std::string type = effective_type(child, instance);

    // In a menu: its items only.
    const bool in_menu = parent == "ContextMenu" || parent == "Menu";
    if (in_menu) {
        if (type != "MenuItem" && type != "Menu" && type != "Separator") {
            error(child.pos, fmt::format("{} is not allowed in a {}: only MenuItem, Menu and Separator", type, parent));
        }
        return;
    }

    // A MenuItem has no children; a menu item is only in a menu.
    if (parent == "MenuItem") {
        error(child.pos, fmt::format("{} is not allowed in a MenuItem, which has no children", type));
        return;
    }
    if (type == "MenuItem" || type == "Menu") {
        error(child.pos, fmt::format("a {} is only written in a ContextMenu or a Menu", type));
        return;
    }

    // A ContextMenu: neither in an Overlay nor in a Dialog, once per block.
    if (type != "ContextMenu") {
        return;
    }
    if (parent == "Overlay" || parent == "Dialog") {
        const std::string place = parent == "Overlay" ? "an Overlay" : "a Dialog";
        error(child.pos, fmt::format("a ContextMenu is not allowed in {}", place));
    }
    else if (++context_menus == 2) {
        error(child.pos, "two ContextMenu in the same node");
    }
}

// --------------------------------------------------------------------------
void Loader::check_tab_child(const ast::Node& child, const std::string& parent)
{
    OptComponent instance;
    const std::string type = effective_type(child, instance);

    // In a Tabs: its tabs, and the floating nodes.
    if (parent == "Tabs") {
        if (type != "Tab" && !is_floating(type, *program_.types)) {
            error(child.pos, fmt::format("{} is not allowed in a Tabs: only Tab, ContextMenu, Overlay and Dialog", type));
        }
        return;
    }

    // A Tab only in a Tabs.
    if (type == "Tab") {
        error(child.pos, "a Tab is only written in a Tabs");
    }
}

// --------------------------------------------------------------------------
void Loader::check_tree_child(const ast::Node& child, const std::string& parent)
{
    OptComponent instance;
    const std::string type = effective_type(child, instance);

    // In a Tree: its items, and the floating nodes.
    if (parent == "Tree") {
        if (type != "TreeItem" && !is_floating(type, *program_.types)) {
            error(child.pos, fmt::format("{} is not allowed in a Tree: only TreeItem, ContextMenu, Overlay and Dialog", type));
        }
        return;
    }

    // A TreeItem only in a Tree or another TreeItem.
    if (type == "TreeItem" && parent != "TreeItem") {
        error(child.pos, "a TreeItem is only written in a Tree or in another TreeItem");
    }
}

// --------------------------------------------------------------------------
void Loader::check_once(const ast::Property& property, std::unordered_set<std::string>& names)
{
    if (!names.insert(property.name).second) {
        error(property.pos, fmt::format("property {} written twice in the same block", property.name));
    }
}

// --------------------------------------------------------------------------
void Loader::check_used_styles(const ast::Use& use, const std::string& type, const bool in_state)
{
    // A property of a used style: its literal values and its units; `bind` already reported.
    const auto check_value = [&](const ast::Property& property, const PropSpec& spec) {
        if (property.name == Property::bind) {
            return true;
        }
        const bool literal_ok = check_literal(property, spec, assets_, diagnostics_);
        const auto first = diagnostics_.size();
        check_units(property, spec, Scopes{});
        return literal_ok && diagnostics_.size() == first;
    };

    if (!program_.styles.check_used(use, type, in_state, check_value, diagnostics_, *program_.types)) {
        ok_ = false;
    }
}

// --------------------------------------------------------------------------
void Loader::check_members(const std::vector<ast::Member>& members, const std::string& type, const OptComponent& instance, Scopes& scopes,
                           const OptComponent& component)
{
    std::unordered_set<std::string> properties;
    std::unordered_set<std::string> ids;
    int context_menus = 0;   // written directly in this block

    for (const auto& member : members) {
        std::visit(Overloaded{
                       [&](const ast::Property& property) {
                           check_once(property, properties);
                           check_property(property, type, instance, scopes);
                       },
                       [&](const ast::Use& use) {
                           check_use(use, scopes);
                           check_used_styles(use, type);
                       },

                       // State block: allowed by the type, without parameter of the instance.
                       [&](const ast::StateBlock& block) {
                           check_state_type(block, type);
                           check_state_block(
                               block, scopes, [&](const ast::Use& use) { check_used_styles(use, type, true); },
                               [&](const ast::Property& property) {
                                   if (instance && contains(instance->get().params, property.name)) {
                                       error(property.pos, fmt::format("parameter {} not allowed in a state block", property.name));
                                       return;
                                   }
                                   check_property(property, type, instance, scopes);
                               });
                       },
                       [&](const ast::Handler& handler) { check_handler(handler, type, instance, scopes, component); },
                       [&](const ast::Declaration& declaration) {
                           check_values(declaration.values, scopes);
                           scopes.back()[declaration.name] = infer_list(declaration.values, scopes);
                       },

                       // `if`: each branch from the scope before it, then the types left by both.
                       [&](const ast::If& condition) {
                           check_expr(condition.condition, scopes);
                           const ScopeTypes before = scopes.back();
                           check_members(condition.body, type, instance, scopes, component);
                           ScopeTypes other = std::exchange(scopes.back(), before);
                           check_members(condition.else_body, type, instance, scopes, component);
                           merge_branches(scopes.back(), other);
                       },

                       // `for`: its variables of unknown types, in a scope of their own.
                       [&](const ast::For& loop) {
                           check_expr(loop.array, scopes);
                           scopes.push_back({{loop.variable, unknown_types()}});
                           if (!loop.index.empty()) {
                               scopes.back().emplace(loop.index, unknown_types());
                           }
                           check_members(loop.body, type, instance, scopes, component);
                           scopes.pop_back();
                       },

                       // Child: a unique identifier among its siblings, its place, then its own block.
                       [&](const ast::Node& node) {
                           if (!node.id.empty() && !ids.insert(node.id).second) {
                               error(node.pos, fmt::format("two siblings have the identifier #{}", node.id));
                           }
                           const auto floating = floating_name(program_, node);
                           if (type == "Button" && (floating == "an Overlay" || floating == "a Dialog")) {
                               error(node.pos, fmt::format("{} is not allowed in a Button", floating));
                           }
                           check_menu_child(node, type, context_menus);
                           check_tab_child(node, type);
                           check_tree_child(node, type);
                           check_node(node, scopes, component);
                       },

                       // Not resolved: already reported.
                       [](const ast::NodeRef&) {},
                   },
                   member.variant);
    }
}

// --------------------------------------------------------------------------
void Loader::merge_branches(ScopeTypes& scope, const ScopeTypes& other)
{
    // Types that differ between the branches.
    for (auto& [name, types] : scope) {
        if (const auto it = other.find(name); it == other.end() || it->second != types) {
            types = unknown_types();
        }
    }

    // Variables created by the other branch only (no effect if the variable is already there).
    for (const auto& [name, types] : other) {
        scope.emplace(name, unknown_types());
    }
}

// --------------------------------------------------------------------------
void Loader::check_handler(const ast::Handler& handler, const std::string& type, const OptComponent& instance, const Scopes& scopes,
                           const OptComponent& component)
{
    Scopes inner = scopes;
    inner.push_back({{Property::value, unknown_types()}});
    check_values(handler.args, inner);

    // Event of the type, or `event` parameter of the instantiated component.
    const bool instance_event = instance && contains(instance->get().events, handler.event);
    if (!type_has_event(type, handler.event, *program_.types) && !instance_event) {
        error(handler.pos, fmt::format("unknown event for {}: {}", type, handler.event));
    }

    // `trigger`: an `event` parameter of the component, at most one argument (`$value` only carries one).
    if (handler.trigger) {
        const bool declared = component && contains(component->get().events, handler.action);
        if (!declared) {
            error(handler.pos, fmt::format("trigger {}: not an 'event' parameter of the component", handler.action));
        }
        if (handler.args.size() > 1) {
            error(handler.args[1].pos,
                  fmt::format("trigger {}: at most 1 argument expected, {} given", handler.action, handler.args.size()));
        }
        return;
    }

    // Registered action, with its number of arguments.
    const auto action = actions_.find(handler.action);
    if (action == actions_.end()) {
        error(handler.pos, fmt::format("unregistered action: {}", handler.action));
        return;
    }
    const auto& params = action->second.params;
    if (params.size() != handler.args.size()) {
        error(handler.pos, fmt::format("action {}: {} argument(s) expected, {} given", handler.action, params.size(), handler.args.size()));
        return;
    }

    // Type of each argument, when it is known.
    for (std::size_t index = 0; index < params.size(); ++index) {
        const auto message = arg_type_error(handler.args[index], params[index], action->second.range(index), type, handler.event, inner);
        if (message) {
            error(handler.args[index].pos, fmt::format("action {}: argument {}: {}", handler.action, index + 1, *message));
        }
    }
}

// --------------------------------------------------------------------------
std::optional<std::string> Loader::arg_type_error(const ast::Expr& expression, const ParamType expected, const IntRange range,
                                                  const std::string& type, const std::string& event, const Scopes& scopes)
{
    using Refusal = std::optional<std::string>;

    const auto refuse = [&](const std::string& given, const Value& value = {}) {
        return Refusal(fmt::format("expected {}, given {}", expected_arg(expected, range, value), given));
    };

    // Number whose unit is known; an integer is checked on the call.
    const auto check_number = [&]() -> Refusal {
        const StaticType inferred = infer(expression, scopes);
        if (inferred.kind != StaticType::Kind::Number) {
            return std::nullopt;
        }
        if (!std::holds_alternative<double>(inferred.unit)) {
            return refuse(quantity_type_name(inferred.unit));
        }
        if (expected == ParamType::Real || expected == ParamType::Integer) {
            return std::nullopt;
        }
        return refuse("number");
    };

    return std::visit(Overloaded{
                          [&](const ast::Literal& literal) -> Refusal {
                              if (to_action_arg(literal.value, expected, range)) {
                                  return std::nullopt;
                              }
                              return refuse(given_arg(literal.value), literal.value);
                          },
                          [&](const ast::Interp&) -> Refusal {
                              if (expected == ParamType::String) {
                                  return std::nullopt;
                              }
                              return refuse("string");
                          },
                          [&](const ast::Symbol& symbol) -> Refusal { return refuse(fmt::format("symbol '{}'", symbol.name)); },
                          [&](const ast::Rgb&) -> Refusal { return refuse("color"); },
                          [&](const ast::ColorFunction&) -> Refusal { return refuse("color"); },

                          // `$value`: the value of the event of a builtin type; an integer is a suitable real.
                          [&](const ast::Var& variable) -> Refusal {
                              if (variable.name != Property::value) {
                                  return check_number();
                              }
                              const auto given = event_value_type(type, event);
                              const bool integer_as_real = given && *given == ParamType::Integer && expected == ParamType::Real;
                              if (!given || *given == expected || integer_as_real) {
                                  return std::nullopt;
                              }
                              return refuse(param_type_name(*given));
                          },
                          [&](const ast::Not&) -> Refusal { return check_number(); },
                          [&](const ast::Negate&) -> Refusal { return check_number(); },
                          [&](const ast::Arithmetic&) -> Refusal { return check_number(); },
                          [&](const ast::Comparison&) -> Refusal { return check_number(); },
                          [&](const ast::Equality&) -> Refusal { return check_number(); },
                          [&](const ast::Logical&) -> Refusal { return check_number(); },
                          [&](const ast::Coalesce&) -> Refusal { return check_number(); },

                          // Each branch of a conditional.
                          [&](const ast::Conditional& conditional) -> Refusal {
                              if (auto refusal = arg_type_error(*conditional.then_value, expected, range, type, event, scopes)) {
                                  return refusal;
                              }
                              return arg_type_error(*conditional.else_value, expected, range, type, event, scopes);
                          },
                          [&](const ast::Field&) -> Refusal { return check_number(); },
                          [&](const ast::Index&) -> Refusal { return check_number(); },
                      },
                      expression.variant);
}

// --------------------------------------------------------------------------
void Loader::check_node(const ast::Node& node, Scopes& scopes, const OptComponent& component)
{
    // A known type; a Tooltip is only a type style.
    if (!program_.types->contains(node.type) && !program_.components.contains(node.type)) {
        error(node.pos, fmt::format("unknown type: {}", node.type));
        return;
    }
    if (node.type == "Tooltip") {
        error(node.pos, "Tooltip is only written as a type style: style Tooltip { … }");
        return;
    }

    // Its block, in a scope of its own.
    OptComponent instance;
    const std::string type = effective_type(node, instance);
    scopes.emplace_back();
    check_members(node.body, type, instance, scopes, component);
    scopes.pop_back();

    if (node.type == "Slider") {
        check_slider(node);
    }
}

// --------------------------------------------------------------------------
bool may_write(const StyleSheet& sheet, const ast::Style* style, const std::string& name, const int depth)
{
    if (!style) {
        return false;
    }

    // Circular use: already reported.
    if (depth > kMaxStyleDepth) {
        return true;
    }

    // A used style that may write it, or a style named by a value read when drawing.
    const auto uses = [&](const ast::Use& use) {
        bool any = false;
        for (const auto& value : use.values) {
            ast::for_each_alternative(value, [&](const ast::Expr& alternative) {
                if (const auto* symbol = alternative.get<ast::Symbol>()) {
                    any = any || may_write(sheet, sheet.find(symbol->name), name, depth + 1);
                }
                else if (const auto* literal = alternative.get<ast::Literal>(); !literal || !literal->value.is_null()) {
                    any = true;
                }
            });
        }
        return any;
    };

    // An item of the style: the property itself, or a `use`.
    const auto writes = [&](const auto& item) {
        if (const auto* property = std::get_if<ast::Property>(&item)) {
            return property->name == name;
        }
        if (const auto* use = std::get_if<ast::Use>(&item)) {
            return uses(*use);
        }
        return false;
    };

    // Items of the style, and those of its state blocks.
    for (const auto& item : style->body) {
        if (const auto* block = std::get_if<ast::StateBlock>(&item)) {
            if (std::ranges::any_of(block->items, writes)) {
                return true;
            }
        }
        else if (writes(item)) {
            return true;
        }
    }

    return false;
}

// --------------------------------------------------------------------------
void Loader::check_slider(const ast::Node& node)
{
    // A number known on loading, and where it is written (nothing: the default).
    struct KnownNumber
    {
        double value = 0;
        std::optional<ast::Pos> pos;
    };

    // Single number written in the block, or nothing.
    const auto literal = [&](const std::string& name) -> std::optional<KnownNumber> {
        for (const auto& member : node.body) {
            const auto* property = std::get_if<ast::Property>(&member.variant);
            if (!property || property->name != name) {
                continue;
            }
            const auto* written = property->values.size() == 1 ? property->values.front().get<ast::Literal>() : nullptr;
            if (written && written->value.is_quantity()) {
                return KnownNumber{
                    .value = written->value.number(),
                    .pos = property->values.front().pos,
                };
            }
            return std::nullopt;
        }
        return std::nullopt;
    };
    const auto writes = [&](const std::string& name) {
        return std::ranges::any_of(node.body, [&](const ast::Member& member) {
            const auto* property = std::get_if<ast::Property>(&member.variant);
            return property && property->name == name;
        });
    };

    // Value known on loading: written in the block, or the default when nothing else can set it (used style,
    // state block, `if`, `for`, type style of the layout): otherwise checked when drawing (Builder::check_slider).
    const bool closed = std::ranges::none_of(node.body, [](const ast::Member& member) {
        return member.is<ast::Use>() || member.is<ast::StateBlock>() || member.is<ast::If>() || member.is<ast::For>();
    });
    const ast::Style* type_style = program_.styles.find_type("Slider");
    const auto known = [&](const std::string& name, const double fallback) -> std::optional<KnownNumber> {
        if (const auto written = literal(name)) {
            return written;
        }
        if (!writes(name) && closed && !may_write(program_.styles, type_style, name)) {
            return KnownNumber{.value = fallback};
        }
        return std::nullopt;
    };
    const auto min = known(Property::min, kSliderDefaultMin);
    const auto max = known(Property::max, kSliderDefaultMax);
    const auto step = known(Property::step, kSliderDefaultStep);

    // Unknown, or already reported.
    if (!min || !max || !step || step_error(step->value)) {
        return;
    }

    // Reported on the first written of max, step, min.
    const auto message = slider_range_error(min->value, max->value, step->value);
    if (!message) {
        return;
    }
    const std::array<std::pair<const std::string*, std::optional<ast::Pos>>, 3> written = {{
        {&Property::max, max->pos},
        {&Property::step, step->pos},
        {&Property::min, min->pos},
    }};
    for (const auto& [name, pos] : written) {
        if (pos) {
            error(*pos, fmt::format("{}: {}", *name, *message));
            return;
        }
    }
}

// --------------------------------------------------------------------------
std::string ast::Pos::to_string() const
{
    return fmt::format("{}:{}:{}", file, line, column);
}

// --------------------------------------------------------------------------
std::optional<std::string> component_root_type(const ast::Component& component)
{
    if (component.body.empty()) {
        return std::nullopt;
    }
    if (const auto* node = component.body.front().get<ast::Node>()) {
        return node->type;
    }

    // Reference not resolved: already reported.
    if (const auto* reference = component.body.front().get<ast::NodeRef>()) {
        return reference->type;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::string instance_type(const Program& program, const std::string& type)
{
    std::string root = type;
    for (int nesting = 0; nesting < kMaxComponentNesting; ++nesting) {
        const auto it = program.components.find(root);
        if (it == program.components.end()) {
            break;
        }
        const auto component_root = component_root_type(it->second);
        if (!component_root) {
            break;
        }
        root = *component_root;
    }

    return root;
}

// --------------------------------------------------------------------------
std::string floating_name(const Program& program, const ast::Node& node)
{
    const std::string type = instance_type(program, node.type);
    if (type == "Overlay") {
        return "an Overlay";
    }
    if (type == "Dialog" || type == "ContextMenu" || type == "Menu" || type == "MenuItem") {
        return "a " + type;
    }

    return "";
}

// --------------------------------------------------------------------------
bool load_program(const std::vector<ast::Document>& documents, const Assets& assets, const Actions& actions, const TypeRegistry& types,
                  const StrictData& data, Program& out, std::vector<Diagnostic>& diagnostics)
{
    // Stages of the Loader, then the data in strict mode.
    const auto first = static_cast<std::ptrdiff_t>(diagnostics.size());
    out.types = &types;
    Loader loader(assets, actions, out, diagnostics);
    loader.collect(documents);
    loader.resolve_references();
    loader.check();
    const bool data_ok = !data || check_data(out, data->get(), diagnostics);

    // The tables of Program have no order: diagnostics put back in source order (main file, then imports in
    // reading order), then line and column. Stable sort: several diagnostics at the same position keep their
    // emission order.
    const auto rank = [&](const std::string& file) {
        const auto it = std::ranges::find(documents, file, &ast::Document::file);
        return std::distance(documents.begin(), it);
    };
    std::stable_sort(diagnostics.begin() + first, diagnostics.end(), [&](const Diagnostic& left, const Diagnostic& right) {
        return std::tuple(rank(left.file), left.line, left.column) < std::tuple(rank(right.file), right.line, right.column);
    });

    return loader.ok() && data_ok;
}

}   // namespace sle
