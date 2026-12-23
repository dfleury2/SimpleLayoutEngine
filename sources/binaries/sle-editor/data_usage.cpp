#include "data_usage.hpp"

#include <sle/internal/properties.hpp>
#include <sle/internal/schema.hpp>
#include <sle/internal/value.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace editor {

namespace {

using Json = Hint::Json;
namespace ast = sle::ast;

// --------------------------------------------------------------------------
// Values of the document that an expression may give; none for a computation, a literal...
// --------------------------------------------------------------------------
using Slots = std::vector<std::reference_wrapper<DataSlot>>;

// --------------------------------------------------------------------------
// Variable of a scope. `certain`: false if only one branch of an `if` creates it.
// --------------------------------------------------------------------------
struct Variable
{
    Slots slots;
    bool certain = true;
};

using Variables = std::map<std::string, Variable>;

// Values passed by the `trigger` of a component, by event.
using Events = std::map<std::string, Slots>;

// --------------------------------------------------------------------------
struct Scope
{
    Variables variables;
    const Scope* parent = nullptr;
};

// --------------------------------------------------------------------------
Hint strong(Json value)
{
    return {
        .value = std::move(value),
        .strength = Hint::Strength::Strong,
    };
}

// --------------------------------------------------------------------------
Slots joined(Slots first, const Slots& second)
{
    first.insert(first.end(), second.begin(), second.end());

    return first;
}

// --------------------------------------------------------------------------
// Value written in an expression, for the variable compared to it or replaced by it.
// --------------------------------------------------------------------------
Hint written_hint(const ast::Expr& expression)
{
    const std::optional<sle::Value> value = sle::written_value(expression);
    if (!value || value->is_null() || value->is<sle::ImagePtr>()) {
        return {};
    }
    if (const double* number = value->get<double>()) {
        const bool is_integer = std::trunc(*number) == *number && std::abs(*number) < 1e9;
        return strong(is_integer ? Json(static_cast<std::int64_t>(*number)) : Json(*number));
    }
    if (const bool* boolean = value->get<bool>()) {
        return strong(*boolean);
    }

    return value->text().empty() ? Hint{} : strong(value->text());
}

// --------------------------------------------------------------------------
// Value accepted by a property. None for a text, nor for a length: a number of the document has no unit.
// --------------------------------------------------------------------------
Hint property_hint(const std::string& type, const std::string& property)
{
    if (property == sle::Property::items) {
        return {};
    }
    const std::optional<sle::PropSpec> spec = sle::property_spec(type, property);
    if (!spec) {
        return {};
    }

    switch (spec->kind) {
        case sle::PropKind::Number:
            return strong(property == sle::Property::value ? 0 : 1);
        case sle::PropKind::Bool:
            return strong(true);
        case sle::PropKind::Color:
            return strong("#808080");
        case sle::PropKind::Background:
            return property == sle::Property::background ? strong("#808080") : Hint{};
        case sle::PropKind::Icon:
            return strong("chevron");   // icon of every engine
        case sle::PropKind::Image:
            return strong(nullptr);
        case sle::PropKind::FontName:
            return strong("ui");   // family of every engine
        case sle::PropKind::Enum:
            return spec->keywords.empty() ? Hint{} : strong(spec->keywords.front());
        default:
            return {};
    }
}

// --------------------------------------------------------------------------
// Walk through the layouts with the scopes of the strict check of the engine (check_data.cpp), which looks for the same
// names in a document that exists.
// --------------------------------------------------------------------------
class UsageReader
{
  public:
    explicit UsageReader(const std::span<const std::reference_wrapper<const ast::Document>> documents)
    {
        // Definitions of all the files.
        for (const ast::Document& document : documents) {
            for (const auto& statement : document.statements) {
                std::visit(sle::Overloaded{
                               [](const ast::Import&) {},
                               [&](const ast::Declaration& declaration) { declarations_[declaration.name] = &declaration; },
                               [&](const ast::Style& style) { styles_.push_back(&style); },
                               [&](const ast::Component& component) { components_[component.name] = &component; },
                               [&](const ast::Node& node) { nodes_.push_back(&node); },
                           },
                           statement);
            }
        }
        for (const ast::Node* node : nodes_) {
            find_references(node->body);
        }
        for (const auto& [name, component] : components_) {
            find_references(component->body);
        }
    }

