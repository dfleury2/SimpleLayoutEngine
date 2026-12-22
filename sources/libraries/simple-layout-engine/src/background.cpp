#include <sle/internal/background.hpp>
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/image_layout.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/schema.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <utility>

namespace sle {

namespace {

// Number of a percentage that is the whole area.
constexpr float kWhole = 100.0f;

// Center of an axis, in fraction of its size.
constexpr float kCenter = 0.5f;

// Values of a position with a side and a distance, on one axis.
constexpr std::size_t kSideAndDistance = 2;

// --------------------------------------------------------------------------
bool is_keyword(const Value& value, const std::string& keyword)
{
    return value.is<Symbol>() && value.text() == keyword;
}

// --------------------------------------------------------------------------
bool is_horizontal_side(const Value& value)
{
    return is_keyword(value, Keyword::left) || is_keyword(value, Keyword::right);
}

// --------------------------------------------------------------------------
bool is_vertical_side(const Value& value)
{
    return is_keyword(value, Keyword::top) || is_keyword(value, Keyword::bottom);
}

// --------------------------------------------------------------------------
bool is_position_part(const Value& value)
{
    return value.is_quantity() || is_horizontal_side(value) || is_vertical_side(value) || is_keyword(value, Keyword::center);
}

// --------------------------------------------------------------------------
bool is_repeat(const Value& value)
{
    return is_keyword(value, Keyword::repeat) || is_keyword(value, Keyword::repeat_x) || is_keyword(value, Keyword::repeat_y) ||
           is_keyword(value, Keyword::no_repeat);
}

// --------------------------------------------------------------------------
bool is_origin(const Value& value)
{
    return is_keyword(value, Keyword::padding_box) || is_keyword(value, Keyword::content_box);
}

// --------------------------------------------------------------------------
// Text of a value in a message: its name or its text, otherwise its kind.
// --------------------------------------------------------------------------
std::string shown(const Value& value)
{
    const std::string& text = value.text();

    return text.empty() ? value.describe() : fmt::format("'{}'", text);
}

// --------------------------------------------------------------------------
// Rejection of the unit of a number, a length in px, dpx or %; nothing for another value.
// --------------------------------------------------------------------------
std::optional<std::string> unit_rejection(const Value& value)
{
    const auto quantity = value.quantity();
    if (!quantity) {
        return std::nullopt;
    }

    return slot_error(Slot::Size, *quantity, magnitude(*quantity) == 0);
}

}   // namespace

// --------------------------------------------------------------------------
bool is_background_property(const std::string& name)
{
    return name == Property::background || name.starts_with("background-");
}

// --------------------------------------------------------------------------
bool is_background_color_name(const std::string& name)
{
    const Value symbol = Value::Symbol(name);
    const bool size = name == Keyword::auto_ || name == Keyword::cover || name == Keyword::contain;

    return !size && !is_position_part(symbol) && !is_repeat(symbol) && !is_origin(symbol);
}

// --------------------------------------------------------------------------
Value layers_value(Value::LayerList layers)
{
    if (layers.size() == 1 && layers.front().after_slash.empty()) {
        return Value::List(layers.front().values);
    }

    return Value::Layers(std::move(layers));
}

// --------------------------------------------------------------------------
Value::LayerList background_layers(const Value& value)
{
    // Values one after the other, those of a list in its place.
    const auto flat = [](const std::span<const Value> values) {
        Value::Values items;
        for (const Value& item : values) {
            if (item.is_null()) {
                items.push_back(item);
                continue;
            }
            const auto nested = item.items();
            items.insert(items.end(), nested.begin(), nested.end());
        }
        if (items.empty()) {
            items.push_back(Value::Null());
        }
        return items;
    };

    // A single layer.
    const auto* written = value.get<Value::LayerList>();
    if (!written) {
        return {{
            .values = flat({&value, 1}),
            .after_slash = {},
        }};
    }

    // Layers separated by commas.
    Value::LayerList layers;
    for (const Value::Layer& layer : *written) {
        layers.push_back({
            .values = flat(layer.values),
            .after_slash = layer.after_slash.empty() ? Value::Values() : flat(layer.after_slash),
        });
    }

    return layers;
}

// --------------------------------------------------------------------------
BackgroundPosition split_background_position(const std::span<const Value> values)
{
    const Value center = Value::Symbol(Keyword::center);
    const auto fail = [](std::string message) { return BackgroundPosition{.x = {}, .y = {}, .error = std::move(message)}; };
    for (const Value& value : values) {
        if (!is_position_part(value)) {
            return fail(fmt::format("position expected, not {}", shown(value)));
        }
        if (auto message = unit_rejection(value)) {
            return fail(std::move(*message));
        }
    }

    // One value: the other axis is centered.
    if (values.size() == 1) {
        if (is_vertical_side(values.front())) {
            return {.x = {center}, .y = {values.front()}, .error = {}};
        }
        return {.x = {values.front()}, .y = {center}, .error = {}};
    }

    // Two values: `x y`, or two keywords in any order.
    if (values.size() == 2) {
        const Value& first = values[0];
        const Value& second = values[1];
        const bool keywords = !first.is_quantity() && !second.is_quantity();
        const bool swapped = keywords && (is_vertical_side(first) || is_horizontal_side(second));
        const Value& x = swapped ? second : first;
        const Value& y = swapped ? first : second;
        if (is_vertical_side(x) || is_horizontal_side(y)) {
            return fail("two values are 'x y' (write for example right 8px, or right 8px bottom 8px)");
        }
        return {.x = {x}, .y = {y}, .error = {}};
    }

    // Three or four values: each side followed by its distance, `center` alone.
    constexpr std::size_t kMaxValues = 2 * kSideAndDistance;
    if (values.empty() || values.size() > kMaxValues) {
        return fail("1 to 4 values expected");
    }
    BackgroundPosition position;
    bool centered = false;
    for (std::size_t index = 0; index < values.size(); ++index) {
        const Value& side = values[index];
        if (is_keyword(side, Keyword::center) && !centered) {
            centered = true;
            continue;
        }
        Value::Values& axis = is_horizontal_side(side) ? position.x : position.y;
        const bool is_side = is_horizontal_side(side) || is_vertical_side(side);
        if (!is_side || !axis.empty()) {
            return fail("a side then its distance expected for each axis (write for example right 8px bottom 8px)");
        }
        axis.push_back(side);
        if (index + 1 < values.size() && values[index + 1].is_quantity()) {
            ++index;
            axis.push_back(values[index]);
        }
    }

    // Axis of `center`.
    for (Value::Values* axis : {&position.x, &position.y}) {
        if (axis->empty()) {
            axis->push_back(center);
        }
    }

    return position;
}

// --------------------------------------------------------------------------
BackgroundParts split_background_layer(const Value::Layer& layer)
{
    BackgroundParts parts{
        .image = Value::Null(),
        .x = {Value::Percent(0)},
        .y = {Value::Percent(0)},
        .size = {Value::Symbol(Keyword::auto_)},
        .repeat = Value::Symbol(Keyword::repeat),
        .origin = Value::Symbol(Keyword::padding_box),
        .color = std::nullopt,
        .error = {},
    };
    bool has_image = false;
    bool has_position = false;
    bool has_repeat = false;
    bool has_origin = false;

    // Part written once in the layer.
    const auto once = [&](bool& written, const std::string& what) {
        if (std::exchange(written, true)) {
            parts.error = fmt::format("{} written twice in the same layer", what);
        }
    };

    // Parts of `values`, known by their values; the values of a position are written together.
    const auto read = [&](const std::span<const Value> values) {
        for (std::size_t index = 0; index < values.size() && parts.error.empty(); ++index) {
            const Value& value = values[index];
            if (is_position_part(value)) {
                std::size_t end = index;
                while (end < values.size() && is_position_part(values[end])) {
                    ++end;
                }
                once(has_position, "position");
                BackgroundPosition position = split_background_position(values.subspan(index, end - index));
                if (parts.error.empty()) {
                    parts.error = std::move(position.error);
                }
                parts.x = std::move(position.x);
                parts.y = std::move(position.y);
                index = end - 1;
            }
            else if (value.is_null() || value.is<ImagePtr>()) {
                once(has_image, "image");
                parts.image = value;
            }
            else if (is_repeat(value)) {
                once(has_repeat, "repeat");
                parts.repeat = value;
            }
            else if (is_origin(value)) {
                once(has_origin, "origin");
                parts.origin = value;
            }
            else if (value.is<Color>() || value.is<std::string>() || (value.is<Symbol>() && is_background_color_name(value.text()))) {
                bool has_color = parts.color.has_value();
                once(has_color, "color");
                parts.color = value;
            }
            else {
                parts.error = fmt::format("invalid value: {}", shown(value));
            }
        }
    };
    read(layer.values);
    if (layer.after_slash.empty() || !parts.error.empty()) {
        return parts;
    }

    // Size after the `/`, which follows a position: one or two lengths or `auto`, or `cover` or `contain`; then the
    // other parts.
    if (layer.values.empty() || !is_position_part(layer.values.back())) {
        parts.error = "a size after '/' follows a position (write for example center / cover)";
        return parts;
    }
    const std::span<const Value> after(layer.after_slash);
    const auto is_length = [](const Value& value) { return value.is_quantity() || is_keyword(value, Keyword::auto_); };
    const bool one_keyword = is_keyword(after.front(), Keyword::cover) || is_keyword(after.front(), Keyword::contain);
    std::size_t count = one_keyword ? 1 : 0;
    while (!one_keyword && count < after.size() && is_length(after[count])) {
        ++count;
    }
    parts.size.assign(after.begin(), after.begin() + std::ptrdiff_t(count));
    if (const auto message = background_layer_error(Property::background_size, {.values = parts.size, .after_slash = {}}, true)) {
        parts.error = *message;
        return parts;
    }
    read(after.subspan(count));

    return parts;
}

// --------------------------------------------------------------------------
std::optional<std::string> background_layer_error(const std::string& name, const Value::Layer& layer, const bool last)
{
    // Shorthand: its parts, the color in the last layer only.
    if (name == Property::background) {
        BackgroundParts parts = split_background_layer(layer);
        if (!parts.error.empty()) {
            return std::move(parts.error);
        }
        if (parts.color && !last) {
            return "the color is only allowed in the last layer";
        }
        return std::nullopt;
    }
    if (!layer.after_slash.empty()) {
        return "'/' only allowed in background";
    }

    // `null`: the initial value.
    const Value::Values& values = layer.values;
    const bool alone = values.size() == 1;
    if (alone && values.front().is_null()) {
        return std::nullopt;
    }

    if (name == Property::background_image) {
        const bool image = alone && (values.front().is<ImagePtr>() || values.front().is<Symbol>() || values.front().is<std::string>());
        if (!image) {
            return "one image expected per layer: image(\"file.png\"), the name of an image or null";
        }
        return std::nullopt;
    }
    if (name == Property::background_repeat) {
        if (!alone || !is_repeat(values.front())) {
            return "repeat, repeat-x, repeat-y or no-repeat expected";
        }
        return std::nullopt;
    }
    if (name == Property::background_origin) {
        if (!alone || !is_origin(values.front())) {
            return "padding-box or content-box expected";
        }
        return std::nullopt;
    }
    if (name == Property::background_position) {
        BackgroundPosition position = split_background_position(values);
        if (!position.error.empty()) {
            return std::move(position.error);
        }
        return std::nullopt;
    }

    // Units of the lengths, for a size or an axis.
    for (const Value& value : values) {
        if (auto message = unit_rejection(value)) {
            return message;
        }
    }

    // One axis: a keyword or a length, or a side and its distance.
    if (name == Property::background_position_x || name == Property::background_position_y) {
        const bool horizontal = name == Property::background_position_x;
        const auto is_side = [&](const Value& value) { return horizontal ? is_horizontal_side(value) : is_vertical_side(value); };
        const bool place =
            alone && (values.front().is_quantity() || is_side(values.front()) || is_keyword(values.front(), Keyword::center));
        const bool distance = values.size() == kSideAndDistance && is_side(values[0]) && values[1].is_quantity();
        if (!place && !distance) {
            const std::string sides = horizontal ? "left, center, right" : "top, center, bottom";
            return fmt::format("{}, a length or a %, or a side then its distance expected", sides);
        }
        return std::nullopt;
    }

    // Size: `cover` or `contain`, or a width and a height.
    const bool keyword = alone && (is_keyword(values.front(), Keyword::cover) || is_keyword(values.front(), Keyword::contain));
    const bool lengths = !values.empty() && values.size() <= 2 && std::ranges::all_of(values, [](const Value& value) {
        return value.is_quantity() || is_keyword(value, Keyword::auto_);
    });
    if (!keyword && !lengths) {
        return "size expected: cover, contain, or one or two of a length, a % or auto";
    }
    if (std::ranges::any_of(values, [](const Value& value) { return value.is_quantity() && value.number() < 0; })) {
        return "negative size";
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::optional<std::string> background_error(const std::string& name, const Value& value)
{
    const Value::LayerList layers = background_layers(value);
    for (std::size_t index = 0; index < layers.size(); ++index) {
        const bool last = index + 1 == layers.size();
        if (auto message = background_layer_error(name, layers[index], last)) {
            return message;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
AxisPosition axis_position(const std::span<const Value> values, const float k)
{
    if (values.empty()) {
        return {};
    }

    // Side, center, or the start of the axis for a length.
    AxisPosition position;
    const Value& first = values.front();
    const bool from_end = is_keyword(first, Keyword::right) || is_keyword(first, Keyword::bottom);
    if (is_keyword(first, Keyword::center)) {
        position.fraction = kCenter;
    }
    else if (from_end) {
        position.fraction = 1;
    }

    // Distance from it, inwards.
    const Value& distance = values.back();
    const float direction = from_end ? -1.0f : 1.0f;
    if (const auto* percent = distance.get<Percent>()) {
        position.fraction += direction * float(percent->value) / kWhole;
    }
    else {
        position.offset = direction * output_px(distance, k);
    }

    return position;
}

// --------------------------------------------------------------------------
Vec2 background_size(const std::span<const Value> values, const Vec2 natural, const Vec2 room, const float k)
{
    if (values.empty()) {
        return natural;
    }
    if (is_keyword(values.front(), Keyword::cover)) {
        return fit_size(ImageFit::Cover, natural, room);
    }
    if (is_keyword(values.front(), Keyword::contain)) {
        return fit_size(ImageFit::Contain, natural, room);
    }

    // Written lengths; nothing for `auto` or a height that is not written.
    const auto length = [&](const Value& value, const float whole) -> std::optional<float> {
        if (!value.is_quantity()) {
            return std::nullopt;
        }
        if (const auto* percent = value.get<Percent>()) {
            return whole * float(percent->value) / kWhole;
        }
        return output_px(value, k);
    };
    const auto width = length(values.front(), room.x);
    const auto height = values.size() > 1 ? length(values[1], room.y) : std::nullopt;

    return proportional_size(natural, width, height);
}

// --------------------------------------------------------------------------
const Value::Values& background_layer_of(const Value::LayerList& layers, const std::size_t index)
{
    return layers.at(index % layers.size()).values;
}

}   // namespace sle
