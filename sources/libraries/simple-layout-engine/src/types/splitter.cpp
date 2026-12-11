#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>
#include <cmath>

namespace sle {

// --------------------------------------------------------------------------
float splitter_dragged_size(const SplitInfo& split, const float size_at_press, const float delta)
{
    const float size = size_at_press + split.direction * delta;

    return std::clamp(size, split.min, split.max);
}

// --------------------------------------------------------------------------
Vec2 SplitterType::measure(const Widget& widget, const MeasureContext&) const
{
    const float thickness = output_px(get(widget, Property::thickness), widget.box.k);

    return {
        .x = thickness,
        .y = thickness,
    };
}

// --------------------------------------------------------------------------
SplitterLook SplitterType::look(const Widget& widget, const DrawContext& context) const
{
    const bool active = context.hovered(widget) && widget.box.enabled;

    // Color written by a state the node is in (`:disabled` aside): it wins over the muted color.
    const auto writes_color = [&](const StateProp& prop) {
        return prop.name == Property::color && prop.state != ast::State::Disabled && prop.state <= widget.state;
    };
    const bool color_from_state = std::ranges::any_of(widget.states, writes_color);

    // Under the pointer: muted color and wider line; at least one output pixel.
    const bool muted = active && !color_from_state;
    const Color color = muted ? context.named(EngineColor::Muted) : context.color(widget, get(widget, Property::color));
    const float thickness = active ? kActiveThickness : kThickness;

    return {
        .color = color,
        .thickness = std::max(1.0f, thickness * widget.box.k),
    };
}

// --------------------------------------------------------------------------
void SplitterType::draw(const Widget& widget, DrawContext& context) const
{
    // Without neighbors, nothing to resize: a warning instead of the line.
    if (!widget.split) {
        context.warn(widget, "Splitter: expected between two children of a Row or Column");
        return;
    }

    const SplitterLook appearance = look(widget, context);
    const Rect& rect = widget.rect;
    const float thickness = appearance.thickness;

    // Line across the axis of the parent, centered in the rectangle.
    Rect line;
    if (widget.split->axis == Axis::X) {
        line = {
            .x = rect.x + (rect.w - thickness) / 2,
            .y = rect.y,
            .w = thickness,
            .h = rect.h,
        };
    }
    else {
        line = {
            .x = rect.x,
            .y = rect.y + (rect.h - thickness) / 2,
            .w = rect.w,
            .h = thickness,
        };
    }
    context.painter().rect(line, {appearance.color}, {}, {});
}

// --------------------------------------------------------------------------
void SplitterType::press(const Widget& widget, PointerContext& context) const
{
    // Without neighbors, nothing to resize.
    if (!widget.split) {
        return;
    }

    // Size of the neighbor and position of the pointer at the press, kept for the drag.
    context.capture(widget, true);
    const Vec2 pointer = context.input().pointer;
    context.state() = {{"size", widget.split->size}, {"x", pointer.x}, {"y", pointer.y}};
}

// --------------------------------------------------------------------------
// Size of the neighbor: that of the press moved by the pointer, within its bounds; `change` on each new size, in
// px.
// --------------------------------------------------------------------------
void SplitterType::drag(const Widget& widget, PointerContext& context) const
{
    // Hidden since the press, or neighbor gone: nothing to resize.
    if (!widget.split) {
        return;
    }
    const SplitInfo& split = *widget.split;
    const Widget* neighbor = context.find(split.target);
    if (!neighbor) {
        return;
    }

    // New size, from the move of the pointer on the axis since the press.
    const nlohmann::json& at_press = context.state();
    const Vec2 pointer = context.input().pointer;
    const float delta = split.axis == Axis::X ? pointer.x - at_press["x"].get<float>() : pointer.y - at_press["y"].get<float>();
    const float size = splitter_dragged_size(split, at_press["size"].get<float>(), delta);

    // Applied and emitted only when it changes.
    if (std::abs(size - split.size) < kMinChange) {
        return;
    }
    context.resize(*neighbor, split.axis, size);
    context.emit(widget, "change", double(size / neighbor->box.k));
}

}   // namespace sle
