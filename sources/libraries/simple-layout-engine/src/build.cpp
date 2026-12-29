#include <sle/internal/background.hpp>
#include <sle/internal/builder.hpp>
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/call_action.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/schema.hpp>
#include <sle/internal/widget_type.hpp>
#include <sle/theme.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <memory>

namespace sle {

namespace {

// Amount of lighten, darken and mix: a percentage.
constexpr double kMaxPercent = 100;

// Number of values of `flex: grow shrink basis`.
constexpr std::size_t kFlexCount = 3;

// Component instances nested in one another, recursive ones included: deeper ones are ignored.
constexpr std::size_t kMaxInstanceDepth = 100;

// Arguments of `rgb(red, green, blue, opacity)`.
enum RgbArgument { Red, Green, Blue, Opacity, RgbArgumentCount };

// --------------------------------------------------------------------------
std::string lowercase(const std::string& text)
{
    std::string lowered(text);
    std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](unsigned char character) { return char(std::tolower(character)); });

    return lowered;
}

// --------------------------------------------------------------------------
// Path of a child: its segment after that of its parent.
// --------------------------------------------------------------------------
std::string child_path(const std::string& parent_path, const std::string& segment)
{
    if (parent_path.empty()) {
        return segment;
    }

    return parent_path + "/" + segment;
}

// --------------------------------------------------------------------------
// Number of a property, or `fallback` if it is absent or not a number.
// --------------------------------------------------------------------------
double number_or(const Widget& widget, const std::string& name, const double fallback)
{
    const auto* value = widget.props.find(name);
    if (!value || !value->is_quantity()) {
        return fallback;
    }

    return value->number();
}

// --------------------------------------------------------------------------
// Percentage kept between 0 and 100; 0 for a value that is not a number.
// --------------------------------------------------------------------------
double clamp_percent(const double percent)
{
    if (percent >= 0 && percent <= kMaxPercent) {
        return percent;
    }
    if (percent > kMaxPercent) {
        return kMaxPercent;
    }

    return 0;
}

// --------------------------------------------------------------------------
// apply_states() below a node that is enabled or not (`enabled`).
// --------------------------------------------------------------------------
bool apply_states_in(Widget& root, std::span<const std::string> hovered, const std::string& pressed, const std::string& focused,
                     const bool parent_enabled)
{
    bool changed = false;

    // `enabled` is not written in a state block: the properties without states give it.
    const Properties& base = root.base_props ? *root.base_props : root.props;
    const Value* written = base.find(Property::enabled);
    const bool enabled = parent_enabled && (!written || written->truthy());

    // Checked by its value: a Toggle by `value`, a MenuItem by `checked`.
    if (root.type == "Toggle" || root.type == "MenuItem") {
        const std::string& name = root.type == "Toggle" ? Property::value : Property::checked;
        const Value* value = base.find(name);
        root.checked = value && value->truthy();
    }

    // New state: the properties without states, then those of the state.
    if (!root.states.empty()) {
        const bool under_pointer = std::ranges::find(hovered, root.path) != hovered.end();
        const ast::State state = node_state(enabled, root.path == pressed, under_pointer);
        root.focused = enabled && !focused.empty() && root.path == focused;
        if (state != root.state || root.checked != root.checked_applied || root.focused != root.focused_applied) {
            if (!root.base_props) {
                root.base_props = root.props;
            }
            root.props = *root.base_props;

            // :checked first; then, disabled, its own properties only; otherwise those of :focus, of :hover, then of
            // :pressed.
            std::vector<ast::State> applied;
            if (root.checked) {
                applied.push_back(ast::State::Checked);
            }
            if (state == ast::State::Disabled) {
                applied.push_back(ast::State::Disabled);
            }
            else {
                if (root.focused) {
                    applied.push_back(ast::State::Focus);
                }
                for (const auto pointer_state : {ast::State::Hover, ast::State::Pressed}) {
                    if (pointer_state <= state) {
                        applied.push_back(pointer_state);
                    }
                }
            }
            for (const auto applied_state : applied) {
                for (const auto& state_property : root.states) {
                    if (state_property.state == applied_state) {
                        set_property(root.props, state_property.name, state_property.value);
                    }
                }
            }

            root.state = state;
            root.checked_applied = root.checked;
            root.focused_applied = root.focused;
            changed = true;
        }
    }

    // Children and floating nodes.
    for (auto& child : root.children) {
        changed |= apply_states_in(child, hovered, pressed, focused, enabled);
    }
    for (auto& floating : root.floating) {
        changed |= apply_states_in(floating, hovered, pressed, focused, enabled);
    }

    return changed;
}

}   // namespace

// --------------------------------------------------------------------------
void set_font(Properties& properties, const Value& value)
{
    // null: none of the four.
    const auto items = value.items();
    if (items.empty()) {
        for (const std::string* name : {&Property::font_name, &Property::font_weight, &Property::font_style, &Property::font_size}) {
            properties[*name] = Value::Null();
        }
        return;
    }

    // Each part from its value; weight and style set back when they are not written.
    Value weight = Value::Symbol(Keyword::regular);
    Value style = Value::Symbol(Keyword::normal);
    for (const Value& item : items) {
        if (item.is_quantity()) {
            properties[Property::font_size] = item;
        }
        else if (item.text() == Keyword::regular || item.text() == Keyword::bold) {
            weight = item;
        }
        else if (item.text() == Keyword::normal || item.text() == Keyword::italic) {
            style = item;
        }
        else if (!item.is_null()) {
            properties[Property::font_name] = item;
        }
    }
    properties[Property::font_weight] = std::move(weight);
    properties[Property::font_style] = std::move(style);
}

// --------------------------------------------------------------------------
void set_background(Properties& properties, const Value& value)
{
    // Each part of each layer in its property, the parts not written having their initial value.
    Value::LayerList images, x, y, sizes, repeats, origins;
    Value color = virtual_root().props.at(Property::background_color);
    const auto add = [](Value::LayerList& layers, Value::Values values) {
        layers.push_back({
            .values = std::move(values),
            .after_slash = {},
        });
    };
    for (const Value::Layer& layer : background_layers(value)) {
        BackgroundParts parts = split_background_layer(layer);
        add(images, {std::move(parts.image)});
        add(x, std::move(parts.x));
        add(y, std::move(parts.y));
        add(sizes, std::move(parts.size));
        add(repeats, {std::move(parts.repeat)});
        add(origins, {std::move(parts.origin)});
        if (parts.color) {
            color = *parts.color;
        }
    }

    properties[Property::background_color] = std::move(color);
    properties[Property::background_image] = layers_value(std::move(images));
    properties[Property::background_position_x] = layers_value(std::move(x));
    properties[Property::background_position_y] = layers_value(std::move(y));
    properties[Property::background_size] = layers_value(std::move(sizes));
    properties[Property::background_repeat] = layers_value(std::move(repeats));
    properties[Property::background_origin] = layers_value(std::move(origins));
}