    // ----------------------------------------------------------------------
    DataUsage read()
    {
        DataSlot& root = *usage_.root;
        root.is_object = true;
        root.is_required = true;

        // Nodes drawn by themselves: the others are read where they are referenced.
        const Scope file;
        for (const ast::Node* node : nodes_) {
            if (!referenced_.contains(node->id)) {
                read_node(*node, file);
            }
        }

        // File-level variables, whose own name is that of the document.
        for (const auto& [name, declaration] : declarations_) {
            read_declaration(*declaration, {});
        }

        // Styles, then the components that nothing uses.
        for (const ast::Style* style : styles_) {
            const std::string type = sle::is_builtin_type(style->name) ? style->name : std::string();
            for (const auto& item : style->body) {
                std::visit(sle::Overloaded{
                               [&](const ast::StateBlock& block) { read_state(block, type, file); },
                               [&](const ast::Use& use) { read_use(use, file); },
                               [&](const ast::Property& property) { read_property(property, type, file); },
                           },
                           item);
            }
        }
        for (const auto& [name, component] : components_) {
            if (!instantiated_.contains(name)) {
                read_component(*component, {});
            }
        }

        return std::move(usage_);
    }

  private:
    // Component being read.
    struct Instance
    {
        std::string name;
        Variables parameters;
        Events events;
    };

    // ----------------------------------------------------------------------
    void find_references(const std::vector<ast::Member>& members)
    {
        for (const ast::Member& member : members) {
            std::visit(sle::Overloaded{
                           [&](const ast::NodeRef& reference) { referenced_.insert(reference.id); },
                           [&](const ast::Node& node) { find_references(node.body); },
                           [&](const ast::For& loop) { find_references(loop.body); },
                           [&](const ast::If& condition) {
                               find_references(condition.body);
                               find_references(condition.else_body);
                           },
                           [](const auto&) {},
                       },
                       member.variant);
        }
    }

    // ----------------------------------------------------------------------
    // Reading at a place, a single one for all the instances of its component; valid until the next one is added.
    // ----------------------------------------------------------------------
    DataReading& record(const ast::Pos& pos, const std::string& name)
    {
        const auto [entry, added] = placed_.try_emplace({pos.file, pos.line, pos.column}, usage_.readings.size());
        if (added) {
            usage_.readings.push_back({
                .pos = pos,
                .name = name,
            });
        }

        return usage_.readings[entry->second];
    }

    // ----------------------------------------------------------------------
    static void add_once(std::vector<const DataSlot*>& slots, const DataSlot& slot)
    {
        if (std::ranges::find(slots, &slot) == slots.end()) {
            slots.push_back(&slot);
        }
    }

    // ----------------------------------------------------------------------
    // Slots of a field or of a variable of the document, required unless a `??` replaces them.
    // ----------------------------------------------------------------------
    DataSlot& read_field(DataSlot& base, const std::string& name)
    {
        DataSlot& slot = base.field(name);
        slot.is_required = slot.is_required || optional_ == 0;

        return slot;
    }

    // ----------------------------------------------------------------------
    // Variable: scopes from the innermost, then file level unless it is being evaluated, then document.
    // ----------------------------------------------------------------------
    Slots read_variable(const std::string& name, const ast::Pos& pos, const Hint& hint, const Scope& scope)
    {
        DataReading& reading = record(pos, name);
        reading.is_variable = true;
        Slots slots;
        for (const Scope* current = &scope; current; current = current->parent) {
            const auto found = current->variables.find(name);
            if (found == current->variables.end()) {
                continue;
            }
            reading.is_declared = true;
            slots = joined(std::move(slots), found->second.slots);
            if (found->second.certain) {
                return slots;
            }
        }
        if (const auto found = declarations_.find(name); found != declarations_.end() && !evaluating_.contains(name)) {
            reading.is_declared = true;
            return joined(std::move(slots), read_declaration(*found->second, hint));
        }
        DataSlot& slot = read_field(*usage_.root, name);
        add_once(reading.slots, slot);
        slots.push_back(slot);

        return slots;
    }

    // ----------------------------------------------------------------------
    Slots read_declaration(const ast::Declaration& declaration, const Hint& hint)
    {
        evaluating_.insert(declaration.name);
        Slots slots = read_values(declaration.values, hint, {});
        evaluating_.erase(declaration.name);

        return slots;
    }

    // ----------------------------------------------------------------------
    // Expression that gives a value like `hint`; returns the values of the document that it may be.
    // ----------------------------------------------------------------------
    Slots read_expression(const ast::Expr& expression, const Hint& hint, const Scope& scope)
    {
        Slots slots = read_operands(expression, hint, scope);
        for (DataSlot& slot : slots) {
            if (hint.strength > slot.hint.strength) {
                slot.hint = hint;
            }
        }

        return slots;
    }

