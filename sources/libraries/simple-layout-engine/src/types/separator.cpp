#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>

namespace sle {

// --------------------------------------------------------------------------
Vec2 SeparatorType::measure(const Widget& widget, const MeasureContext&) const
{
    const float k = widget.box.k;
    const float thickness = output_px(get(widget, Property::thickness), k);
    const float length = output_px(get(widget, Property::length), k);

    // Thickness across the line, length along it.
    if (get(widget, Property::orientation).text() == Keyword::vertical) {
        return {
            .x = thickness,
            .y = length,
        };
    }

    return {
        .x = length,
        .y = thickness,
    };
}

// --------------------------------------------------------------------------
SeparatorLook SeparatorType::look(const Widget& widget, const DrawContext& context) const
{
    return {.color = context.color(widget, get(widget, Property::color))};
}

// --------------------------------------------------------------------------
void SeparatorType::draw(const Widget& widget, DrawContext& context) const
{
    const SeparatorLook appearance = look(widget, context);
    context.painter().rect(widget.rect, {appearance.color}, {}, {});
}

}   // namespace sle
