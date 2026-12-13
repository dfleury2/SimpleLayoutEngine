#include <sle/internal/program.hpp>
#include <sle/internal/schema.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <unordered_set>
#include <utility>

namespace sle {

namespace {

// --------------------------------------------------------------------------
// Variable of a scope. `certain`: false if only one branch of an `if` creates it; it may then be
// that of an outer scope.
// --------------------------------------------------------------------------
struct Variable
{
    DataShape shape;
    bool certain = true;
};

// --------------------------------------------------------------------------
using Variables = std::unordered_map<std::string, Variable>;

// --------------------------------------------------------------------------
struct Scope
{
    Variables variables;
    std::optional<std::reference_wrapper<const Scope>> parent;
};

// --------------------------------------------------------------------------
class DataChecker
{
  public:
    DataChecker(const Program& program, const nlohmann::json& data, std::vector<Diagnostic>& diagnostics)
        : program_(program), data_(data), diagnostics_(diagnostics)
    {
    }

    // ----------------------------------------------------------------------
    bool check()
    {
        const Scope file;

        // Each drawable node once: a referenced node is checked in its parent, whose scope it sees.
        for (const auto& [id, node] : program_.nodes) {
            if (!program_.referenced.contains(id)) {
                check_node(node, file);
            }
        }

        // File-level variables: their own name refers to the document.
        for (const auto& [name, declaration] : program_.variables) {
            evaluating_.insert(name);
            check_values(declaration.values, file);
            evaluating_.erase(name);
        }

        // Styles, then the components that no instance has checked.
        for (const auto& [name, style] : program_.styles.named()) {
            check_style(style);
        }
        for (const auto& [name, style] : program_.styles.typed()) {
            check_style(style);
        }
        for (const auto& [name, component] : program_.components) {
            if (!instantiated_.contains(name)) {
                check_component(component, {});
            }
        }

        return ok_;
    }

  private:
    // ----------------------------------------------------------------------
    // Error reported once: a component is checked for each instance.
    // ----------------------------------------------------------------------
    void error(const ast::Pos& pos, std::string message)
    {
        ok_ = false;
        if (seen_.insert(fmt::format("{} {}", pos.to_string(), message)).second) {
            diagnostics_.push_back({Diagnostic::Severity::Error, pos.file, pos.line, pos.column, std::move(message)});
        }
    }

    // ----------------------------------------------------------------------
    // Variable being read: scopes from the innermost to the outermost, file level, then document. Nothing if
    // it cannot be found or may not be.
    // ----------------------------------------------------------------------
    std::optional<DataShape> lookup(const std::string& name, const Scope& scope)
    {
        // Values found, joined to those of the uncertain variables met before.
        std::optional<DataShape> uncertain;
        const auto found = [&](DataShape shape) {
            if (!uncertain) {
                return shape;
            }
            return either_shape(std::move(*uncertain), shape);
        };

        // Scopes, from the innermost: a certain variable ends the search, an uncertain one goes on.
        for (std::optional<std::reference_wrapper<const Scope>> current = std::cref(scope); current; current = current->get().parent) {
            const Variables& variables = current->get().variables;
            const auto it = variables.find(name);
            if (it == variables.end()) {
                continue;
            }
            if (it->second.certain) {
                return found(it->second.shape);
            }
            uncertain = found(it->second.shape);
        }

        // File level, unless the variable is being evaluated, then the document.
        if (program_.variables.contains(name) && !evaluating_.contains(name)) {
            return found(file_variable(name));
        }
        if (data_.is_object()) {
            if (const auto it = data_.find(name); it != data_.end()) {
                return found({std::cref(*it)});
            }
        }

        return std::nullopt;
    }

    // ----------------------------------------------------------------------
    static bool declared(const std::string& name, const Scope& scope)
    {
        for (std::optional<std::reference_wrapper<const Scope>> current = std::cref(scope); current; current = current->get().parent) {
            if (current->get().variables.contains(name)) {
                return true;
            }
        }

        return false;
    }