    // ----------------------------------------------------------------------
    Slots read_operands(const ast::Expr& expression, const Hint& hint, const Scope& scope)
    {
        const Hint condition{
            .value = true,
            .strength = Hint::Strength::Weak,
        };
        if (const auto* variable = expression.get<ast::Var>()) {
            return read_variable(variable->name, expression.pos, hint, scope);
        }
        if (const auto* field = expression.get<ast::Field>()) {
            return read_fields(*field->base, field->name, expression.pos, scope);
        }
        if (const auto* index = expression.get<ast::Index>()) {
            return read_index(*index, scope);
        }

        // Either of two values: each one is an example for the other.
        if (const auto* coalesce = expression.get<ast::Coalesce>()) {
            const Hint written = written_hint(*coalesce->right);
            ++optional_;
            Slots left = read_expression(*coalesce->left, written.strength > hint.strength ? written : hint, scope);
            --optional_;
            return joined(std::move(left), read_expression(*coalesce->right, hint, scope));
        }
        if (const auto* conditional = expression.get<ast::Conditional>()) {
            read_expression(*conditional->condition, condition, scope);
            Slots then_slots = read_expression(*conditional->then_value, hint, scope);
            return joined(std::move(then_slots), read_expression(*conditional->else_value, hint, scope));
        }

        // Computations: their operands, by the operator.
        if (const auto* equality = expression.get<ast::Equality>()) {
            read_expression(*equality->left, written_hint(*equality->right), scope);
            read_expression(*equality->right, written_hint(*equality->left), scope);
            return {};
        }
        const bool is_logical = expression.is<ast::Not>() || expression.is<ast::Logical>();
        const bool is_number = expression.is<ast::Negate>() || expression.is<ast::Arithmetic>() || expression.is<ast::Comparison>();
        Hint operand_hint;
        if (is_logical) {
            operand_hint = condition;
        }
        else if (is_number) {
            operand_hint = strong(1);
        }
        ast::for_each_operand(expression, [&](const ast::Expr& operand) { read_expression(operand, operand_hint, scope); });

        return {};
    }

    // ----------------------------------------------------------------------
    // `pos`: before the name.
    // ----------------------------------------------------------------------
    Slots read_fields(const ast::Expr& base, const std::string& name, const ast::Pos& pos, const Scope& scope)
    {
        Slots fields;
        const Slots objects = read_expression(base, {}, scope);
        DataReading& reading = record(pos, name);
        for (DataSlot& object : objects) {
            DataSlot& slot = read_field(object, name);
            add_once(reading.slots, slot);
            fields.push_back(slot);
        }

        return fields;
    }

    // ----------------------------------------------------------------------
    // A string written as the index is the name of a field; the first element is an example of the others.
    // ----------------------------------------------------------------------
    Slots read_index(const ast::Index& index, const Scope& scope)
    {
        const auto* key = index.index->get<ast::Literal>();
        if (const std::string* name = key ? key->value.get<std::string>() : nullptr) {
            return read_fields(*index.base, *name, index.index->pos, scope);
        }
        read_expression(*index.index, strong(0), scope);

        return read_elements(*index.base, scope);
    }

    // ----------------------------------------------------------------------
    Slots read_elements(const ast::Expr& base, const Scope& scope)
    {
        Slots elements;
        for (DataSlot& slot : read_expression(base, {}, scope)) {
            elements.push_back(slot.any_element());
        }

        return elements;
    }

    // ----------------------------------------------------------------------
    // Values of a declaration or of a property: several ones are parts of a value.
    // ----------------------------------------------------------------------
    Slots read_values(const std::vector<ast::Expr>& values, const Hint& hint, const Scope& scope)
    {
        if (values.size() == 1) {
            return read_expression(values.front(), hint, scope);
        }
        for (const ast::Expr& value : values) {
            read_expression(value, {}, scope);
        }

        return {};
    }

    // ----------------------------------------------------------------------
    Slots read_property(const ast::Property& property, const std::string& type, const Scope& scope)
    {
        if (property.name == sle::Property::items && property.values.size() == 1) {
            read_elements(property.values.front(), scope);
        }

        return read_values(property.values, property_hint(type, property.name), scope);
    }