// --------------------------------------------------------------------------
void set_background_position(Properties& properties, const Value& value)
{
    Value::LayerList x, y;
    for (const Value::Layer& layer : background_layers(value)) {
        // null: the initial value on both axes.
        const bool initial = layer.values.size() == 1 && layer.values.front().is_null();
        BackgroundPosition position;
        if (initial) {
            position.x = {Value::Percent(0)};
            position.y = {Value::Percent(0)};
        }
        else {
            position = split_background_position(layer.values);
        }
        x.push_back({
            .values = std::move(position.x),
            .after_slash = {},
        });
        y.push_back({
            .values = std::move(position.y),
            .after_slash = {},
        });
    }

    properties[Property::background_position_x] = layers_value(std::move(x));
    properties[Property::background_position_y] = layers_value(std::move(y));
}

// --------------------------------------------------------------------------
void set_property(Properties& properties, const std::string& name, const Value& value)
{
    if (name == Property::font) {
        set_font(properties, value);
        return;
    }

    // `background` and `background-position`; a wrong value is kept as it is, for Builder::check_values, which rejects it.
    const bool background = name == Property::background;
    if (background || name == Property::background_position) {
        if (background_error(name, value)) {
            properties[name] = value;
            return;
        }
        properties.erase(name);
        if (background) {
            set_background(properties, value);
        }
        else {
            set_background_position(properties, value);
        }
        return;
    }

    // `flex: grow shrink basis`; `N` alone gives `N 0 auto`, null or another number of values `0 0 auto`.
    if (name == Property::flex || name == Property::grow) {
        const auto items = value.items();
        if (name == Property::flex && items.size() == kFlexCount) {
            properties[Property::flex_grow] = items[0];
            properties[Property::flex_shrink] = items[1];
            properties[Property::flex_basis] = items[2];
            return;
        }
        const Value grow = items.size() == 1 ? items.front() : Value::Number(0);
        properties[Property::flex_grow] = grow;
        properties[Property::flex_shrink] = Value::Number(0);
        properties[Property::flex_basis] = Value::Symbol(Keyword::auto_);
        return;
    }

    // `margin`, `padding` and `border` erase their sides.
    const std::array<std::string, 4>* sides = nullptr;
    if (name == Property::margin) {
        sides = &Property::margin_sides;
    }
    else if (name == Property::padding) {
        sides = &Property::padding_sides;
    }
    else if (name == Property::border) {
        sides = &Property::border_sides;
    }
    if (sides) {
        for (const std::string& side : *sides) {
            properties.erase(side);
        }
    }

    properties[name] = value;
}

// --------------------------------------------------------------------------
void preview_state(Widget& root, const StatePreview& preview)
{
    if (root.path == preview.path && preview.state == NodeState::Disabled) {
        set_property(root.props, Property::enabled, Value::Bool(false));
    }

    // Checked by its own value; a Tab, by that of its Tabs.
    if (preview.state == NodeState::Checked) {
        if (root.path == preview.path && root.type == "Toggle") {
            set_property(root.props, Property::value, Value::Bool(true));
        }
        if (root.path == preview.path && root.type == "MenuItem") {
            set_property(root.props, Property::checked, Value::Bool(true));
        }
        if (root.path == preview.path && root.type == "TreeItem") {
            set_property(root.props, Property::selected, Value::Bool(true));
        }
        double index = 0;
        for (const auto& child : root.children) {
            if (child.type != "Tab") {
                continue;
            }
            if (child.path == preview.path) {
                set_property(root.props, Property::value, Value::Number(index));
            }
            ++index;
        }
    }

    // Children and floating nodes.
    for (auto& child : root.children) {
        preview_state(child, preview);
    }
    for (auto& floating : root.floating) {
        preview_state(floating, preview);
    }
}

// --------------------------------------------------------------------------
std::vector<std::string> previewed_chain(const StatePreview& preview)
{
    std::vector<std::string> chain;
    if (preview.state != NodeState::Hover && preview.state != NodeState::Pressed) {
        return chain;
    }
    for (auto end = preview.path.find('/'); end != std::string::npos; end = preview.path.find('/', end + 1)) {
        chain.push_back(preview.path.substr(0, end));
    }
    chain.push_back(preview.path);

    return chain;
}

// --------------------------------------------------------------------------
void choose_tabs(Widget& root, const std::unordered_map<std::string, std::size_t>& kept)
{
    // Tab shown by a Tabs, the others not checked.
    if (root.type == "Tabs") {
        const auto found = kept.find(root.path);
        const std::optional<std::size_t> shown = shown_tab(root, found == kept.end() ? 0 : found->second);
        std::size_t index = 0;
        for (auto& child : root.children) {
            if (child.type == "Tab") {
                child.checked = shown == index;
                ++index;
            }
        }
    }

    // Children and floating nodes.
    for (auto& child : root.children) {
        choose_tabs(child, kept);
    }
    for (auto& floating : root.floating) {
        choose_tabs(floating, kept);
    }
}

// --------------------------------------------------------------------------
void open_tree_items(Widget& root, const std::unordered_map<std::string, bool>& kept)
{
    // Open and selected state of an item, written by the host or kept by the engine.
    if (root.type == "TreeItem") {
        root.open = tree_item_open(root, kept);
        root.checked = get(root, Property::selected).truthy();
    }

    // Children and floating nodes.
    for (auto& child : root.children) {
        open_tree_items(child, kept);
    }
    for (auto& floating : root.floating) {
        open_tree_items(floating, kept);
    }
}

// --------------------------------------------------------------------------
ast::State node_state(const bool enabled, const bool pressed, const bool hovered)
{
    if (!enabled) {
        return ast::State::Disabled;
    }
    if (pressed) {
        return ast::State::Pressed;
    }
    if (hovered) {
        return ast::State::Hover;
    }

    return ast::State::None;
}

// --------------------------------------------------------------------------
Widget Builder::build_root(const ast::Node& root)
{
    const Scope empty;
    const std::string segment = root.id.empty() ? lowercase(root.type) : root.id;
    Widget widget = build_node(root, empty, "", segment);
    check_values(widget);

    return widget;
}

// --------------------------------------------------------------------------
Widget Builder::build_tooltip_style()
{
    Widget widget;
    widget.type = "Tooltip";
    widget.path = "tooltip";
    if (const ast::Style* style = program_.styles.find_type(widget.type)) {
        widget.pos = style->pos;
    }

    merge(widget, {});
    check_values(widget);

    return widget;
}

