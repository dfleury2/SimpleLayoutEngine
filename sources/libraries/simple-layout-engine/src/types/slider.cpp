#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>
#include <array>

namespace sle {

// --------------------------------------------------------------------------
double slider_fraction(const float pointer_x, const Rect& rect)
{
    if (rect.w <= 0) {
        return 0;
    }

    const double fraction = (double(pointer_x) - rect.x) / rect.w;

    return std::clamp(fraction, 0.0, 1.0);
}

// --------------------------------------------------------------------------
Vec2 SliderType::measure(const Widget& widget, const MeasureContext&) const
{
    return {
        .x = kWidth * widget.box.k,
        .y = kHeight * widget.box.k,
    };
}

// --------------------------------------------------------------------------
SliderLook SliderType::look(const Widget& widget, const DrawContext& context) const
{
    // Value shown with the decimals of `step` or of `min`; in double, since float(0.1) has 7 decimals.
    const Value& value = get(widget, Property::value);
    const double min = get(widget, Property::min).number();
    const double step = get(widget, Property::step).number();
    const int decimals = slider_decimals(min, step);
    const std::string shown = value.is_quantity() ? format_fixed(value.number(), decimals) : value.to_text();

    return {
        .shown = shown,
        .color = widget.box.color,
        .align = widget.box.text_align,
        .arrows = context.named(EngineColor::Muted),
    };
}

// --------------------------------------------------------------------------
void SliderType::draw(const Widget& widget, DrawContext& context) const
{
    const SliderLook appearance = look(widget, context);
    const float k = widget.box.k;
    const Rect content = content_rect(widget);

    // Filled triangle, its points given clockwise.
    const auto triangle = [&](const Vec2 first, const Vec2 second, const Vec2 third) {
        const std::array<PathCmd, 4> commands = {{
            {PathCmd::Kind::Move, first, {}, {}},
            {PathCmd::Kind::Line, second, {}, {}},
            {PathCmd::Kind::Line, third, {}, {}},
            {PathCmd::Kind::Close, {}, {}, {}},
        }};
        context.painter().path(commands, {appearance.arrows}, {});
    };

    // A triangle at each end, pointing outwards, centered vertically.
    const float arrow_width = kArrowWidth * k;
    const float half_height = std::min(kArrowHalfHeight * k, content.h / 2);
    const float middle = content.y + content.h / 2;
    const float left = content.x;
    const float right = content.right();
    triangle({left, middle}, {left + arrow_width, middle - half_height}, {left + arrow_width, middle + half_height});
    triangle({right, middle}, {right - arrow_width, middle + half_height}, {right - arrow_width, middle - half_height});

    // Value between the triangles and their gaps, cut with an ellipsis.
    const float side = arrow_width + kArrowGap * k;
    const Rect value_rect{
        .x = content.x + side,
        .y = content.y,
        .w = std::max(0.0f, content.w - 2 * side),
        .h = content.h,
    };
    context.text(widget.box.font, appearance.shown, value_rect, appearance.color, appearance.align, true);
}

// --------------------------------------------------------------------------
// `change` on each new value under the pointer; the last one is kept in the state.
// --------------------------------------------------------------------------
void SliderType::drag(const Widget& widget, PointerContext& context) const
{
    // Value at the fraction of the width under the pointer.
    const double min = get(widget, Property::min).number();
    const double max = get(widget, Property::max).number();
    const double step = get(widget, Property::step).number();
    const double fraction = slider_fraction(context.input().pointer.x, widget.rect);
    const double value = slider_value(min, max, step, fraction);

    // Emitted only when it changes.
    nlohmann::json& last = context.state();
    if (last.is_null() || last.get<double>() != value) {
        last = value;
        context.emit(widget, "change", value);
    }
}

// --------------------------------------------------------------------------
void SliderType::release(const Widget& widget, bool, PointerContext& context) const
{
    if (const nlohmann::json& last = context.state(); !last.is_null()) {
        context.emit(widget, "release", last.get<double>());
    }
}

}   // namespace sle