    // ----------------------------------------------------------------------
    // Styles named by the document: the first one is an example.
    // ----------------------------------------------------------------------
    void read_use(const ast::Use& use, const Scope& scope)
    {
        const auto named = std::ranges::find_if(styles_, [](const ast::Style* style) { return !sle::is_builtin_type(style->name); });
        const Hint hint = named != styles_.end() ? strong((*named)->name) : Hint{};
        for (const ast::Expr& value : use.values) {
            read_expression(value, hint, scope);
        }
    }

    // ----------------------------------------------------------------------
    void read_state(const ast::StateBlock& block, const std::string& type, const Scope& scope)
    {
        for (const auto& item : block.items) {
            std::visit(sle::Overloaded{
                           [&](const ast::Use& use) { read_use(use, scope); },
                           [&](const ast::Property& property) { read_property(property, type, scope); },
                       },
                       item);
        }
    }

    // ----------------------------------------------------------------------
    // Node, or instance of a component whose parameters are its properties.
    // ----------------------------------------------------------------------
    void read_node(const ast::Node& node, const Scope& parent)
    {
        Scope scope{
            .variables = {},
            .parent = &parent,
        };
        const Events* outer = std::exchange(handled_, nullptr);
        Variables properties;
        read_members(node.body, node.type, scope, properties);

        // Component, then its handlers again: they see the values that its events pass.
        if (const auto component = components_.find(node.type); component != components_.end()) {
            const Events events = read_component(*component->second, properties);
            if (!events.empty()) {
                Scope again{
                    .variables = {},
                    .parent = &parent,
                };
                Variables ignored;
                handled_ = &events;
                read_members(node.body, node.type, again, ignored);
            }
        }
        handled_ = outer;
    }

    // ----------------------------------------------------------------------
    // Its body does not see the scope of the instance. Returns the values of the document that its events pass.
    // ----------------------------------------------------------------------
    Events read_component(const ast::Component& component, const Variables& properties)
    {
        // Instance inside itself: its body is already being read.
        const auto instance = std::ranges::find(instances_, component.name, &Instance::name);
        if (instance != instances_.end()) {
            for (const auto& [name, variable] : properties) {
                const auto parameter = instance->parameters.find(name);
                for (DataSlot& slot : variable.slots) {
                    slot.is_recursive = true;
                    if (parameter != instance->parameters.end()) {
                        add_same(slot, parameter->second.slots);
                    }
                }
            }
            return {};
        }
        instantiated_.insert(component.name);

        Scope parameters;
        for (const std::string& name : component.params) {
            const auto given = properties.find(name);
            parameters.variables[name] = given != properties.end() ? Variable{.slots = given->second.slots} : Variable{};
        }
        instances_.push_back({
            .name = component.name,
            .parameters = parameters.variables,
        });
        const Events* outer = std::exchange(handled_, nullptr);
        Variables ignored;
        read_members(component.body, {}, parameters, ignored);
        handled_ = outer;
        Events events = std::move(instances_.back().events);
        instances_.pop_back();

        return events;
    }

    // ----------------------------------------------------------------------
    // Value given to a component inside itself: it is read like those of its outer instance.
    // ----------------------------------------------------------------------
    static void add_same(DataSlot& slot, const Slots& outer)
    {
        for (const DataSlot& same : outer) {
            if (&same != &slot) {
                add_once(slot.same_as, same);
            }
        }
    }

    // ----------------------------------------------------------------------
    // Handler: its arguments also see the value of the event, known if it is that of a component.
    // ----------------------------------------------------------------------
    void read_handler(const ast::Handler& handler, const Scope& scope)
    {
        Variable value;
        if (handled_) {
            if (const auto event = handled_->find(handler.event); event != handled_->end()) {
                value.slots = event->second;
            }
        }
        const Scope inner{
            .variables = {{"value", value}},
            .parent = &scope,
        };
        for (const ast::Expr& argument : handler.args) {
            const Slots slots = read_expression(argument, {}, inner);
            if (handler.trigger && !instances_.empty() && !slots.empty()) {
                Slots& passed = instances_.back().events[handler.action];
                passed = joined(std::move(passed), slots);
            }
        }
    }