// --------------------------------------------------------------------------
void Builder::check_values(Widget& widget)
{
    check_properties(widget);

    // Rules of a Slider and of a Combo.
    if (widget.type == "Slider") {
        check_slider(widget);
    }
    else if (widget.type == "Combo") {
        check_combo(widget);
    }

    // Tags of the texts whose values are kept.
    read_markups(widget);

    // Children and floating nodes.
    for (auto& child : widget.children) {
        check_values(child);
    }
    for (auto& floating : widget.floating) {
        check_values(floating);
    }
}

// --------------------------------------------------------------------------
void Builder::read_markups(Widget& widget)
{
    // Values of a property: that of the node, then those of its state blocks.
    const auto values = [&](const std::string& name) {
        std::vector<Value> found;
        if (const Value* written = widget.props.find(name)) {
            found.push_back(*written);
        }
        for (const StateProp& state_property : widget.states) {
            if (state_property.name == name) {
                found.push_back(state_property.value);
            }
        }
        return found;
    };

    // Each text that the node may show, once, if its tags are read in one state at least.
    const std::vector<Value> switches = values(Property::markup);
    if (std::ranges::none_of(switches, &Value::truthy)) {
        return;
    }
    const auto read = [&](std::string source) {
        if (std::ranges::find(widget.markups, source, &MarkupText::source) == widget.markups.end()) {
            widget.markups.push_back(read_markup(std::move(source), widget.pos));
        }
    };
    for (const std::string* property : {&Property::text, &Property::tooltip}) {
        for (const Value& text : values(*property)) {
            read(text.to_text());
        }
    }

    // Items of a Combo. A long list often has few tags: an item without any is shown as it is, nothing is kept for it.
    for (const Value& items : values(Property::items)) {
        for (std::string& item : item_texts(items)) {
            if (item.find_first_of("<&") != std::string::npos) {
                read(std::move(item));
            }
        }
    }
}

// --------------------------------------------------------------------------
MarkupText Builder::read_markup(std::string source, const ast::Pos& pos)
{
    // Structure of the text.
    Markup markup = parse_markup(source, program_.styles);
    for (const std::string& warning : markup.warnings) {
        log_.warn(pos, warning);
    }

    // Style of each tag.
    MarkupText text{
        .source = std::move(source),
        .tags = {},
        .parents = {},
        .runs = std::move(markup.runs),
    };
    for (const MarkupTag& tag : markup.tags) {
        text.tags.push_back(build_tag(tag, pos));
        text.parents.push_back(tag.parent);
    }

    return text;
}

// --------------------------------------------------------------------------
Widget Builder::build_tag(const MarkupTag& tag, const ast::Pos& pos)
{
    Widget widget;
    widget.type = markup_tag_type().name();
    widget.pos = pos;

    // Properties of the named style, otherwise those of a predefined tag or of `<style …>`. Nothing was checked on
    // loading: a style does not know that a text uses it.
    Assignments assignments;
    if (program_.styles.find(tag.name)) {
        const UseOrigin origin{
            .pos = pos,
            .unchecked = true,
        };
        use_value(Value::Symbol(tag.name), pos, widget.type, origin, assignments, ast::State::None);
    }
    else if (is_predefined_tag(tag.name)) {
        assignments.push_back(predefined_tag_property(tag.name));
    }
    for (const ast::Property& property : tag.properties) {
        const auto spec = property_spec(widget.type, property.name);
        if (!spec) {
            log_.warn(pos, fmt::format("markup: property {} not applicable to a tag", property.name));
            continue;
        }
        if (const auto message = count_error(spec->kind, property.values.size())) {
            log_.warn(pos, fmt::format("markup: {}: {}", property.name, *message));
            continue;
        }
        assignments.push_back({
            .name = property.name,
            .value = eval_property(property, Scope{}),
        });
    }
    assign(widget, assignments);
    check_properties(widget);

    // The background is a color only: its other parts, written by the shorthand, are removed.
    if (const Value* image = widget.props.find(Property::background_image)) {
        const Value::LayerList layers = background_layers(*image);
        if (std::ranges::any_of(layers, [](const Value::Layer& layer) { return !layer.values.front().is_null(); })) {
            log_.warn(pos, fmt::format("markup: background image of the tag '{}' ignored", tag.name));
        }
    }
    for (auto it = widget.props.begin(); it != widget.props.end();) {
        it = markup_tag_type().accepts(it->first) ? std::next(it) : widget.props.erase(it);
    }

    return widget;
}

// --------------------------------------------------------------------------
Builder::Assignment Builder::predefined_tag_property(const std::string& tag)
{
    if (tag == "b") {
        return {.name = Property::font_weight, .value = Value::Symbol(Keyword::bold)};
    }
    if (tag == "i") {
        return {.name = Property::font_style, .value = Value::Symbol(Keyword::italic)};
    }
    if (tag == "u") {
        return {.name = Property::text_decoration, .value = Value::Symbol(Keyword::underline)};
    }

    return {.name = Property::text_decoration, .value = Value::Symbol(Keyword::line_through)};
}

// --------------------------------------------------------------------------
void Builder::check_properties(Widget& widget)
{
    // Properties and state properties with a rejected value removed.
    for (auto it = widget.props.begin(); it != widget.props.end();) {
        const auto message = value_error(widget.type, it->first, it->second);
        if (message) {
            log_.warn(widget.pos, fmt::format("{}: {}", it->first, *message));
            it = widget.props.erase(it);
        }
        else {
            ++it;
        }
    }
    std::erase_if(widget.states, [&](const StateProp& state_property) {
        const auto message = value_error(widget.type, state_property.name, state_property.value);
        if (message) {
            log_.warn(widget.pos, fmt::format("{}: {}", state_property.name, *message));
        }
        return message.has_value();
    });
}

// --------------------------------------------------------------------------
void Builder::check_slider(Widget& widget)
{
    const auto drop = [&](const std::string& name, const std::string& message) {
        log_.warn(widget.pos, fmt::format("{}: {}; ignored", name, message));
        widget.props.erase(name);
    };

    // `step`: a number > 0 with few decimals.
    if (const auto* step = widget.props.find(Property::step); step && step->is_quantity()) {
        if (const auto message = step_error(step->number())) {
            drop(Property::step, *message);
        }
    }

    // A wrong range: `step` ignored first, then the bounds.
    const auto range_error = [&] {
        return slider_range_error(number_or(widget, Property::min, kSliderDefaultMin), number_or(widget, Property::max, kSliderDefaultMax),
                                  number_or(widget, Property::step, kSliderDefaultStep));
    };
    if (auto message = range_error(); message && widget.props.contains(Property::step)) {
        drop(Property::step, *message);
    }
    if (auto message = range_error()) {
        drop(Property::min, *message);
        drop(Property::max, *message);
    }
}