    // ----------------------------------------------------------------------
    // Possible values of a file-level variable, computed once without errors: its declaration is checked
    // separately.
    // ----------------------------------------------------------------------
    DataShape file_variable(const std::string& name)
    {
        if (const auto it = file_shapes_.find(name); it != file_shapes_.end()) {
            return it->second;
        }

        evaluating_.insert(name);
        ++quiet_;
        DataShape shape = check_values(program_.variables.at(name).values, Scope{});
        --quiet_;
        evaluating_.erase(name);
        file_shapes_[name] = shape;

        return shape;
    }

    // ----------------------------------------------------------------------
    // Checks an expression; returns what it may refer to in the document.
    // ----------------------------------------------------------------------
    DataShape check_expr(const ast::Expr& expression, const Scope& scope)
    {
        // Variable: declared, or in the data.
        if (const auto* variable = expression.get<ast::Var>()) {
            if (auto shape = lookup(variable->name, scope)) {
                return std::move(*shape);
            }
            if (quiet_ == 0) {
                const std::string message =
                    declared(variable->name, scope) ?
                        fmt::format("variable ${} may be undefined: only one branch of an if declares it", variable->name) :
                        fmt::format("unknown variable ${} (neither declared nor in the data)", variable->name);
                error(expression.pos, message);
            }
            return {};
        }

        // Field, or index: a string key reads a field, another key an element.
        if (const auto* field = expression.get<ast::Field>()) {
            return check_field(expression, *field->base, field->name, scope);
        }
        if (const auto* index = expression.get<ast::Index>()) {
            check_expr(*index->index, scope);
            const auto* key = index->index->get<ast::Literal>();
            const std::string* name = key ? key->value.get<std::string>() : nullptr;
            if (name) {
                return check_field(expression, *index->base, *name, scope);
            }
            return check_element(expression, *index->base, scope);
        }

        // `??`: a missing value is expected on the left.
        if (const auto* coalesce = expression.get<ast::Coalesce>()) {
            ++quiet_;
            DataShape left = check_expr(*coalesce->left, scope);
            --quiet_;
            return either_shape(std::move(left), check_expr(*coalesce->right, scope));
        }

        // `? :`: either of the values.
        if (const auto* conditional = expression.get<ast::Conditional>()) {
            check_expr(*conditional->condition, scope);
            DataShape then_value = check_expr(*conditional->then_value, scope);
            return either_shape(std::move(then_value), check_expr(*conditional->else_value, scope));
        }

        // Any other expression: its operands, and nothing in the document.
        ast::for_each_operand(expression, [&](const ast::Expr& operand) { check_expr(operand, scope); });

        return {};
    }

    // ----------------------------------------------------------------------
    // Field `name` of `base`: error if none of the possible values has it; a null value says nothing.
    // ----------------------------------------------------------------------
    DataShape check_field(const ast::Expr& expression, const ast::Expr& base, const std::string& name, const Scope& scope)
    {
        // Fields of the possible objects; other values seen.
        DataShape fields;
        bool object = false;
        bool other = false;
        for (const nlohmann::json& value : check_expr(base, scope)) {
            if (value.is_object()) {
                object = true;
                if (const auto it = value.find(name); it != value.end()) {
                    fields.emplace_back(*it);
                }
            }
            else if (!value.is_null()) {
                other = true;
            }
        }

        // No field: missing in the objects, or no object.
        if (fields.empty() && quiet_ == 0) {
            if (object) {
                error(expression.pos, fmt::format("missing field in the data: {}.{}", data_path_text(base), name));
            }
            else if (other) {
                error(expression.pos, fmt::format("{} is not an object in the data: no field .{}", data_path_text(base), name));
            }
        }

        return fields;
    }

    // ----------------------------------------------------------------------
    // Element of `base` at any index: one of the elements of the array. The length is not checked: it changes
    // with the data.
    // ----------------------------------------------------------------------
    DataShape check_element(const ast::Expr& expression, const ast::Expr& base, const Scope& scope)
    {
        // Elements of the possible arrays; an object read with a computed key gives nothing to check.
        DataShape elements;
        bool container = false;
        bool other = false;
        for (const nlohmann::json& value : check_expr(base, scope)) {
            if (value.is_array()) {
                container = true;
                elements.insert(elements.end(), value.begin(), value.end());
            }
            else if (value.is_object()) {
                return {};
            }
            else if (!value.is_null()) {
                other = true;
            }
        }

        if (other && !container && quiet_ == 0) {
            error(expression.pos, fmt::format("{} is neither an array nor an object in the data", data_path_text(base)));
        }

        return elements;
    }

