#pragma once

#include <sle/geometry.hpp>
#include <sle/internal/value.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Properties `background-*` that go with an image, and their shorthand `background`: layers written with commas, parts
// of a layer, place of the images.
namespace sle {

// --------------------------------------------------------------------------
// `background` or one of the properties it covers.
// --------------------------------------------------------------------------
[[nodiscard]] bool is_background_property(const std::string& name);

// --------------------------------------------------------------------------
// False for the keywords of `background`, those of its position, size, repeat and origin: any other name is a color.
// --------------------------------------------------------------------------
[[nodiscard]] bool is_background_color_name(const std::string& name);

// --------------------------------------------------------------------------
// Layers of the value of a background property: those written, otherwise a single one with all its values. The values
// are flat (a variable of several values gives its own), one at least; `null` keeps its place.
// --------------------------------------------------------------------------
[[nodiscard]] Value::LayerList background_layers(const Value& value);

// --------------------------------------------------------------------------
// `background-position` of a layer, split by axis: a keyword, a length or a percentage, or a side and a distance from it.
// --------------------------------------------------------------------------
struct BackgroundPosition
{
    Value::Values x;
    Value::Values y;
    std::string error;   // empty if the position is correct
};
[[nodiscard]] BackgroundPosition split_background_position(std::span<const Value> values);

// --------------------------------------------------------------------------
// Layer of the shorthand `background`, split by property; the parts not written have their initial value.
// `color`: only that of the last layer is used.
// --------------------------------------------------------------------------
struct BackgroundParts
{
    Value image;
    Value::Values x;
    Value::Values y;
    Value::Values size;
    Value repeat;
    Value origin;
    std::optional<Value> color;
    std::string error;   // empty if the layer is correct
};
[[nodiscard]] BackgroundParts split_background_layer(const Value::Layer& layer);

// --------------------------------------------------------------------------
// Value of a property written with `layers`: its only layer as a plain value.
// --------------------------------------------------------------------------
[[nodiscard]] Value layers_value(Value::LayerList layers);

// --------------------------------------------------------------------------
// Rejection of a layer of the property `name`, `last` of its list, or nothing. The names of the images and of the
// colors are not looked up.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::string> background_layer_error(const std::string& name, const Value::Layer& layer, bool last);

// --------------------------------------------------------------------------
// Rejection of the value of the property `name`, or nothing.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::string> background_error(const std::string& name, const Value& value);

// --------------------------------------------------------------------------
// Place of an image on an axis: the point at `fraction` of the image is `offset` output pixels after the point at
// `fraction` of the area.
// --------------------------------------------------------------------------
struct AxisPosition
{
    float fraction = 0;
    float offset = 0;

    // Start of an image of size `size` in an area of size `room` that starts at `start`.
    [[nodiscard]] float place(const float start, const float room, const float size) const
    {
        return start + (room - size) * fraction + offset;
    }
};

// --------------------------------------------------------------------------
// Place given by the values of `background-position-x` or `background-position-y`; `k`: output pixels per px.
// --------------------------------------------------------------------------
[[nodiscard]] AxisPosition axis_position(std::span<const Value> values, float k);

// --------------------------------------------------------------------------
// Size given by the values of `background-size` to an image of size `natural`, in an area of size `room`.
// --------------------------------------------------------------------------
[[nodiscard]] Vec2 background_size(std::span<const Value> values, Vec2 natural, Vec2 room, float k);

// --------------------------------------------------------------------------
// Value of a background property for the image `index`: the layers of the property start again from the first one.
// --------------------------------------------------------------------------
[[nodiscard]] const Value::Values& background_layer_of(const Value::LayerList& layers, std::size_t index);

}   // namespace sle