// --------------------------------------------------------------------------
void Builder::check_combo(Widget& widget)
{
    // `items`: an array of the data, or several values written in the layout.
    if (const Value* items = widget.props.find(Property::items); items && !items->is_null()) {
        const nlohmann::json* data = items->data();
        const bool is_list = data ? data->is_array() : items->items().size() > 1;
        if (!is_list) {
            log_.warn(widget.pos, fmt::format("items: array expected, not {}", items->describe()));
            widget.props.erase(Property::items);
        }
        else if (data) {
            const auto structured = std::ranges::find_if(*data, [](const nlohmann::json& item) { return item.is_structured(); });
            if (structured != data->end()) {
                log_.warn(widget.pos, fmt::format("items: array of texts expected, not of {}s", structured->type_name()));
            }
        }
    }

    // `value`: the index of an item, unless there is nothing to choose or nothing chosen.
    const std::size_t count = combo_items(widget).size();
    const Value* value = widget.props.find(Property::value);
    if (count == 0 || !value || !value->is_quantity()) {
        return;
    }
    const double index = value->number();
    const bool found = index >= 0 && index < double(count) && index == std::floor(index);
    if (!found) {
        log_.warn(widget.pos, fmt::format("value: no item at index {} ({} in all), the nearest one is shown", value->to_text(), count));
    }
}