    // ----------------------------------------------------------------------
    // Block of a node of type `type`, read from top to bottom: its variables are created in `scope`.
    // ----------------------------------------------------------------------
    void read_members(const std::vector<ast::Member>& members, const std::string& type, Scope& scope, Variables& properties)
    {
        for (const ast::Member& member : members) {
            std::visit(sle::Overloaded{
                           [&](const ast::Property& property) {
                               Slots& slots = properties[property.name].slots;
                               slots = joined(std::move(slots), read_property(property, type, scope));
                           },
                           [&](const ast::Use& use) { read_use(use, scope); },
                           [&](const ast::StateBlock& block) { read_state(block, type, scope); },
                           [&](const ast::Handler& handler) { read_handler(handler, scope); },
                           [&](const ast::Declaration& declaration) {
                               scope.variables[declaration.name] = {.slots = read_values(declaration.values, {}, scope)};
                           },
                           [&](const ast::If& condition) { read_if(condition, type, scope, properties); },
                           [&](const ast::For& loop) {
                               Scope iteration{
                                   .variables = {{loop.variable, Variable{.slots = read_elements(loop.array, scope)}}},
                                   .parent = &scope,
                               };
                               if (!loop.index.empty()) {
                                   iteration.variables[loop.index] = Variable{};
                               }
                               read_members(loop.body, type, iteration, properties);
                           },
                           [&](const ast::Node& node) { read_node(node, scope); },
                           [&](const ast::NodeRef& reference) { read_reference(reference, scope); },
                       },
                       member.variant);
        }
    }

    // ----------------------------------------------------------------------
    // Node written apart, which sees the scopes of the place of its reference.
    // ----------------------------------------------------------------------
    void read_reference(const ast::NodeRef& reference, const Scope& scope)
    {
        const auto node = std::ranges::find(nodes_, reference.id, [](const ast::Node* candidate) { return candidate->id; });
        if (node == nodes_.end() || !reading_.insert(reference.id).second) {
            return;
        }
        read_node(**node, scope);
        reading_.erase(reference.id);
    }

    // ----------------------------------------------------------------------
    // Both branches, then the variables of either: an `if` has no scope.
    // ----------------------------------------------------------------------
    void read_if(const ast::If& condition, const std::string& type, Scope& scope, Variables& properties)
    {
        const Hint hint{
            .value = true,
            .strength = Hint::Strength::Weak,
        };
        read_expression(condition.condition, hint, scope);
        const Variables before = scope.variables;
        read_members(condition.body, type, scope, properties);
        const Variables then_variables = std::exchange(scope.variables, before);
        read_members(condition.else_body, type, scope, properties);

        for (auto& [name, variable] : scope.variables) {
            const auto found = then_variables.find(name);
            variable.certain = variable.certain && found != then_variables.end() && found->second.certain;
            if (found != then_variables.end()) {
                variable.slots = joined(std::move(variable.slots), found->second.slots);
            }
        }
        for (const auto& [name, variable] : then_variables) {
            scope.variables.try_emplace(name, Variable{
                                                  .slots = variable.slots,
                                                  .certain = false,
                                              });
        }
    }

    DataUsage usage_;
    std::map<std::tuple<std::string, int, int>, std::size_t> placed_;   // readings, by their place
    std::map<std::string, const ast::Declaration*> declarations_;
    std::map<std::string, const ast::Component*> components_;
    std::vector<const ast::Style*> styles_;
    std::vector<const ast::Node*> nodes_;   // file level
    std::set<std::string> referenced_;      // nodes that have a reference
    std::set<std::string> evaluating_;      // file-level variables in progress
    std::set<std::string> reading_;         // referenced nodes in progress
    std::set<std::string> instantiated_;
    std::vector<Instance> instances_;   // components in progress
    const Events* handled_ = nullptr;   // of the component whose instance is being read again
    int optional_ = 0;                  // on the left of a `??`
};

}   // namespace

// --------------------------------------------------------------------------
DataSlot& DataSlot::field(const std::string& field_name)
{
    is_object = true;
    const auto found = std::ranges::find(fields, field_name, &DataSlot::name);
    if (found != fields.end()) {
        return **found;
    }
    fields.push_back(std::make_unique<DataSlot>());
    DataSlot& added = *fields.back();
    added.name = field_name;
    added.path = path.empty() ? field_name : fmt::format("{}.{}", path, field_name);

    return added;
}

// --------------------------------------------------------------------------
const DataSlot* DataSlot::find(const std::string& field_name) const
{
    const auto found = std::ranges::find(fields, field_name, &DataSlot::name);

    return found != fields.end() ? found->get() : nullptr;
}

// --------------------------------------------------------------------------
DataSlot& DataSlot::any_element()
{
    is_array = true;
    if (!element) {
        element = std::make_unique<DataSlot>();
        element->name = name;
        element->path = path + "[]";
        element->is_required = true;
    }

    return *element;
}

// --------------------------------------------------------------------------
DataUsage data_usage(const std::span<const std::reference_wrapper<const ast::Document>> documents)
{
    return UsageReader(documents).read();
}

}   // namespace editor
