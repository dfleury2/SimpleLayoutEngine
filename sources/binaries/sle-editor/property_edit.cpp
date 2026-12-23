#include "property_edit.hpp"

#include <sle/internal/parser.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <utility>
#include <variant>

namespace editor {

namespace {

constexpr std::string_view kBlanks = " \t\r\n";

// --------------------------------------------------------------------------
bool is_blank(const std::string_view text)
{
    return text.find_first_not_of(kBlanks) == std::string_view::npos;
}

// --------------------------------------------------------------------------
std::string_view part(const SourceText& source, const std::size_t begin, const std::size_t end)
{
    return std::string_view(source.text()).substr(begin, end - begin);
}

// --------------------------------------------------------------------------
TextRange statement_at(const SourceText& source, const sle::ast::Pos& position)
{
    return source.statement(source.offset(position.line, position.column));
}

// --------------------------------------------------------------------------
// Value of the statement `name: value;`, without the blanks around it.
// --------------------------------------------------------------------------
TextRange value_range(const SourceText& source, const TextRange& statement)
{
    const std::string& text = source.text();
    const std::size_t begin = text.find_first_not_of(kBlanks, text.find(':', statement.begin) + 1);
    const std::size_t last = text.find_last_not_of(kBlanks, statement.end - 2);   // before the `;`

    return {
        .begin = begin,
        .end = last + 1,
    };
}

// --------------------------------------------------------------------------
// Last property `name` of the block, the one that counts; null if none.
// --------------------------------------------------------------------------
const sle::ast::Property* written_property(const PropertyBlock& block, const std::string& name)
{
    const auto last = std::ranges::find(block.properties.rbegin(), block.properties.rend(), name, &sle::ast::Property::name);

    return last != block.properties.rend() ? *last : nullptr;
}

// --------------------------------------------------------------------------
// Item of kind `T` of a block, null if it is of another kind.
// --------------------------------------------------------------------------
template <class T>
const T* item_as(const sle::ast::Member& member)
{
    return member.get<T>();
}

template <class T, class... Kinds>
const T* item_as(const std::variant<Kinds...>& item)
{
    return std::get_if<T>(&item);
}

// --------------------------------------------------------------------------
template <class Items>
void add_items(const Items& items, PropertyBlock& block)
{
    for (const auto& item : items) {
        if (const auto* property = item_as<sle::ast::Property>(item)) {
            block.properties.push_back(property);
        }
        else if (const auto* use = item_as<sle::ast::Use>(item)) {
            block.uses.push_back(use);
        }
    }
}

// --------------------------------------------------------------------------
// Block of a node or of a style, or its blocks for a state.
// --------------------------------------------------------------------------
template <class Items>
std::optional<PropertyBlock> block_of(const Items& items, const SourceText& source, const BlockTarget& target)
{
    PropertyBlock block;
    if (target.state == sle::NodeState::None) {
        block.statement = source.statement(target.begin);
        add_items(items, block);
    }

    bool found = target.state == sle::NodeState::None;
    for (const auto& item : items) {
        const auto* state = item_as<sle::ast::StateBlock>(item);
        if (state && target.state == sle::NodeState::None) {
            block.states.push_back(state);
        }
        else if (state && state->state == target.state) {
            block.statement = statement_at(source, state->pos);
            add_items(state->items, block);
            found = true;
        }
    }

    return found ? std::optional(block) : std::nullopt;
}

// --------------------------------------------------------------------------
// Edit that adds a state block, with a property, after what the block has.
// --------------------------------------------------------------------------
TextEdit add_state(const SourceText& source, const PropertyBlock& block, const sle::NodeState state, const PropertyValue& written)
{
    const Fragment statement{
        .text = fmt::format(":{} {{ {}: {}; }}", sle::state_name(state), written.name, written.value),
        .statement = 0,
    };
    std::optional<TextRange> previous;
    const auto after = [&](const auto& items) {
        for (const auto* item : items) {
            const TextRange range = statement_at(source, item->pos);
            if (!previous || range.begin > previous->begin) {
                previous = range;
            }
        }
    };
    after(block.properties);
    after(block.uses);
    after(block.states);

    return previous ? insert_after(source, *previous, statement).edit : insert_first(source, block.statement, statement).edit;
}

// --------------------------------------------------------------------------
const sle::ast::Node* node_in(const std::vector<sle::ast::Member>& body, const SourceText& source, std::size_t begin);

// --------------------------------------------------------------------------
const sle::ast::Node* node_in(const sle::ast::Node& node, const SourceText& source, const std::size_t begin)
{
    if (source.offset(node.pos.line, node.pos.column) == begin) {
        return &node;
    }

    return node_in(node.body, source, begin);
}

// --------------------------------------------------------------------------
const sle::ast::Node* node_in(const std::vector<sle::ast::Member>& body, const SourceText& source, const std::size_t begin)
{
    for (const auto& member : body) {
        const sle::ast::Node* found = nullptr;
        if (const auto* node = member.get<sle::ast::Node>()) {
            found = node_in(*node, source, begin);
        }
        else if (const auto* loop = member.get<sle::ast::For>()) {
            found = node_in(loop->body, source, begin);
        }
        else if (const auto* condition = member.get<sle::ast::If>()) {
            found = node_in(condition->body, source, begin);
            if (!found) {
                found = node_in(condition->else_body, source, begin);
            }
        }
        if (found) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
// Value that a property not written takes, for the user.
// --------------------------------------------------------------------------
std::string fallback_text(const sle::PropertyDef& property)
{
    switch (property.fallback.kind) {
        case sle::Fallback::Kind::Own:
            return property.fallback.value.to_text();
        case sle::Fallback::Kind::Inherited:
            return "inherited";
        case sle::Fallback::Kind::Default: {
            const sle::Value* value = sle::default_virtual_root().props.find(property.name);
            return value ? value->to_text() : std::string();
        }
        case sle::Fallback::Kind::Shorthand:
        case sle::Fallback::Kind::Side:
            break;
    }

    return {};
}

// --------------------------------------------------------------------------
NodeProperty described(const std::string& name, const sle::WidgetType& type, const std::vector<std::string>& parameters)
{
    NodeProperty result;
    result.name = name;
    result.parameter = std::ranges::find(parameters, name) != parameters.end();
    if (result.parameter || !type.accepts(name)) {
        return result;
    }

    const sle::PropertyDef& property = type.property(name);
    result.kind = property.kind;
    result.keywords = property.keywords;
    if (property.kind == sle::PropKind::Bool) {
        result.keywords = {"true", "false"};
    }
    result.fallback = fallback_text(property);

    return result;
}

}   // namespace

// --------------------------------------------------------------------------
const sle::ast::Node* node_at(const sle::ast::Document& document, const SourceText& source, const std::size_t begin)
{
    for (const auto& statement : document.statements) {
        const sle::ast::Node* found = nullptr;
        if (const auto* node = std::get_if<sle::ast::Node>(&statement)) {
            found = node_in(*node, source, begin);
        }
        else if (const auto* component = std::get_if<sle::ast::Component>(&statement)) {
            found = node_in(component->body, source, begin);
        }
        if (found) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
std::optional<PropertyBlock> block_at(const sle::ast::Document& document, const SourceText& source, const BlockTarget& target)
{
    if (const auto* node = node_at(document, source, target.begin)) {
        return block_of(node->body, source, target);
    }
    for (const auto& statement : document.statements) {
        const auto* style = std::get_if<sle::ast::Style>(&statement);
        if (style && source.offset(style->pos.line, style->pos.column) == target.begin) {
            return block_of(style->body, source, target);
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::vector<NodeProperty> block_properties(const PropertyBlock& block, const SourceText& source, const std::string& type,
                                           const std::vector<std::string>& parameters)
{
    const sle::WidgetType& widget_type = sle::builtin_type(type);
    std::vector<NodeProperty> properties;

    // Written ones.
    for (const auto* property : block.properties) {
        if (property != written_property(block, property->name)) {
            continue;
        }
        const TextRange value = value_range(source, statement_at(source, property->pos));
        NodeProperty& added = properties.emplace_back(described(property->name, widget_type, parameters));
        added.written = true;
        added.value = part(source, value.begin, value.end);
    }

    // The others: parameters, then properties of the type by name.
    std::vector<std::string> names;
    for (const auto& property : widget_type.properties()) {
        names.push_back(property.name);
    }
    std::ranges::sort(names);
    names.insert(names.begin(), parameters.begin(), parameters.end());
    for (const auto& name : names) {
        if (std::ranges::find(properties, name, &NodeProperty::name) == properties.end()) {
            properties.push_back(described(name, widget_type, parameters));
        }
    }

    return properties;
}

// --------------------------------------------------------------------------
std::string value_error(const std::string_view value)
{
    bool in_string = false;
    for (std::size_t index = 0; index < value.size(); ++index) {
        const char character = value[index];
        if (in_string) {
            if (character == '\\') {
                ++index;
            }
            in_string = character != '"';
            continue;
        }
        if (character == ';' || character == '{' || character == '}') {
            return fmt::format("'{}' is only allowed in a string", character);
        }
        if (value.substr(index).starts_with("//")) {
            return "a comment is not allowed in a value";
        }
        in_string = character == '"';
    }

    return in_string ? "string not closed" : std::string();
}

// --------------------------------------------------------------------------
TextEdit set_property(const SourceText& source, const PropertyBlock& block, const std::string& name, const std::string& value)
{
    // Already written: its value only.
    if (const auto* property = written_property(block, name)) {
        return {
            .range = value_range(source, statement_at(source, property->pos)),
            .text = value,
        };
    }

    // After the last property or `use`: a style used after a property would win over it.
    const Fragment statement{
        .text = fmt::format("{}: {};", name, value),
        .statement = 0,
    };
    std::optional<TextRange> previous;
    if (!block.properties.empty()) {
        previous = statement_at(source, block.properties.back()->pos);
    }
    if (!block.uses.empty()) {
        const TextRange use = statement_at(source, block.uses.back()->pos);
        previous = previous && previous->begin > use.begin ? previous : use;
    }

    return previous ? insert_after(source, *previous, statement).edit : insert_first(source, block.statement, statement).edit;
}

// --------------------------------------------------------------------------
std::optional<TextEdit> remove_property(const SourceText& source, const PropertyBlock& block, const std::string& name)
{
    const auto* property = written_property(block, name);
    if (!property) {
        return std::nullopt;
    }

    // Alone on its lines: removed with them and the line break before them.
    const TextRange statement = statement_at(source, property->pos);
    const TextRange first_line = source.line(source.line_of(statement.begin));
    const int last_number = source.line_of(statement.end - 1);
    const TextRange last_line = source.line(last_number);
    const bool alone = is_blank(part(source, first_line.begin, statement.begin)) && is_blank(part(source, statement.end, last_line.end));
    if (alone) {
        const bool is_last = last_number == source.line_count();
        return TextEdit{
            .range =
                {
                    .begin = first_line.begin,
                    .end = is_last ? last_line.end : source.line(last_number + 1).begin,
                },
            .text = {},
        };
    }

    // Otherwise with the space before it, unless it starts its line.
    const std::string& text = source.text();
    const bool space_before = statement.begin > first_line.begin && text[statement.begin - 1] == ' ' &&
                              !is_blank(part(source, first_line.begin, statement.begin));

    return TextEdit{
        .range =
            {
                .begin = space_before ? statement.begin - 1 : statement.begin,
                .end = statement.end,
            },
        .text = {},
    };
}

// --------------------------------------------------------------------------
std::string with_properties(const SourceText& source, const BlockTarget& target, const std::vector<PropertyValue>& values)
{
    // One by one: each edit finds its place after the previous ones.
    std::string text = source.text();
    for (const PropertyValue& written : values) {
        const SourceText current(source.name(), text);
        sle::ast::Document document;
        std::vector<sle::Diagnostic> ignored;
        sle::parse_document(text, source.name(), document, ignored);
        const auto owner = block_at(document, current, {.begin = target.begin});
        const auto block = block_at(document, current, target);
        if (!owner) {
            break;
        }

        if (!written.value.empty()) {
            text = edited(text, block ? set_property(current, *block, written.name, written.value) :
                                        add_state(current, *owner, target.state, written));
            continue;
        }
        if (!block || !written_property(*block, written.name)) {
            continue;
        }

        // A state block goes with its last property, unless it has a comment or a `use`.
        const std::string statement(part(current, block->statement.begin, block->statement.end));
        const bool is_last = target.state != sle::NodeState::None && block->properties.size() == 1 && block->uses.empty() &&
                             statement.find("//") == std::string::npos;
        text = edited(text, is_last ? remove_statement(current, block->statement) : *remove_property(current, *block, written.name));
    }

    return text;
}

// --------------------------------------------------------------------------
std::string with_number(const std::string& value, const double number)
{
    if (!sle::number_value(value)) {
        return value;
    }

    // Its unit, after its digits.
    const auto unit_start = value.find_first_not_of("-.0123456789");
    const std::string unit = unit_start == std::string::npos ? std::string() : value.substr(unit_start);
    const int decimals = unit.ends_with("px") || unit == "%" ? 0 : 1;

    return sle::format_number(sle::round_to(number, decimals)) + unit;
}

// --------------------------------------------------------------------------
bool allows_negative(const NodeProperty& property)
{
    switch (property.kind) {
        case sle::PropKind::Size:
        case sle::PropKind::FontSize:
            return false;
        case sle::PropKind::Length:
            return property.name == "x" || property.name == "y" || property.name.starts_with("margin");
        default:
            return true;
    }
}

}   // namespace editor
