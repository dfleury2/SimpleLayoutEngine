#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/rich_text.hpp>

#include <algorithm>

namespace sle {

// --------------------------------------------------------------------------
float ButtonLook::content_width(const float text_width) const
{
    const bool has_icon = icon_size > 0;
    const bool has_text = !text.empty();

    float width = icon_size;
    if (has_text) {
        width += text_width;
    }
    if (has_icon && has_text) {
        width += gap;
    }

    return width;
}

// --------------------------------------------------------------------------
float ButtonLook::content_left(const Rect& rect, const Box& box, const bool border_takes_space, const float width) const
{
    // Room taken by the border on each side: none when the border is drawn over the padding.
    const float left_border = border_takes_space ? box.border[Box::Left] : 0;
    const float right_border = border_takes_space ? box.border[Box::Right] : 0;

    // Against the left padding, against the right padding, or centered in the whole button.
    switch (align) {
        case Box::TextAlign::Left:
            return rect.x + left_border + box.padding[Box::Left];
        case Box::TextAlign::Right:
            return rect.right() - right_border - box.padding[Box::Right] - width;
        case Box::TextAlign::Center:
            break;
    }

    return rect.x + (rect.w - width) / 2;
}

// --------------------------------------------------------------------------
Vec2 ButtonType::measure(const Widget& widget, const MeasureContext& context) const
{
    // A button with children measures nothing itself: its children are its content.
    if (!widget.children.empty()) {
        return {};
    }

    const ButtonLook appearance = look(widget);
    const Vec2 text_size = text_line_size(widget, context.metrics());

    // Height of the tallest of the icon and the text line.
    const float text_height = appearance.text.empty() ? 0 : text_size.y;
    const float height = std::max(appearance.icon_size, text_height);

    return {
        .x = appearance.content_width(text_size.x),
        .y = height,
    };
}

// --------------------------------------------------------------------------
ButtonLook ButtonType::look(const Widget& widget) const
{
    const Box& box = widget.box;
    ButtonLook appearance{
        .text = get(widget, Property::text).to_text(),
        .icon = get(widget, Property::icon).text(),
        .gap = box.gap,
        .color = box.color,
    };

    // Size of the icon, in output pixels; no room for it without an icon.
    if (!appearance.icon.empty()) {
        appearance.icon_size = output_px(get(widget, Property::icon_size), box.k);
    }

    // Alignment: `text-align` when written on the button itself, otherwise `content-align`,
    // centered unless it is `left`.
    if (widget.props.contains(Property::text_align)) {
        appearance.align = box.text_align;
    }
    else if (get(widget, Property::content_align).text() == Keyword::left) {
        appearance.align = Box::TextAlign::Left;
    }
    else {
        appearance.align = Box::TextAlign::Center;
    }

    return appearance;
}

// --------------------------------------------------------------------------
void ButtonType::draw(const Widget& widget, DrawContext& context) const
{
    // A button with children draws nothing itself: its children are its content.
    if (!widget.children.empty()) {
        return;
    }

    const ButtonLook appearance = look(widget);
    const Box& box = widget.box;
    const Rect& rect = widget.rect;

    // Horizontal start of the content, from its alignment.
    const float text_width = text_line_size(widget, context.metrics()).x;
    const float width = appearance.content_width(text_width);
    float x = appearance.content_left(rect, box, context.options().border_takes_space, width);

    // Icon, centered vertically, followed by the gap when a text comes after it.
    if (appearance.icon_size > 0) {
        const Rect icon_rect{
            .x = x,
            .y = rect.y + (rect.h - appearance.icon_size) / 2,
            .w = appearance.icon_size,
            .h = appearance.icon_size,
        };
        context.icon(appearance.icon, icon_rect, appearance.color, kIconStroke);

        x += appearance.icon_size;
        if (!appearance.text.empty()) {
            x += appearance.gap;
        }
    }

    // Text, its line centered vertically, whole even if the button is narrower.
    if (!appearance.text.empty()) {
        const Rect text_rect{
            .x = x,
            .y = rect.y,
            .w = text_width,
            .h = rect.h,
        };
        draw_text_line(context, widget, text_rect, Box::TextAlign::Left);
    }
}

}   // namespace sle