// --------------------------------------------------------------------------
std::optional<std::string> Builder::value_error(const std::string& type, const std::string& name, const Value& value) const
{
    const auto spec = property_spec(type, name, *program_.types);
    if (!spec) {
        return std::nullopt;
    }

    // Images only where they are accepted, and layers of the background properties.
    if (spec->kind == PropKind::Background) {
        return background_error(name, value);
    }
    if (spec->kind == PropKind::Image) {
        if (is_image_value(value)) {
            return std::nullopt;
        }
        return kImageExpected;
    }
    if (std::ranges::any_of(value.items(), [](const Value& item) { return item.is<ImagePtr>(); })) {
        return "image not allowed here";
    }

    // First value whose type or unit is rejected.
    const auto items = value.items();
    for (std::size_t index = 0; index < items.size(); ++index) {
        const Slot slot = property_slot(spec->kind, index, items.size());
        if (auto message = type_error(name, *spec, slot, items[index])) {
            return message;
        }
        const auto quantity = items[index].quantity();
        if (!quantity) {
            continue;
        }
        if (auto message = slot_error(slot, *quantity, magnitude(*quantity) == 0)) {
            return message;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
Value Builder::lookup(const std::string& name, const Scope& scope, const ast::Pos& pos)
{
    // Scopes, from the innermost.
    for (std::optional<std::reference_wrapper<const Scope>> current = std::cref(scope); current; current = current->get().parent) {
        const auto& variables = current->get().variables;
        if (const auto it = variables.find(name); it != variables.end()) {
            return it->second;
        }
    }

    // File level, unless being evaluated, then the data.
    if (program_.variables.contains(name) && !evaluating_.contains(name)) {
        return layout_variable(name);
    }
    if (data_.is_object()) {
        if (const auto it = data_.find(name); it != data_.end()) {
            return Value::from_json(*it);
        }
    }

    if (quiet_ == 0) {
        log_.warn(pos, fmt::format("variable not found: ${}", name));
    }

    return {};
}

// --------------------------------------------------------------------------
Value Builder::layout_variable(const std::string& name)
{
    if (const auto it = cache_.find(name); it != cache_.end()) {
        return it->second;
    }

    // Evaluated once, its own name referring to the data meanwhile.
    const ast::Declaration& declaration = program_.variables.find(name)->second;
    evaluating_.insert(name);
    const Scope empty;
    Value value = eval_list(declaration.values, empty);
    evaluating_.erase(name);
    cache_[name] = value;

    return value;
}

// --------------------------------------------------------------------------
Value Builder::eval_list(const std::vector<ast::Expr>& values, const Scope& scope)
{
    std::vector<Value> items;
    for (const auto& value : values) {
        items.push_back(eval(value, scope));
    }

    return Value::List(std::move(items));
}

// --------------------------------------------------------------------------
Value Builder::eval_property(const ast::Property& property, const Scope& scope)
{
    if (property.separators.empty()) {
        return eval_list(property.values, scope);
    }

    Value::LayerList layers;
    for (const ast::Property& written : split_layers(property)) {
        const std::size_t slash = written.separators.empty() ? written.values.size() : written.separators.front().index;
        Value::Layer& layer = layers.emplace_back();
        for (std::size_t index = 0; index < written.values.size(); ++index) {
            Value::Values& part = index < slash ? layer.values : layer.after_slash;
            part.push_back(eval(written.values[index], scope));
        }
    }

    return Value::Layers(std::move(layers));
}

// --------------------------------------------------------------------------
Value Builder::eval(const ast::Expr& expression, const Scope& scope)
{
    return std::visit(Overloaded{
                          [](const ast::Literal& literal) { return literal.value; },
                          [&](const ast::Var& variable) { return lookup(variable.name, scope, expression.pos); },
                          [](const ast::Symbol& symbol) { return Value::Symbol(symbol.name); },
                          [&](const ast::Field& access) { return field(access, expression.pos, scope); },
                          [&](const ast::Index& access) { return index(access, expression.pos, scope); },
                          [&](const ast::Not& operation) { return Value::Bool(!eval(*operation.operand, scope).truthy()); },
                          [&](const ast::Negate& operation) { return negate(operation, scope); },
                          [&](const ast::Arithmetic& operation) { return calculate(operation, expression.pos, scope); },
                          [&](const ast::Comparison& operation) { return compare(operation, expression.pos, scope); },
                          [&](const ast::Equality& operation) {
                              const Value left = eval(*operation.left, scope);
                              const Value right = eval(*operation.right, scope);
                              return Value::Bool(std::visit([&](const auto& op) { return op(left, right); }, operation.op));
                          },
                          [&](const ast::Logical& operation) { return logical(operation, scope); },
                          [&](const ast::Coalesce& operation) { return coalesce(operation, scope); },
                          [&](const ast::Conditional& conditional) {
                              const bool condition = eval(*conditional.condition, scope).truthy();
                              const ast::Expr& chosen = condition ? *conditional.then_value : *conditional.else_value;
                              return eval(chosen, scope);
                          },

                          // String interpolation: the text of each part.
                          [&](const ast::Interp& interpolation) {
                              std::string text;
                              for (const auto& part : interpolation.parts) {
                                  const Value value = eval(part, scope);
                                  if (value.data()) {
                                      log_.warn(part.pos, fmt::format("text expected in a string, not {}", value.describe()));
                                      continue;
                                  }
                                  text += value.to_text();
                              }
                              return Value::String(std::move(text));
                          },
                          [&](const ast::Rgb& color) { return rgb(color, expression.pos, scope); },
                          [&](const ast::ColorFunction& function) { return color_function(function, expression.pos, scope); },
                          [](const ast::Image& image) { return Value::Image(image.source->image); },
                      },
                      expression.variant);
}

// --------------------------------------------------------------------------
Value Builder::field(const ast::Field& field, const ast::Pos& pos, const Scope& scope)
{
    const Value base = eval(*field.base, scope);
    if (const auto* data = base.data(); data && data->is_object()) {
        if (const auto it = data->find(field.name); it != data->end()) {
            return Value::from_json(*it);
        }
    }

    // A null base says nothing: `$a.b ?? default`.
    if (!base.is_null() && quiet_ == 0) {
        log_.warn(pos, fmt::format("missing field: .{}", field.name));
    }

    return {};
}

// --------------------------------------------------------------------------
Value Builder::index(const ast::Index& index, const ast::Pos& pos, const Scope& scope)
{
    const Value base = eval(*index.base, scope);
    const Value key = eval(*index.index, scope);
    if (key.is_quantity() && key.number() != std::floor(key.number())) {
        log_.warn(pos, fmt::format("whole number expected as an index, not {}", key.to_text()));
        return {};
    }
    if (const auto* data = base.data()) {
        // Element of an array.
        const bool in_array = data->is_array() && key.is_quantity() && key.number() >= 0 && std::size_t(key.number()) < data->size();
        if (in_array) {
            return Value::from_json((*data)[std::size_t(key.number())]);
        }

        // Field of an object, by a string key.
        if (const auto* name = key.get<std::string>(); name && data->is_object()) {
            if (const auto it = data->find(*name); it != data->end()) {
                return Value::from_json(*it);
            }
        }
    }

    if (quiet_ == 0) {
        log_.warn(pos, fmt::format("missing index: [{}]", key.to_text()));
    }

    return {};
}

// --------------------------------------------------------------------------
Value Builder::negate(const ast::Negate& negate, const Scope& scope)
{
    const Value operand = eval(*negate.operand, scope);
    if (const auto quantity = operand.quantity()) {
        return Value::Quantity(*arithmetic(Multiply{}, -1.0, *quantity));
    }

    log_.warn(negate.operand->pos, fmt::format("operation - on {}", operand.describe()));

    return Value::Number(0);
}

// --------------------------------------------------------------------------
Value Builder::rgb(const ast::Rgb& color, const ast::Pos& pos, const Scope& scope)
{
    // Arguments in their order, opaque when the opacity is not written.
    double channels[RgbArgumentCount] = {0, 0, 0, 1};
    for (std::size_t index = 0; index < color.args.size() && index < RgbArgumentCount; ++index) {
        const Value channel = eval(color.args[index], scope);
        if (!channel.is<double>()) {
            log_.warn(pos, fmt::format("rgb(): number expected, not {}", channel.describe()));
        }
        channels[index] = channel.number();
    }

    bool clamped = false;
    const Color result = Color::FromRgb(channels[Red], channels[Green], channels[Blue], channels[Opacity], clamped);
    if (clamped) {
        log_.warn(pos, "rgb(): value out of range, clamped");
    }

    return Value::Color(result);
}

// --------------------------------------------------------------------------
Value Builder::color_function(const ast::ColorFunction& function, const ast::Pos& pos, const Scope& scope)
{
    // Colors of the arguments.
    std::vector<Color> colors;
    for (std::size_t index = 0; index < function.colors(); ++index) {
        const Value value = eval(function.args[index], scope);
        const auto color = to_color(value, pos);
        if (!color) {
            log_.warn(pos, fmt::format("{}(): invalid color: {}", function.name(), value.to_text()));
            return {};
        }
        colors.push_back(*color);
    }

    // contrast(): without an amount.
    if (!function.has_amount()) {
        if (colors.empty()) {
            return {};
        }
        return Value::Color(colors.front().contrast());
    }

    // Amount in %, kept between 0 and 100.
    const Value amount = eval(function.args.back(), scope);
    const auto* percent = amount.get<Percent>();
    if (colors.empty() || !percent) {
        log_.warn(pos, fmt::format("{}(): amount in % expected: {}", function.name(), amount.to_text()));
        return {};
    }
    const double clamped = clamp_percent(percent->value);
    if (clamped != percent->value) {
        log_.warn(pos, fmt::format("{}(): amount out of range, clamped: {}", function.name(), amount.to_text()));
    }
    const float fraction = float(clamped / kMaxPercent);

    // The color moved, or mixed with the second one.
    switch (function.kind) {
        case ast::ColorFunction::Kind::Lighten:
            return Value::Color(colors.front().lighten(fraction));
        case ast::ColorFunction::Kind::Darken:
            return Value::Color(colors.front().darken(fraction));
        case ast::ColorFunction::Kind::Mix:
        case ast::ColorFunction::Kind::Contrast:
            break;
    }
    if (colors.size() < 2) {
        return {};
    }

    return Value::Color(colors[0].mix(colors[1], int(std::lround(clamped))));
}

// --------------------------------------------------------------------------
std::optional<Color> Builder::to_color(const Value& value, const ast::Pos& pos) const
{
    if (const auto* color = value.get<Color>()) {
        return *color;
    }

    // Text: a color of the engine, otherwise `#rrggbb` or `rgb(…)`.
    if (value.is<Symbol>() || value.is<std::string>()) {
        if (const auto engine = find_engine_color(value.text())) {
            return program_.types->colors().get(*engine);
        }
        bool clamped = false;
        const auto color = Color::FromString(value.text(), clamped);
        if (clamped) {
            log_.warn(pos, fmt::format("rgb(): value out of range, clamped: {}", value.text()));
        }
        return color;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
Value Builder::logical(const ast::Logical& logical, const Scope& scope)
{
    // The right operand only evaluated when it decides.
    const bool result =
        std::visit(Overloaded{
                       [&](ast::And) { return eval(*logical.left, scope).truthy() && eval(*logical.right, scope).truthy(); },
                       [&](ast::Or) { return eval(*logical.left, scope).truthy() || eval(*logical.right, scope).truthy(); },
                   },
                   logical.op);

    return Value::Bool(result);
}

// --------------------------------------------------------------------------
Value Builder::coalesce(const ast::Coalesce& coalesce, const Scope& scope)
{
    ++quiet_;
    Value left = eval(*coalesce.left, scope);
    --quiet_;
    if (left.is_null()) {
        return eval(*coalesce.right, scope);
    }

    return left;
}

// --------------------------------------------------------------------------
Value Builder::compare(const ast::Comparison& comparison, const ast::Pos& pos, const Scope& scope)
{
    const Value left = eval(*comparison.left, scope);
    const Value right = eval(*comparison.right, scope);

    // Numbers of the same unit.
    const auto left_quantity = left.quantity();
    const auto right_quantity = right.quantity();
    if (left_quantity && right_quantity) {
        if (!same_unit(*left_quantity, *right_quantity)) {
            log_.warn(pos, fmt::format("incompatible units: {} {} {}", unit_name(*left_quantity), op_text(comparison.op),
                                       unit_name(*right_quantity)));
            return Value::Bool(false);
        }
        return Value::Bool(
            std::visit([&](const auto& op) { return op(magnitude(*left_quantity), magnitude(*right_quantity)); }, comparison.op));
    }

    // Strings.
    const auto* left_string = left.get<std::string>();
    const auto* right_string = right.get<std::string>();
    if (left_string && right_string) {
        return Value::Bool(std::visit([&](const auto& op) { return op(*left_string, *right_string); }, comparison.op));
    }

    log_.warn(pos, fmt::format("comparison {} between {} and {}", op_text(comparison.op), left.describe(), right.describe()));

    return Value::Bool(false);
}

// --------------------------------------------------------------------------
Value Builder::calculate(const ast::Arithmetic& arithmetic, const ast::Pos& pos, const Scope& scope)
{
    // Two numbers.
    const Value left = eval(*arithmetic.left, scope);
    const Value right = eval(*arithmetic.right, scope);
    const auto left_quantity = left.quantity();
    const auto right_quantity = right.quantity();
    if (!left_quantity || !right_quantity) {
        log_.warn(pos, fmt::format("operation {} between {} and {}", op_text(arithmetic.op), left.describe(), right.describe()));
        return Value::Number(0);
    }

    // Compatible units.
    const auto result = sle::arithmetic(arithmetic.op, *left_quantity, *right_quantity);
    if (!result) {
        log_.warn(pos, fmt::format("incompatible units: {} {} {}", unit_name(*left_quantity), op_text(arithmetic.op),
                                   unit_name(*right_quantity)));
        return Value::Number(0);
    }

    // A division by zero gives 0.
    if (std::holds_alternative<Divide>(arithmetic.op) && magnitude(*right_quantity) == 0) {
        log_.warn(pos, "division by zero");
    }

    return Value::Quantity(*result);
}

// --------------------------------------------------------------------------
Builder::Scope Builder::flatten(const Scope& scope)
{
    // Variables of all the scopes, the inner scope hiding the others.
    Scope flat;
    for (std::optional<std::reference_wrapper<const Scope>> current = std::cref(scope); current; current = current->get().parent) {
        for (const auto& [name, value] : current->get().variables) {
            flat.variables.emplace(name, value);
        }
    }

    return flat;
}

// --------------------------------------------------------------------------
bool Builder::is_event_value(const ast::Expr& expression)
{
    const auto* variable = expression.get<ast::Var>();

    return variable && variable->name == Property::value;
}

// --------------------------------------------------------------------------
bool Builder::reads_event_value(const ast::Expr& expression)
{
    bool reads = is_event_value(expression);
    ast::for_each_operand(expression, [&](const ast::Expr& operand) { reads = reads || reads_event_value(operand); });

    return reads;
}

// --------------------------------------------------------------------------
Builder::Argument Builder::resolve_argument(const ast::Expr& expression, const Scope& scope, const Argument& value)
{
    // `$value` itself, or an expression that does not read it.
    if (is_event_value(expression)) {
        return value;
    }
    if (!reads_event_value(expression)) {
        return eval(expression, scope);
    }

    // `$value` known when drawing: computed now.
    if (const auto* known = std::get_if<Value>(&value)) {
        const Scope with_value{
            .variables = {{"value", *known}},
            .parent = std::cref(scope),
        };
        return eval(expression, with_value);
    }

    // Otherwise computed when the event occurs, from its value.
    return Computed([self = shared_from_this(), source = std::cref(expression), scope, value](const Value& event) {
        const auto* computed = std::get_if<Computed>(&value);
        const Value event_value = computed ? (*computed)(event) : event;
        const Scope with_value{
            .variables = {{"value", event_value}},
            .parent = std::cref(scope),
        };
        return self->eval(source, with_value);
    });
}

// --------------------------------------------------------------------------
void Builder::resolve_handler(const ast::Handler& handler, const Scope& scope, const Argument& value, const std::size_t level,
                              const std::string& event, std::vector<WidgetHandler>& out)
{
    // `trigger`: the handlers of the instance for this event, with the argument as `$value`; outside a component,
    // rejected on loading. Without a handler on the instance, `trigger` has no effect.
    if (handler.trigger) {
        if (level == 0) {
            return;
        }
        const Argument next = handler.args.empty() ? Argument(Value::Null()) : resolve_argument(handler.args.front(), scope, value);
        for (const auto& pending : triggers_[level - 1].handlers) {
            if (pending.handler.get().event == handler.action) {
                resolve_handler(pending.handler.get(), pending.scope, next, level - 1, event, out);
            }
        }
        return;
    }

    // Action call: each argument known, the value of the event, or computed from it.
    WidgetHandler call;
    call.event = event;
    call.action = handler.action;
    call.source = handler.pos.to_string();
    for (std::size_t index = 0; index < handler.args.size(); ++index) {
        call.args.emplace_back(nullptr);
        std::visit(Overloaded{
                       [&](FromEvent) { call.value_args.push_back(index); },
                       [&](const Value& known) { call.args.back() = known.to_json(); },
                       [&](const Computed& computed) {
                           call.computed_args.push_back(index);
                           call.computed.emplace_back(
                               [computed](const nlohmann::json& event_value) { return computed(Value::from_json(event_value)).to_json(); });
                       },
                   },
                   resolve_argument(handler.args[index], scope, value));
    }
    out.push_back(std::move(call));
}

// --------------------------------------------------------------------------
void Builder::collect(const std::vector<ast::Member>& members, Scope& scope, Collect& collected, const std::string& suffix)
{
    for (const auto& member : members) {
        std::visit(
            Overloaded{
                [&](const ast::Use& use) { use_styles(use, scope, collected.type, std::nullopt, collected.assignments, ast::State::None); },
                [&](const ast::Property& property) {
                    collected.assignments.push_back({
                        .name = property.name,
                        .value = eval_property(property, scope),
                    });
                },
                [&](const ast::StateBlock& block) { state_block(block, scope, collected); },
                [&](const ast::If& condition) { collect_if(condition, scope, collected, suffix); },
                [&](const ast::For& loop) { collect_for(loop, scope, collected, suffix); },

                // Child: segment of its path from its id, otherwise its type and its rank among those of its type.
                [&](const ast::Node& node) {
                    // A recursive instance that the data does not stop.
                    if (triggers_.size() >= kMaxInstanceDepth && program_.components.contains(node.type)) {
                        log_.warn(node.pos,
                                  fmt::format("{} not drawn: more than {} component instances nested", node.type, kMaxInstanceDepth));
                        return;
                    }

                    std::string segment = node.id;
                    if (segment.empty()) {
                        segment = fmt::format("{}{}", lowercase(node.type), collected.ranks[node.type]++);
                    }
                    Widget child = build_node(node, scope, collected.widget.path, segment + suffix);
                    auto& list = is_floating(child.type) ? collected.widget.floating : collected.widget.children;
                    list.push_back(std::move(child));
                },
                [&](const ast::Handler& handler) { collected.handlers.push_back({std::cref(handler), flatten(scope)}); },
                [&](const ast::Declaration& declaration) { scope.variables[declaration.name] = eval_list(declaration.values, scope); },

                // Resolved on loading.
                [](const ast::NodeRef&) {},
            },
            member.variant);
    }
}

// --------------------------------------------------------------------------
void Builder::state_block(const ast::StateBlock& block, const Scope& scope, Collect& collected)
{
    for (const auto& item : block.items) {
        std::visit(
            Overloaded{
                [&](const ast::Use& use) { use_styles(use, scope, collected.type, std::nullopt, collected.assignments, block.state); },
                [&](const ast::Property& property) {
                    collected.assignments.push_back({
                        .name = property.name,
                        .value = eval_property(property, scope),
                        .from_style = false,
                        .state = block.state,
                    });
                },
            },
            item);
    }
}

// --------------------------------------------------------------------------
void Builder::collect_if(const ast::If& condition, Scope& scope, Collect& collected, const std::string& suffix)
{
    const auto& chosen = eval(condition.condition, scope).truthy() ? condition.body : condition.else_body;
    collect(chosen, scope, collected, suffix);
}

// --------------------------------------------------------------------------
void Builder::collect_for(const ast::For& loop, const Scope& scope, Collect& collected, const std::string& suffix)
{
    const Value items = eval(loop.array, scope);
    const auto* array = items.data();
    if (!array || !array->is_array()) {
        log_.warn(loop.pos, fmt::format("for: {} is not an array", items.describe()));
        return;
    }

    // Same rank on each iteration: the index of the iteration distinguishes the nodes.
    const auto ranks = collected.ranks;
    for (std::size_t index = 0; index < array->size(); ++index) {
        collected.ranks = ranks;
        Scope iteration{
            .variables = {{loop.variable, Value::from_json((*array)[index])}},
            .parent = std::cref(scope),
        };
        if (!loop.index.empty()) {
            iteration.variables[loop.index] = Value::Number(double(index));
        }
        collect(loop.body, iteration, collected, fmt::format("{}[{}]", suffix, index));
    }
}

// --------------------------------------------------------------------------
std::string Builder::root_type(const ast::Component& component) const
{
    const std::string& type = std::get<ast::Node>(component.body.front().variant).type;
    const auto it = program_.components.find(type);
    if (it == program_.components.end()) {
        return type;
    }

    return root_type(it->second);
}

// --------------------------------------------------------------------------
void Builder::use_styles(const ast::Use& use, const Scope& scope, const std::string& type, const std::optional<UseOrigin>& origin,
                         Assignments& out, const ast::State state)
{
    // A name that is not written as a symbol was not checked on loading.
    for (const auto& value : use.values) {
        UseOrigin from = origin.value_or(UseOrigin{.pos = use.pos});
        from.unchecked = from.unchecked || !value.is<ast::Symbol>();
        use_value(eval(value, scope), value.pos, type, from, out, state);
    }
}

// --------------------------------------------------------------------------
void Builder::use_value(const Value& value, const ast::Pos& pos, const std::string& type, const UseOrigin& origin, Assignments& out,
                        const ast::State state)
{
    // A list: each name; null: nothing.
    if (value.is<Value::Values>()) {
        for (const auto& item : value.items()) {
            use_value(item, pos, type, origin, out, state);
        }
        return;
    }
    if (value.is_null()) {
        return;
    }

    // A known style, not being applied already.
    if (!value.is<Symbol>() && !value.is<std::string>()) {
        log_.warn(pos, fmt::format("use: style name expected, not {}", value.describe()));
        return;
    }
    const std::string& name = value.text();
    const ast::Style* style = program_.styles.find(name);
    if (!style) {
        log_.warn(pos, fmt::format("unknown style '{}'", name));
        return;
    }
    if (const auto loop = std::ranges::find(using_, name); loop != using_.end()) {
        log_.warn(pos, fmt::format("circular use of styles: {} -> {}", fmt::join(std::vector(loop, using_.end()), " -> "), name));
        return;
    }

    using_.push_back(name);
    style_body(*style, type, origin, out, state);
    using_.pop_back();
}

// --------------------------------------------------------------------------
void Builder::style_body(const ast::Style& style, const std::string& type, const UseOrigin& origin, Assignments& out,
                         const ast::State state)
{
    for (const auto& item : style.body) {
        std::visit(Overloaded{
                       [&](const ast::Use& use) { use_styles(use, Scope{}, type, origin, out, state); },
                       [&](const ast::Property& property) { style_property(property, type, origin, out, state); },
                       [&](const ast::StateBlock& block) { style_state_block(block, type, origin, out, state); },
                   },
                   item);
    }
}

// --------------------------------------------------------------------------
void Builder::style_property(const ast::Property& property, const std::string& type, const UseOrigin& origin, Assignments& out,
                             const ast::State state)
{
    // Property not accepted by the type, from a style named by a variable.
    if (origin.unchecked && !property_spec(type, property.name, *program_.types)) {
        log_.warn(property.pos, fmt::format("property {} of style '{}' not applicable to {} ({})", property.name, fmt::join(using_, " -> "),
                                            type, origin.pos.to_string()));
        return;
    }

    // `enabled` in a state block.
    if (state != ast::State::None && property.name == Property::enabled) {
        log_.warn(property.pos, fmt::format("enabled not allowed in a state block, of style '{}' ({})", fmt::join(using_, " -> "),
                                            origin.pos.to_string()));
        return;
    }

    out.push_back({
        .name = property.name,
        .value = eval_property(property, Scope{}),
        .from_style = true,
        .state = state,
    });
}

// --------------------------------------------------------------------------
void Builder::style_state_block(const ast::StateBlock& block, const std::string& type, const UseOrigin& origin, Assignments& out,
                                const ast::State outer)
{
    // Not in another state block, nor in a type without states.
    const bool without_states = has_no_states(type);
    if (outer != ast::State::None || without_states) {
        const std::string place = without_states ? type : "a state block";
        log_.warn(block.pos, fmt::format("state block of style '{}' not allowed in {} ({})", fmt::join(using_, " -> "), place,
                                         origin.pos.to_string()));
        return;
    }

    // :checked and :focus only in some types.
    if (!allows_state(type, block.state)) {
        log_.warn(block.pos, fmt::format("state :{} of style '{}' not allowed in {}: only in {} ({})", state_name(block.state),
                                         fmt::join(using_, " -> "), type, state_types(block.state), origin.pos.to_string()));
        return;
    }

    for (const auto& item : block.items) {
        std::visit(Overloaded{
                       [&](const ast::Use& use) { use_styles(use, Scope{}, type, origin, out, block.state); },
                       [&](const ast::Property& property) { style_property(property, type, origin, out, block.state); },
                   },
                   item);
    }
}

// --------------------------------------------------------------------------
void Builder::merge(Widget& widget, const Assignments& block)
{
    widget.props.clear();

    // Type style, then the block of the node.
    Assignments type_style;
    if (const ast::Style* style = program_.styles.find_type(widget.type)) {
        style_body(*style, widget.type, {.pos = style->pos}, type_style);
    }
    assign(widget, type_style);
    assign(widget, block);
}

// --------------------------------------------------------------------------
void Builder::assign(Widget& widget, const Assignments& assignments)
{
    for (const auto& assignment : assignments) {
        if (assignment.state == ast::State::None) {
            set_property(widget.props, assignment.name, assignment.value);
        }
        else {
            widget.states.push_back({assignment.state, assignment.name, assignment.value});
        }
    }
}

// --------------------------------------------------------------------------
Widget Builder::build_node(const ast::Node& node, const Scope& scope, const std::string& parent_path, const std::string& segment)
{
    // Component instance.
    if (const auto component = program_.components.find(node.type); component != program_.components.end()) {
        return build_instance(node, component->second, scope, parent_path, segment);
    }

    // Node; a floating node is numbered before those it contains.
    Widget widget;
    widget.type = node.type;
    widget.pos = node.pos;
    widget.path = child_path(parent_path, segment);
    if (is_floating(widget.type)) {
        widget.floating_order = ++floating_;
    }

    // Its block, then its handlers.
    Scope block{
        .variables = {},
        .parent = std::cref(scope),
    };
    Collect collected{
        .widget = widget,
        .type = widget.type,
    };
    collect(node.body, block, collected, "");
    merge(widget, collected.assignments);
    for (const auto& pending : collected.handlers) {
        resolve_handler(pending.handler.get(), pending.scope, FromEvent{}, triggers_.size(), pending.handler.get().event, widget.handlers);
    }

    return widget;
}

// --------------------------------------------------------------------------
Widget Builder::build_instance(const ast::Node& node, const ast::Component& component, const Scope& scope, const std::string& parent_path,
                               const std::string& segment)
{
    // Block of the instance, its properties for the type of the root of the component.
    Widget holder;
    holder.type = node.type;
    holder.path = child_path(parent_path, segment);
    Scope block{
        .variables = {},
        .parent = std::cref(scope),
    };
    Collect collected{
        .widget = holder,
        .type = root_type(component),
    };
    collect(node.body, block, collected, "");

    // Handlers of the instance: `event` parameters for the `trigger` of the body, the others on the root
    // of the component.
    TriggerFrame frame;
    std::vector<PendingHandler> root_handlers;
    for (auto& pending : collected.handlers) {
        const bool declared = std::ranges::find(component.events, pending.handler.get().event) != component.events.end();
        auto& target = declared ? frame.handlers : root_handlers;
        target.push_back(std::move(pending));
    }

    // Parameters: written by the instance only, a style only applies to the root.
    Scope parameters;
    for (const auto& name : component.params) {
        parameters.variables[name] = Value::Null();
    }
    Assignments root_properties;
    for (auto& assignment : collected.assignments) {
        const bool may_be_parameter = !assignment.from_style && assignment.state == ast::State::None;
        const auto parameter = may_be_parameter ? parameters.variables.find(assignment.name) : parameters.variables.end();
        if (parameter != parameters.variables.end()) {
            parameter->second = std::move(assignment.value);
        }
        else {
            root_properties.push_back(std::move(assignment));
        }
    }

    // Root of the component, with the frame of the instance for its `trigger`.
    const std::size_t level = triggers_.size();
    triggers_.push_back(std::move(frame));
    Widget root = build_node(std::get<ast::Node>(component.body.front().variant), parameters, parent_path, segment);
    triggers_.pop_back();

    // Other handlers and properties of the instance, on the root.
    for (const auto& pending : root_handlers) {
        resolve_handler(pending.handler.get(), pending.scope, FromEvent{}, level, pending.handler.get().event, root.handlers);
    }
    assign(root, root_properties);
    root.pos = node.pos;

    return root;
}

// --------------------------------------------------------------------------
void RuntimeLog::warn(const ast::Pos& pos, const std::string& message)
{
    const std::string key = pos.to_string() + message;
    if (seen_.insert(key).second) {
        diagnostics_.push_back({Diagnostic::Severity::Warning, pos.file, pos.line, pos.column, message});
    }
}

// --------------------------------------------------------------------------
std::vector<Diagnostic> RuntimeLog::take()
{
    return std::exchange(diagnostics_, {});
}

// --------------------------------------------------------------------------
Widget build_tree(const Program& program, const ast::Node& root, const nlohmann::json& data, RuntimeLog& log)
{
    return std::make_shared<Builder>(program, data, log)->build_root(root);
}

// --------------------------------------------------------------------------
Widget build_tooltip_style(const Program& program, const nlohmann::json& data, RuntimeLog& log)
{
    return std::make_shared<Builder>(program, data, log)->build_tooltip_style();
}

// --------------------------------------------------------------------------
void Widget::link_markups()
{
    for (MarkupText& markup : markups) {
        for (std::size_t index = 0; index < markup.tags.size(); ++index) {
            const auto parent = markup.parents[index];
            Widget& tag = markup.tags[index];
            tag.parent_ = parent ? &markup.tags[*parent] : this;
            tag.type_ = &markup_tag_type();
        }
    }
}

// --------------------------------------------------------------------------
void link_parents(Widget& root, const TypeRegistry& types)
{
    root.parent_ = nullptr;
    root.type_ = types.find(root.type);
    root.link_markups();
    for (auto* list : {&root.children, &root.floating}) {
        for (auto& child : *list) {
            link_parents(child, types);
            child.parent_ = &root;
        }
    }
}

// --------------------------------------------------------------------------
void link_parents(Widget& root)
{
    link_parents(root, builtin_registry());
}

// --------------------------------------------------------------------------
void relink_parents(Widget& root)
{
    root.parent_ = nullptr;
    root.link_markups();
    for (auto* list : {&root.children, &root.floating}) {
        for (auto& child : *list) {
            relink_parents(child);
            child.parent_ = &root;
        }
    }
}

// --------------------------------------------------------------------------
bool apply_states(Widget& root, std::span<const std::string> hovered, const std::string& pressed, const std::string& focused)
{
    return apply_states_in(root, hovered, pressed, focused, true);
}

}   // namespace sle
