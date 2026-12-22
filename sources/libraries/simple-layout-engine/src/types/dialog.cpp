#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>
#include <array>

namespace sle {

// --------------------------------------------------------------------------
void DialogType::draw_cross(DrawContext& context, const Rect& rect, const Color color, const float k)
{
    // Icon `close` of the host, when it registered one.
    if (context.has_icon("close")) {
        context.icon("close", rect, color, kCrossStroke);
        return;
    }

    // Otherwise two diagonals, with a margin around them; at least one output pixel thick.
    const float margin = rect.w * kCrossMargin;
    const Stroke stroke{color, std::max(1.0f, kCrossLineWidth * k)};
    const auto diagonal = [&](const Vec2 from, const Vec2 to) {
        const std::array<PathCmd, 2> commands = {{
            {PathCmd::Kind::Move, from, {}, {}},
            {PathCmd::Kind::Line, to, {}, {}},
        }};
        context.painter().path(commands, {}, stroke);
    };
    diagonal({rect.x + margin, rect.y + margin}, {rect.right() - margin, rect.bottom() - margin});
    diagonal({rect.right() - margin, rect.y + margin}, {rect.x + margin, rect.bottom() - margin});
}

// --------------------------------------------------------------------------
float DialogType::title_height(const Widget& dialog)
{
    const Box& box = dialog.box;
    const float title_with_margins = box.font.size + 2 * kTitleMargin * box.k;

    return std::max(kTitleHeight * box.k, title_with_margins);
}

// --------------------------------------------------------------------------
Vec2 DialogType::measure(const Widget& widget, const MeasureContext& context) const
{
    const Box& box = widget.box;

    // Room around the content: the padding, and the border when it takes space.
    float sides = box.padding[Box::Right] + box.padding[Box::Left];
    if (context.options().border_takes_space) {
        sides += box.border[Box::Right] + box.border[Box::Left];
    }

    // The title bar holds the title, its indent on both sides and the cross, if the Dialog closes;
    // the content is measured inside the room around it.
    const float title = context.metrics().width(box.font, get(widget, Property::title).to_text());
    const float cross = has_handler(widget, "close") ? title_height(widget) : 0;
    const float title_bar = title + 2 * kTitleIndent * box.k + cross;

    return {
        .x = title_bar - sides,
        .y = 0,
    };
}

// --------------------------------------------------------------------------
DialogLook DialogType::look(const Widget& widget, const DrawContext& context) const
{
    return {
        .title = get(widget, Property::title).to_text(),
        .background = widget.box.background,
        .title_background = context.color(widget, get(widget, Property::title_background)),
        .color = widget.box.color,
        .cross = context.named(EngineColor::Muted),
        .line = context.named(EngineColor::Border),
        .line_width = widget.box.border[Box::Top],
    };
}

// --------------------------------------------------------------------------
void DialogType::draw(const Widget& widget, DrawContext& context) const
{
    // Not placed yet: nothing to draw.
    if (!widget.dialog) {
        return;
    }

    const DialogLook appearance = look(widget, context);
    const float k = widget.box.k;
    const DialogInfo& placement = *widget.dialog;
    const Rect& title_bar = placement.title;
    const Rect& close = placement.close;
    Painter& painter = context.painter();

    // Background of the Dialog and its images, then the background of the title bar: that of the whole Dialog, clipped to
    // the bar.
    context.background(widget, appearance.background);
    context.background_images(widget);
    painter.push_clip(title_bar);
    context.background(widget, appearance.title_background);
    painter.pop_clip();

    // Title after its indent, cut with an ellipsis before the cross.
    const float indent = kTitleIndent * k;
    const Rect title_rect{
        .x = title_bar.x + indent,
        .y = title_bar.y,
        .w = std::max(0.0f, title_bar.w - 2 * indent - close.w),
        .h = title_bar.h,
    };
    context.text(widget.box.font, appearance.title, title_rect, appearance.color, Box::TextAlign::Left, true);

    // Cross, centered in its square, when the Dialog closes.
    if (close.w > 0) {
        draw_cross(context, centered_square(close, kCloseIcon * k), appearance.cross, k);
    }

    // Line under the title bar, then the border of the Dialog.
    const Rect line{
        .x = title_bar.x,
        .y = title_bar.bottom() - appearance.line_width,
        .w = title_bar.w,
        .h = appearance.line_width,
    };
    painter.rect(line, {appearance.line}, {}, {});
    context.border(widget);
}

}   // namespace sle
