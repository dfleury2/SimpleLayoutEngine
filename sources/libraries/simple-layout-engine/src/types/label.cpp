#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/rich_text.hpp>

#include <algorithm>
#include <string_view>
#include <vector>

namespace sle {

// --------------------------------------------------------------------------
std::vector<std::string_view> text_lines(const std::string_view text)
{
    std::vector<std::string_view> lines;
    for (std::size_t start = 0;;) {
        // Last line: the rest of the text, empty after a final line feed.
        const std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            lines.push_back(text.substr(start));
            return lines;
        }

        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
}

// --------------------------------------------------------------------------
Vec2 LabelType::measure(const Widget& widget, const MeasureContext& context) const
{
    // Text with tags or decorations.
    if (is_rich_text(widget)) {
        return rich_text_size(layout_rich_text(rich_text(widget), context.metrics()));
    }

    const LabelLook appearance = look(widget);
    const std::vector<std::string_view> lines = text_lines(appearance.text);

    // Width of the widest line, height of all the lines.
    float width = 0;
    for (const std::string_view line : lines) {
        width = std::max(width, context.metrics().width(appearance.font, line));
    }

    return {
        .x = width,
        .y = appearance.font.size * float(lines.size()),
    };
}

// --------------------------------------------------------------------------
LabelLook LabelType::look(const Widget& widget) const
{
    // Letter-spacing written in em, converted to pixels in the font of the label.
    Font font = widget.box.font;
    if (const Value& spacing = get(widget, Property::letter_spacing); spacing.is_quantity()) {
        font.letter_spacing = float(spacing.number()) * font.size;
    }

    const float opacity = float(get(widget, Property::opacity).number());

    return {
        .text = get(widget, Property::text).to_text(),
        .font = std::move(font),
        .color = widget.box.color.with_opacity(opacity),
        .align = widget.box.text_align,
        .ellipsis = get(widget, Property::overflow).text() == Keyword::ellipsis,
    };
}

// --------------------------------------------------------------------------
void LabelType::draw(const Widget& widget, DrawContext& context) const
{
    const LabelLook appearance = look(widget);
    const Rect& rect = widget.rect;

    // Text with tags or decorations: same block, its lines having each their own height.
    if (is_rich_text(widget)) {
        const RichText text = rich_text(widget);
        const std::vector<RichLine> rich_lines = layout_rich_text(text, context.metrics());
        float line_top = rect.y + (rect.h - rich_text_size(rich_lines).y) / 2;
        for (const RichLine& line : rich_lines) {
            const Rect line_rect{
                .x = rect.x,
                .y = line_top,
                .w = rect.w,
                .h = line.height,
            };
            draw_rich_line(context, text, line, line_rect, appearance.align, appearance.ellipsis);
            line_top += line.height;
        }
        return;
    }

    const float line_height = appearance.font.size;

    // Block of the lines centered vertically.
    const std::vector<std::string_view> lines = text_lines(appearance.text);
    const float block_height = line_height * float(lines.size());
    float top = rect.y + (rect.h - block_height) / 2;

    // Each line aligned and cut on its own.
    for (const std::string_view line : lines) {
        const Rect line_rect{
            .x = rect.x,
            .y = top,
            .w = rect.w,
            .h = line_height,
        };
        context.text(appearance.font, std::string(line), line_rect, appearance.color, appearance.align, appearance.ellipsis);
        top += line_height;
    }
}

}   // namespace sle
