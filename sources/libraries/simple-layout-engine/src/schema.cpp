#include <sle/internal/schema.hpp>

#include <sle/internal/background.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <algorithm>

namespace sle {

namespace {

// Tolerance of `(max - min) / step` against the nearest integer.
constexpr double kStepCountTolerance = 1e-6;

// Positions in `border: thickness color` and in `flex: grow shrink basis`.
constexpr std::size_t kBorderColorIndex = 1;
constexpr std::size_t kFlexBasisIndex = 2;
constexpr std::size_t kFlexCount = 3;

// --------------------------------------------------------------------------
// Values of `field` (names or keywords) of the properties of all the types, sorted, without duplicates.
// --------------------------------------------------------------------------
template <class Field>
std::vector<std::string> collect(Field field)
{
    std::vector<std::string> values;
    for (const WidgetType& type : builtin_types()) {
        for (const PropertyDef& definition : type.properties()) {
            field(definition, values);
        }
    }

    std::ranges::sort(values);
    values.erase(std::unique(values.begin(), values.end()), values.end());

    return values;
}

// --------------------------------------------------------------------------
// Name of a written symbol, otherwise nothing.
// --------------------------------------------------------------------------
std::optional<std::string> symbol_name(const ast::Expr& expression)
{
    if (const auto* symbol = expression.get<ast::Symbol>()) {
        return symbol->name;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
bool is_number_literal(const ast::Expr& expression)
{
    const auto* literal = expression.get<ast::Literal>();

    return literal && literal->value.is_quantity();
}

// --------------------------------------------------------------------------
// Name written as a value: a symbol or a string, otherwise nothing.
// --------------------------------------------------------------------------
std::optional<std::string> written_name(const ast::Expr& expression)
{
    const auto* literal = expression.get<ast::Literal>();
    if (literal && literal->value.is<std::string>()) {
        return literal->value.text();
    }

    return symbol_name(expression);
}

// --------------------------------------------------------------------------
// Type of `types`, or that of the tags of a text, otherwise that of the common properties, a Spacer.
// --------------------------------------------------------------------------
const WidgetType& type_or_spacer(const std::string& type, const TypeRegistry& types)
{
    if (type == markup_tag_type().name()) {
        return markup_tag_type();
    }

    const WidgetType* found = types.find(type);

    return found ? *found : builtin_type("Spacer");
}

}   // namespace

// --------------------------------------------------------------------------
bool is_builtin_type(const std::string& type)
{
    return std::ranges::any_of(builtin_types(), [&](const WidgetType& builtin) { return builtin.name() == type; });
}

// --------------------------------------------------------------------------
std::vector<std::string> builtin_properties()
{
    return collect([](const PropertyDef& definition, std::vector<std::string>& names) { names.push_back(definition.name); });
}

// --------------------------------------------------------------------------
std::vector<std::string> builtin_keywords()
{
    return collect([](const PropertyDef& definition, std::vector<std::string>& keywords) {
        keywords.insert(keywords.end(), definition.keywords.begin(), definition.keywords.end());
    });
}

// --------------------------------------------------------------------------
bool is_floating(const std::string& type, const TypeRegistry& types)
{
    const WidgetType* widget_type = types.find(type);

    return widget_type && widget_type->floating();
}

// --------------------------------------------------------------------------
bool has_no_states(const std::string& type, const TypeRegistry& types)
{
    return type == "Tooltip" || type == markup_tag_type().name() || is_floating(type, types);
}

// --------------------------------------------------------------------------
bool allows_state(const std::string& type, const ast::State state)
{
    switch (state) {
        case ast::State::Checked:
            return type == "Tab" || type == "TreeItem" || type == "Toggle" || type == "MenuItem";
        case ast::State::Focus:
            return type == "TextEdit";
        default:
            return true;
    }
}

// --------------------------------------------------------------------------
std::string state_name(const ast::State state)
{
    switch (state) {
        case ast::State::Hover:
            return "hover";
        case ast::State::Pressed:
            return "pressed";
        case ast::State::Disabled:
            return "disabled";
        case ast::State::Checked:
            return "checked";
        case ast::State::Focus:
            return "focus";
        default:
            return "";
    }
}

// --------------------------------------------------------------------------
std::string state_types(const ast::State state)
{
    switch (state) {
        case ast::State::Checked:
            return "a Tab, a TreeItem, a Toggle or a MenuItem";
        case ast::State::Focus:
            return "a TextEdit";
        default:
            return "";
    }
}

// --------------------------------------------------------------------------
std::optional<PropSpec> property_spec(const std::string& type, const std::string& property, const TypeRegistry& types)
{
    const WidgetType& widget_type = type_or_spacer(type, types);
    if (!widget_type.accepts(property)) {
        return std::nullopt;
    }

    const PropertyDef& definition = widget_type.property(property);

    return PropSpec{definition.kind, definition.keywords};
}

// --------------------------------------------------------------------------
bool type_has_event(const std::string& type, const std::string& event, const TypeRegistry& types)
{
    return type_or_spacer(type, types).has_event(event);
}

// --------------------------------------------------------------------------
Slot property_slot(const PropKind kind, const std::size_t index, const std::size_t count)
{
    switch (kind) {
        case PropKind::Length:
        case PropKind::Spacing:
            return Slot::Length;
        case PropKind::FontSize:
            return Slot::FontSize;
        case PropKind::Size:
        case PropKind::Background:
            return Slot::Size;
        case PropKind::Number:
            return Slot::Number;

        // Thickness, then a color.
        case PropKind::Border:
            if (index == 0) {
                return Slot::Length;
            }
            return Slot::None;

        // A number is the size, wherever it is written (the order is checked apart).
        case PropKind::Font:
            return Slot::FontSize;

        // `grow shrink basis`, or `grow` alone.
        case PropKind::Flex:
            if (count == kFlexCount && index == kFlexBasisIndex) {
                return Slot::Size;
            }
            if (count == kFlexCount || count == 1) {
                return Slot::Number;
            }
            return Slot::None;

        default:
            return Slot::None;
    }
}

// --------------------------------------------------------------------------
std::optional<std::string> slot_error(const Slot slot, const Quantity& quantity, const bool zero)
{
    const bool unitless = std::holds_alternative<double>(quantity);
    const bool percent = std::holds_alternative<Percent>(quantity);
    const bool em = std::holds_alternative<Em>(quantity);
    switch (slot) {
        case Slot::Number:
            if (!unitless) {
                return fmt::format("unitless number expected, not {}", unit_name(quantity));
            }
            break;
        case Slot::Length:
            if (unitless && !zero) {
                return std::string("unitless length (write for example 8px or 1dpx)");
            }
            if (percent) {
                return std::string("% not allowed here (px or dpx expected)");
            }
            if (em) {
                return std::string("em not allowed here (px or dpx expected)");
            }
            break;
        case Slot::Size:
            if (unitless && !zero) {
                return std::string("unitless length (write for example 8px, 1dpx or 50%)");
            }
            if (em) {
                return std::string("em not allowed here (px, dpx or % expected)");
            }
            break;
        case Slot::FontSize:
            if (unitless && !zero) {
                return std::string("unitless length (write for example 12px or 1.5em)");
            }
            if (percent) {
                return std::string("% not allowed here (px, dpx or em expected)");
            }
            break;
        default:
            break;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::optional<std::string> count_error(const PropKind kind, const std::size_t count)
{
    switch (kind) {
        case PropKind::Image:
        case PropKind::FontName:
        case PropKind::FontSize:
            if (count != 1) {
                return "one value expected";
            }
            break;
        case PropKind::Spacing:
            if (count != 1 && count != 2 && count != 4) {
                return "1, 2 or 4 values expected";
            }
            break;
        default:
            break;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::optional<std::string> type_error(const std::string& name, const PropSpec& spec, const Slot slot, const Value& value)
{
    if (value.is_null()) {
        return std::nullopt;
    }

    // Value given, in the message: a string with its text, otherwise its type.
    const bool is_name = value.is<Symbol>() || value.is<std::string>();
    const std::string given = value.is<std::string>() ? fmt::format("'{}'", value.text()) : value.describe();

    switch (spec.kind) {
        case PropKind::Enum:
            if (!is_name || std::ranges::find(spec.keywords, value.text()) == spec.keywords.end()) {
                return fmt::format("invalid value (expected: {}), not {}", fmt::join(spec.keywords, ", "), given);
            }
            break;

        // Numbers, `auto` for a length or a size.
        case PropKind::Length:
        case PropKind::Size:
        case PropKind::Number:
        case PropKind::FontSize:
        case PropKind::Spacing:
        case PropKind::Border:
        case PropKind::Flex: {
            const bool is_auto = is_name && value.text() == Keyword::auto_ && (slot == Slot::Length || slot == Slot::Size);
            if (slot != Slot::None && !value.is_quantity() && !is_auto) {
                return fmt::format("{} expected, not {}", slot == Slot::Number ? "number" : "length", given);
            }
            break;
        }

        // Boolean, or a number, true when it is not 0; `visible` and `enabled` take any value, like `if`.
        case PropKind::Bool:
            if (name != Property::visible && name != Property::enabled && !value.is<bool>() && !value.is_quantity()) {
                return fmt::format("boolean expected, not {}", given);
            }
            break;

        case PropKind::Text:
            if (value.data()) {
                return fmt::format("text expected, not {}", given);
            }
            break;

        case PropKind::FontName:
        case PropKind::Icon:
            if (!is_name) {
                return fmt::format("name expected, not {}", given);
            }
            break;

        default:
            break;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
FontPart font_part(const std::string& symbol)
{
    if (symbol == Keyword::regular || symbol == Keyword::bold) {
        return FontPart::Weight;
    }
    if (symbol == Keyword::normal || symbol == Keyword::italic) {
        return FontPart::Style;
    }

    return FontPart::Family;
}

// --------------------------------------------------------------------------
std::optional<FontPart> written_font_part(const ast::Expr& value)
{
    std::optional<FontPart> part;
    bool known = true;
    ast::for_each_choice(value, [&](const ast::Expr& choice) {
        // Part of this possible value: a symbol, a number (the size), or unknown.
        std::optional<FontPart> choice_part;
        if (const auto symbol = symbol_name(choice)) {
            choice_part = font_part(*symbol);
        }
        else if (is_number_literal(choice)) {
            choice_part = FontPart::Size;
        }

        // Unknown, or different from the previous possible values.
        if (!choice_part || (part && *part != *choice_part)) {
            known = false;
        }
        part = choice_part;
    });

    if (!known) {
        return std::nullopt;
    }

    return part;
}

// --------------------------------------------------------------------------
std::optional<std::string> step_error(const double step)
{
    if (!(step > 0)) {
        return fmt::format("number > 0 expected, not {}", format_number(step));
    }
    if (decimals_needed(step) > kMaxDecimals) {
        return fmt::format("at most {} decimals expected", kMaxDecimals);
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::optional<std::string> slider_range_error(const double min, const double max, const double step)
{
    const double steps = (max - min) / step;
    if (std::abs(steps - std::round(steps)) > kStepCountTolerance) {
        return fmt::format("max - min ({}) is not a multiple of step ({})", format_number(max - min), format_number(step));
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
int slider_decimals(const double min, const double step)
{
    return std::min(kMaxDecimals, std::max(decimals_needed(min), decimals_needed(step)));
}

// --------------------------------------------------------------------------
double slider_value(const double min, const double max, const double step, const double fraction)
{
    // Nearest step of the grid, written with the decimals of the slider: 3 × 0.1 gives 0.3.
    const double steps = step > 0 ? std::round(fraction * (max - min) / step) : 0;
    const double value = round_to(min + steps * step, slider_decimals(min, step));

    return std::clamp(value, std::min(min, max), std::max(min, max));
}

// --------------------------------------------------------------------------
std::optional<Value> written_value(const ast::Expr& expression)
{
    if (const auto* literal = expression.get<ast::Literal>()) {
        return literal->value;
    }
    if (const auto* symbol = expression.get<ast::Symbol>()) {
        return Value::Symbol(symbol->name);
    }
    if (const auto* image = expression.get<ast::Image>()) {
        return Value::Image(image->source->image);
    }

    // A color computed when drawing: its value does not matter.
    if (expression.is<ast::Rgb>() || expression.is<ast::ColorFunction>()) {
        return Value::Color(Color{});
    }

    // Negative number.
    if (const auto* negate = expression.get<ast::Negate>()) {
        const auto operand = written_value(*negate->operand);
        if (const auto quantity = operand ? operand->quantity() : std::nullopt) {
            return Value::Quantity(*arithmetic(Multiply{}, -1.0, *quantity));
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::string unknown_image(const std::string& name)
{
    const std::string message = fmt::format("no image loaded under the name '{}'", name);
    if (!name.ends_with(".png")) {
        return message;
    }

    return fmt::format("{} (for a file, write image(\"{}\"))", message, name);
}

// --------------------------------------------------------------------------
std::vector<ast::Property> split_layers(const ast::Property& property)
{
    // Each layer with its values, and the index of its `/` among them.
    std::vector<ast::Property> layers(1);
    layers.front().pos = property.pos;
    layers.front().name = property.name;
    auto separator = property.separators.begin();
    for (std::size_t index = 0; index < property.values.size(); ++index) {
        if (separator != property.separators.end() && separator->index == index) {
            if (separator->kind == ast::Separator::Kind::Comma) {
                layers.push_back({
                    .pos = property.values[index].pos,
                    .name = property.name,
                    .values = {},
                    .separators = {},
                });
            }
            else {
                layers.back().separators.push_back({
                    .kind = ast::Separator::Kind::Slash,
                    .index = layers.back().values.size(),
                });
            }
            ++separator;
        }
        layers.back().values.push_back(property.values[index]);
    }

    return layers;
}

// --------------------------------------------------------------------------
std::optional<std::string> written_layer_error(const ast::Property& layer, const bool last)
{
    // Values before the `/`, then after it; `known` false when one of them depends on a variable or a condition.
    const std::size_t slash = layer.separators.empty() ? layer.values.size() : layer.separators.front().index;
    Value::Layer written;
    bool known = true;
    for (std::size_t index = 0; index < layer.values.size(); ++index) {
        const auto value = written_value(layer.values[index]);
        if (!value) {
            known = false;
            continue;
        }

        // A wrong unit is reported by the check of the units.
        const auto quantity = value->quantity();
        if (quantity && slot_error(Slot::Size, *quantity, magnitude(*quantity) == 0)) {
            return std::nullopt;
        }
        Value::Values& part = index < slash ? written.values : written.after_slash;
        part.push_back(*value);
    }
    if (known) {
        return background_layer_error(layer.name, written, last);
    }
    if (slash < layer.values.size() && layer.name != Property::background) {
        return "'/' only allowed in background";
    }

    // Otherwise each value on its own, unless it is part of a size.
    for (std::size_t index = 0; index < slash; ++index) {
        std::optional<std::string> message;
        ast::for_each_choice(layer.values[index], [&](const ast::Expr& choice) {
            if (const auto value = written_value(choice); value && !message) {
                message = background_layer_error(layer.name, {.values = {*value}, .after_slash = {}}, last);
            }
        });
        if (message) {
            return message;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
bool check_literal(const ast::Property& property, const PropSpec& spec, const Assets& assets, std::vector<Diagnostic>& diagnostics)
{
    const auto first = diagnostics.size();

    // Error at a position, and error on a value, named when it is a symbol.
    const auto error = [&](const ast::Pos& pos, std::string message) {
        diagnostics.push_back({Diagnostic::Severity::Error, pos.file, pos.line, pos.column, std::move(message)});
    };
    const auto bad = [&](const ast::Expr& value, const std::string& what) {
        const auto symbol = symbol_name(value);
        const std::string name = symbol ? fmt::format(" '{}'", *symbol) : std::string();
        error(value.pos, fmt::format("{}: {}{}", property.name, what, name));
    };

    // Symbols of the possible values of `value` that `refused` rejects.
    const auto check_symbols = [&](const ast::Expr& value, const std::string& what, const auto& refused) {
        ast::for_each_choice(value, [&](const ast::Expr& choice) {
            if (const auto symbol = symbol_name(choice); symbol && refused(*symbol)) {
                bad(choice, what);
            }
        });
    };
    const auto any = [](const std::string&) { return true; };
    const auto check_color = [&](const ast::Expr& value) {
        check_symbols(value, "invalid color", [&](const std::string& symbol) { return !find_engine_color(symbol); });
    };

    // Family that a layout can name: loaded, with a regular face.
    const auto check_family = [&](const ast::Expr& value) {
        ast::for_each_choice(value, [&](const ast::Expr& choice) {
            const auto symbol = symbol_name(choice);
            if (!symbol) {
                return;
            }
            const auto it = assets.fonts.find(*symbol);
            if (it == assets.fonts.end()) {
                bad(choice, "invalid font family");
            }
            else if (!it->second.regular()) {
                bad(choice, "font family without a regular face");
            }
        });
    };

    // Image named by a symbol or a string: loaded by the host.
    const auto check_image_name = [&](const ast::Expr& choice) {
        if (const auto name = written_name(choice); name && !assets.images.contains(*name)) {
            error(choice.pos, fmt::format("{}: {}", property.name, unknown_image(*name)));
        }
    };

    // Separators and image files, in the properties that take them only.
    const auto& values = property.values;
    if (spec.kind != PropKind::Background && !property.separators.empty()) {
        const char* separator = property.separators.front().kind == ast::Separator::Kind::Comma ? "," : "/";
        error(property.pos, fmt::format("{}: '{}' not allowed here", property.name, separator));
    }
    if (spec.kind != PropKind::Background && spec.kind != PropKind::Image) {
        for (const auto& value : values) {
            ast::for_each_choice(value, [&](const ast::Expr& choice) {
                if (choice.is<ast::Image>()) {
                    error(choice.pos, fmt::format("{}: image not allowed here", property.name));
                }
            });
        }
    }

    // Type of the written values. The units are checked apart; so are the symbols, except in the kinds below.
    const bool symbols_too = spec.kind == PropKind::Spacing || spec.kind == PropKind::Flex || spec.kind == PropKind::Bool;
    for (std::size_t index = 0; index < values.size(); ++index) {
        const Slot slot = property_slot(spec.kind, index, values.size());
        ast::for_each_choice(values[index], [&](const ast::Expr& choice) {
            const auto written = written_value(choice);
            if (!written || written->is<ImagePtr>() || (written->is<Symbol>() && !symbols_too)) {
                return;
            }
            if (const auto message = type_error(property.name, spec, slot, *written)) {
                error(choice.pos, fmt::format("{}: {}", property.name, *message));
            }
        });
    }

    // Values against the kind of the property.
    if (const auto message = count_error(spec.kind, values.size())) {
        error(property.pos, fmt::format("{}: {}", property.name, *message));
    }
    switch (spec.kind) {
        case PropKind::Image:
            for (const auto& value : values) {
                ast::for_each_choice(value, [&](const ast::Expr& choice) {
                    const auto written = written_value(choice);
                    if (written && !is_image_value(*written)) {
                        bad(choice, kImageExpected);
                    }
                    check_image_name(choice);
                });
            }
            break;

        // Layers, then the names of images, or of colors in the shorthand.
        case PropKind::Background: {
            const std::vector<ast::Property> layers = split_layers(property);
            for (std::size_t index = 0; index < layers.size(); ++index) {
                const bool last = index + 1 == layers.size();
                if (const auto message = written_layer_error(layers[index], last)) {
                    error(layers[index].pos, fmt::format("{}: {}", property.name, *message));
                    continue;
                }
                for (const auto& value : layers[index].values) {
                    if (property.name == Property::background_image) {
                        ast::for_each_choice(value, check_image_name);
                    }
                    else if (property.name == Property::background) {
                        check_symbols(value, "invalid color", [](const std::string& symbol) {
                            return is_background_color_name(symbol) && !find_engine_color(symbol);
                        });
                    }
                }
            }
            break;
        }

        case PropKind::Color:
            for (const auto& value : values) {
                check_color(value);
            }
            break;

        // [family] [weight] [style] [size]: rank of each written part; a part that depends on a variable has none and
        // is not counted in the order.
        case PropKind::Font: {
            int last = -1;
            bool ordered = true;
            for (const auto& value : values) {
                const auto part = written_font_part(value);
                if (!part) {
                    continue;
                }
                if (*part == FontPart::Family) {
                    check_family(value);
                }
                if (int(*part) <= last) {
                    ordered = false;
                }
                last = int(*part);
            }
            if (!ordered) {
                error(property.pos, fmt::format("{}: '[family] [weight] [style] [size]' expected, in this order", property.name));
            }
            break;
        }

        case PropKind::FontName:
            for (const auto& value : values) {
                check_family(value);
            }
            break;
        case PropKind::FontSize:
            for (const auto& value : values) {
                check_symbols(value, "invalid font size", any);
            }
            break;
        case PropKind::Icon:
            for (const auto& value : values) {
                check_symbols(value, "invalid icon", [&](const std::string& symbol) { return !assets.icons.contains(symbol); });
            }
            break;
        case PropKind::Enum: {
            const std::string what = fmt::format("invalid value (expected: {})", fmt::join(spec.keywords, ", "));
            const auto refused = [&](const std::string& symbol) { return std::ranges::find(spec.keywords, symbol) == spec.keywords.end(); };
            for (const auto& value : values) {
                check_symbols(value, what, refused);
            }
            break;
        }

        // Numbers: `auto` only for a length or a size; the written steps of a Slider checked.
        case PropKind::Length:
        case PropKind::Size:
        case PropKind::Number:
            for (const auto& value : values) {
                check_symbols(value, "invalid number",
                              [&](const std::string& symbol) { return spec.kind == PropKind::Number || symbol != Keyword::auto_; });
            }
            if (property.name != Property::step) {
                break;
            }
            for (const auto& value : values) {
                ast::for_each_choice(value, [&](const ast::Expr& choice) {
                    if (!is_number_literal(choice)) {
                        return;
                    }
                    if (const auto message = step_error(choice.get<ast::Literal>()->value.number())) {
                        error(choice.pos, fmt::format("{}: {}", property.name, *message));
                    }
                });
            }
            break;

        // Thickness, then color.
        case PropKind::Border:
            if (!values.empty()) {
                check_symbols(values.front(), "invalid width", any);
            }
            if (values.size() > kBorderColorIndex) {
                check_color(values[kBorderColorIndex]);
            }
            break;

        // `grow shrink basis`, or a number alone.
        case PropKind::Flex: {
            const bool grow_alone = values.size() == 1 && is_number_literal(values.front());
            if (values.size() != kFlexCount && !grow_alone) {
                error(property.pos, fmt::format("{}: 'grow shrink basis' expected", property.name));
            }
            break;
        }

        default:
            break;
    }

    return diagnostics.size() == first;
}

}   // namespace sle
