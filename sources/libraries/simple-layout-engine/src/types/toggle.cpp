#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/rich_text.hpp>

#include <algorithm>

namespace sle {

// --------------------------------------------------------------------------
Vec2 ToggleType::measure(const Widget& widget, const MeasureContext& context) const
{
    const Box& box = widget.box;
    const std::string text = get(widget, Property::text).to_text();
    const float box_size = kBox * box.k;
    const Vec2 text_size = text_line_size(widget, context.metrics());

    // The box, then the gap and the text when there is one.
    float width = box_size;
    if (!text.empty()) {
        width += kGap * box.k + text_size.x;
    }

    return {
        .x = width,
        .y = std::max(box_size, text_size.y),
    };
}

// --------------------------------------------------------------------------
ToggleLook ToggleType::look(const Widget& widget, const DrawContext& context) const
{
    return {
        .checked = get(widget, Property::value).truthy(),
        .text = get(widget, Property::text).to_text(),
        .color = widget.box.color,
        .align = widget.box.text_align,
        .mark = context.color(widget, get(widget, Property::box_color)),
        .frame = widget.box.k,   // 1dpx
    };
}

// --------------------------------------------------------------------------
void ToggleType::draw(const Widget& widget, DrawContext& context) const
{
    const ToggleLook appearance = look(widget, context);
    const float k = widget.box.k;
    const Rect content = content_rect(widget);
    const float rounding = kRounding * k;

    // Box at the left of the content, centered vertically, smaller if the content is.
    const float size = std::min({kBox * k, content.w, content.h});
    const Rect box{
        .x = content.x,
        .y = content.y + (content.h - size) / 2,
        .w = size,
        .h = size,
    };

    if (appearance.checked) {
        // Checked: the box filled with its color.
        context.painter().rect(box, {appearance.mark}, {}, Corners::all(rounding));
    }
    else {
        // Not checked: a frame, its stroke centered on a rectangle inset by half its thickness to stay
        // inside the box.
        const float thickness = appearance.frame;
        const float half = thickness / 2;
        const float frame_size = std::max(0.0f, size - thickness);
        const Rect frame{
            .x = box.x + half,
            .y = box.y + half,
            .w = frame_size,
            .h = frame_size,
        };
        const Stroke stroke{appearance.color.with_opacity(kFrameOpacity), thickness};
        context.painter().rect(frame, {}, stroke, Corners::all(std::max(0.0f, rounding - half)));
    }

    // Text after the box and the gap, cut with an ellipsis.
    const float text_left = size + kGap * k;
    const Rect text_rect{
        .x = content.x + text_left,
        .y = content.y,
        .w = std::max(0.0f, content.w - text_left),
        .h = content.h,
    };
    draw_text_line(context, widget, text_rect, appearance.align);
}

// --------------------------------------------------------------------------
// Pointer: `change` with the other value on a release over it.
// --------------------------------------------------------------------------
void ToggleType::release(const Widget& widget, const bool over, PointerContext& context) const
{
    if (over) {
        context.emit(widget, "change", !get(widget, Property::value).truthy());
    }
}

}   // namespace sle