    // ----------------------------------------------------------------------
    // Values of a declaration or a property; a list of several values refers to nothing.
    // ----------------------------------------------------------------------
    DataShape check_values(const std::vector<ast::Expr>& values, const Scope& scope)
    {
        DataShape shape;
        for (const auto& value : values) {
            shape = check_expr(value, scope);
        }
        if (values.size() != 1) {
            return {};
        }

        return shape;
    }

    // ----------------------------------------------------------------------
    void check_style(const ast::Style& style)
    {
        const Scope file;
        for (const auto& item : style.body) {
            std::visit(Overloaded{
                           [&](const ast::StateBlock& block) { check_state_block(block, file); },
                           [&](const auto& property) { check_values(property.values, file); },
                       },
                       item);
        }
    }

    // ----------------------------------------------------------------------
    // Node or component instance, whose properties give the parameters of the component.
    // ----------------------------------------------------------------------
    void check_node(const ast::Node& node, const Scope& parent)
    {
        Scope scope{
            .variables = {},
            .parent = std::cref(parent),
        };
        Variables properties;
        check_members(node.body, scope, properties);

        if (const auto it = program_.components.find(node.type); it != program_.components.end()) {
            check_component(it->second, properties);
        }
    }

    // ----------------------------------------------------------------------
    // Body of a component, its parameters being the properties of an instance: it does not see the scope of the
    // instance. A missing parameter is `null`.
    // ----------------------------------------------------------------------
    void check_component(const ast::Component& component, const Variables& properties)
    {
        // Recursive instance: its body is already being checked.
        if (std::ranges::find(instances_, component.name) != instances_.end()) {
            return;
        }
        instantiated_.insert(component.name);
        instances_.push_back(component.name);

        // Parameters, from the properties of the instance.
        Scope parameters;
        for (const auto& name : component.params) {
            const auto it = properties.find(name);
            const DataShape shape = it != properties.end() ? it->second.shape : DataShape{};
            parameters.variables[name] = {shape};
        }

        Variables ignored;
        check_members(component.body, parameters, ignored);
        instances_.pop_back();
    }

    // ----------------------------------------------------------------------
    // Block read from top to bottom: its variables are created in `scope`.
    // ----------------------------------------------------------------------
    void check_members(const std::vector<ast::Member>& members, Scope& scope, Variables& properties)
    {
        for (const auto& member : members) {
            std::visit(Overloaded{
                           // Property: its values, joined to those it has in another branch of an `if`.
                           [&](const ast::Property& property) {
                               DataShape shape = check_values(property.values, scope);
                               const auto [it, inserted] = properties.try_emplace(property.name, Variable{shape});
                               if (!inserted) {
                                   it->second.shape = either_shape(std::move(it->second.shape), shape);
                               }
                           },
                           [&](const ast::Use& use) { check_values(use.values, scope); },
                           [&](const ast::StateBlock& block) { check_state_block(block, scope); },

                           // Handler: `value` is declared in its arguments.
                           [&](const ast::Handler& handler) {
                               const Scope inner{
                                   .variables = {{"value", Variable{}}},
                                   .parent = std::cref(scope),
                               };
                               check_arguments(handler, inner);
                           },
                           [&](const ast::Declaration& declaration) {
                               scope.variables[declaration.name] = {check_values(declaration.values, scope)};
                           },
                           [&](const ast::If& condition) { check_if(condition, scope, properties); },
                           [&](const ast::For& loop) { check_for(loop, scope, properties); },
                           [&](const ast::Node& node) { check_node(node, scope); },

                           // Not resolved: already reported.
                           [](const ast::NodeRef&) {},
                       },
                       member.variant);
        }
    }

    // ----------------------------------------------------------------------
    void check_state_block(const ast::StateBlock& block, const Scope& scope)
    {
        for (const auto& item : block.items) {
            std::visit([&](const auto& property) { check_values(property.values, scope); }, item);
        }
    }

