#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>

namespace sle {

// --------------------------------------------------------------------------
Vec2 IconType::measure(const Widget& widget, const MeasureContext&) const
{
    const float size = output_px(get(widget, Property::size), widget.box.k);

    return {
        .x = size,
        .y = size,
    };
}

// --------------------------------------------------------------------------
IconLook IconType::look(const Widget& widget) const
{
    const float opacity = float(get(widget, Property::opacity).number());

    return {
        .icon = get(widget, Property::icon).text(),
        .color = widget.box.color.with_opacity(opacity),
        .stroke = float(get(widget, Property::stroke).number()),
    };
}

// --------------------------------------------------------------------------
void IconType::draw(const Widget& widget, DrawContext& context) const
{
    const IconLook appearance = look(widget);
    const Rect& rect = widget.rect;

    // The icon in the largest square centered in the rectangle.
    const float size = std::min(rect.w, rect.h);
    context.icon(appearance.icon, centered_square(rect, size), appearance.color, appearance.stroke);
}

}   // namespace sle