    // ----------------------------------------------------------------------
    // Arguments of a handler; an action takes neither an array nor an object, a `trigger` may pass one.
    // ----------------------------------------------------------------------
    void check_arguments(const ast::Handler& handler, const Scope& scope)
    {
        for (std::size_t index = 0; index < handler.args.size(); ++index) {
            const ast::Expr& argument = handler.args[index];

            // Kinds of the possible values.
            bool container = false;
            bool scalar = false;
            for (const nlohmann::json& value : check_expr(argument, scope)) {
                container = container || value.is_structured();
                scalar = scalar || (value.is_primitive() && !value.is_null());
            }

            if (container && !scalar && !handler.trigger) {
                error(argument.pos, fmt::format("action {}: argument {}: {} is an array or an object in the data", handler.action,
                                                index + 1, data_path_text(argument)));
            }
        }
    }

    // ----------------------------------------------------------------------
    // Both branches, then the union of what they leave: an `if` has no scope.
    // ----------------------------------------------------------------------
    void check_if(const ast::If& condition, Scope& scope, Variables& properties)
    {
        // Each branch from the variables before the `if`.
        check_expr(condition.condition, scope);
        const Variables before = scope.variables;
        check_members(condition.body, scope, properties);
        const Variables then_variables = std::exchange(scope.variables, before);
        check_members(condition.else_body, scope, properties);

        // Variables of both branches joined; those of one branch only are uncertain.
        for (auto& [name, variable] : scope.variables) {
            if (const auto it = then_variables.find(name); it != then_variables.end()) {
                variable = {
                    .shape = either_shape(std::move(variable.shape), it->second.shape),
                    .certain = variable.certain && it->second.certain,
                };
            }
            else {
                variable.certain = false;
            }
        }
        for (const auto& [name, variable] : then_variables) {
            scope.variables.try_emplace(name, Variable{
                                                  .shape = variable.shape,
                                                  .certain = false,
                                              });
        }
    }

    // ----------------------------------------------------------------------
    // One iteration for all the elements: the variable refers to one of them.
    // ----------------------------------------------------------------------
    void check_for(const ast::For& loop, const Scope& scope, Variables& properties)
    {
        // Elements of the possible arrays.
        DataShape elements;
        bool array = false;
        bool other = false;
        for (const nlohmann::json& value : check_expr(loop.array, scope)) {
            if (value.is_array()) {
                array = true;
                elements.insert(elements.end(), value.begin(), value.end());
            }
            else if (!value.is_null()) {
                other = true;
            }
        }
        if (other && !array) {
            error(loop.array.pos, fmt::format("for: {} is not an array in the data", data_path_text(loop.array)));
        }

        // Body, with the element and the index.
        Scope iteration{
            .variables = {{loop.variable, Variable{std::move(elements)}}},
            .parent = std::cref(scope),
        };
        if (!loop.index.empty()) {
            iteration.variables[loop.index] = Variable{};
        }
        check_members(loop.body, iteration, properties);
    }

    const Program& program_;
    const nlohmann::json& data_;
    std::vector<Diagnostic>& diagnostics_;
    std::unordered_map<std::string, DataShape> file_shapes_;
    std::unordered_set<std::string> evaluating_;     // file-level variables in progress
    std::unordered_set<std::string> instantiated_;   // components checked by an instance
    std::vector<std::string> instances_;             // components in progress
    std::unordered_set<std::string> seen_;           // errors already reported
    int quiet_ = 0;                                  // on the left of a `??`
    bool ok_ = true;
};

}   // namespace

// --------------------------------------------------------------------------
DataShape either_shape(DataShape first, const DataShape& second)
{
    if (first.empty() || second.empty()) {
        return {};
    }
    first.insert(first.end(), second.begin(), second.end());

    return first;
}

// --------------------------------------------------------------------------
std::string data_path_text(const ast::Expr& expression)
{
    if (const auto* variable = expression.get<ast::Var>()) {
        return "$" + variable->name;
    }
    if (const auto* field = expression.get<ast::Field>()) {
        return fmt::format("{}.{}", data_path_text(*field->base), field->name);
    }
    if (const auto* index = expression.get<ast::Index>()) {
        return fmt::format("{}[…]", data_path_text(*index->base));
    }

    return "(…)";
}

// --------------------------------------------------------------------------
bool check_data(const Program& program, const nlohmann::json& data, std::vector<Diagnostic>& diagnostics)
{
    return DataChecker(program, data, diagnostics).check();
}

}   // namespace sle
