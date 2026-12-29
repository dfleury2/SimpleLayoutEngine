#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/text_edit.hpp>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace sle {

// --------------------------------------------------------------------------
LineSelection line_selection(const FontMetrics& metrics, const Font& font, const std::string_view line, const std::size_t line_begin,
                             const std::size_t first, const std::size_t last)
{
    // No selection, or one that does not meet the line.
    const std::size_t line_end = line_begin + line.size();
    if (first == last || first > line_end || last <= line_begin) {
        return {};
    }

    // Edges of the selected part, measured from the start of the line.
    const std::size_t selected_begin = std::max(first, line_begin) - line_begin;
    const std::size_t selected_end = std::min(last, line_end) - line_begin;
    const float left = metrics.width(font, line.substr(0, selected_begin));
    float right = metrics.width(font, line.substr(0, selected_end));

    // Selected line feed: a small width after the end of the line.
    if (last > line_end) {
        right += std::ceil(font.size * TextEditType::kLineFeedWidth);
    }

    return {
        .left = left,
        .right = right,
    };
}

// --------------------------------------------------------------------------
Vec2 TextEditType::measure(const Widget& widget, const MeasureContext&) const
{
    return {
        .x = kWidth * widget.box.k,
        .y = kHeight * widget.box.k,
    };
}

// --------------------------------------------------------------------------
TextEditLook TextEditType::look(const Widget& widget, const DrawContext& context) const
{
    // With the focus, the text being edited; otherwise the value.
    const bool focused = context.interactive() && widget.path == context.interaction().focused();
    const std::string text = focused ? context.interaction().editor().text() : edit_value(widget);

    // Frame of the accent color with the focus, unless the :focus block applied writes the border.
    const bool writes_border = widget.focused && std::ranges::any_of(widget.states, [](const StateProp& property) {
                                   return property.state == ast::State::Focus && property.name.starts_with(Property::border);
                               });

    // Hint in place of an empty text, cleaned as a value.
    const std::string placeholder = text.empty() ? clean_text(get(widget, Property::placeholder).to_text(), is_multiline(widget)) : "";

    return {
        .text = text,
        .placeholder = placeholder,
        .focused = focused,
        .accent_frame = focused && !writes_border,
        .multiline = get(widget, Property::multiline).truthy(),
        .color = widget.box.color,
        .placeholder_color = context.named(EngineColor::Muted),
        .accent = context.named(EngineColor::Primary),
    };
}

// --------------------------------------------------------------------------
void TextEditType::draw_placeholder(const Widget& widget, const TextEditLook& appearance, const EditLayout& layout, DrawContext& context)
{
    const Font& font = widget.box.font;
    const FontMetrics& metrics = context.metrics();
    const Vec2 origin = layout.origin();
    float baseline = origin.y + metrics.ascent(font);

    for (const EditLine& line : edit_lines(appearance.placeholder)) {
        const std::string shown = metrics.truncate(font, line.in(appearance.placeholder), layout.text.w);
        const Vec2 position{
            .x = origin.x + layout.lines.x(metrics.width(font, shown)),
            .y = baseline,
        };
        context.painter().text(position, font, appearance.placeholder_color, shown);
        baseline += metrics.line_height(font);
    }
}

// --------------------------------------------------------------------------
void TextEditType::draw(const Widget& widget, DrawContext& context) const
{
    const TextEditLook appearance = look(widget, context);
    const Font& font = widget.box.font;
    const FontMetrics& metrics = context.metrics();
    Painter& painter = context.painter();

    // Background, then its images.
    context.background(widget, widget.box.background);
    context.background_images(widget);

    // Border, of the accent color with the focus.
    if (appearance.accent_frame) {
        context.border(widget, appearance.accent);
    }
    else {
        context.border(widget);
    }

    // Placement of the lines: that of the interaction, with its scroll, on an interactive output.
    const EditLayout layout = context.interactive() ? context.interaction().edit_layout(metrics, widget) :
                                                      edit_layout(metrics, widget, appearance.text, {}, false);
    const Vec2 origin = layout.origin();
    const float line_height = metrics.line_height(font);

    // Nothing more to draw: no text, no placeholder and no caret.
    if (appearance.text.empty() && appearance.placeholder.empty() && !appearance.focused) {
        return;
    }

    // Lines clipped to the visible part, or to the rectangle on a single line.
    const Rect clip = appearance.multiline ? layout.scroll.view : widget.rect;
    painter.push_clip(clip);

    // Hint of an empty field, with or without the focus.
    if (!appearance.placeholder.empty()) {
        draw_placeholder(widget, appearance, layout, context);
    }

    // Lines shown whole while edited or scrolled, otherwise cut with an ellipsis.
    const bool whole_lines = appearance.focused || (context.interactive() && appearance.multiline);
    const Color selection_color = appearance.accent.with_opacity(kSelectionOpacity);
    const auto lines = edit_lines(appearance.text);
    for (std::size_t index = 0; index < lines.size(); ++index) {
        // Lines outside the visible part are skipped.
        const auto [begin, end] = lines[index];
        const float top = origin.y + float(index) * line_height;
        if (top + line_height <= clip.y || top >= clip.bottom()) {
            continue;
        }

        // Text of the line, aligned in the text area.
        const std::string_view line = std::string_view(appearance.text).substr(begin, end - begin);
        const std::string shown = whole_lines ? std::string(line) : metrics.truncate(font, line, layout.text.w);
        const float x = origin.x + layout.lines.x(metrics.width(font, shown));

        // Selection under the text, with the focus.
        if (appearance.focused) {
            const auto [first, last] = context.interaction().editor().selection();
            const LineSelection selection = line_selection(metrics, font, line, begin, first, last);
            if (!selection.empty()) {
                const Rect selection_rect{
                    .x = x + selection.left,
                    .y = top,
                    .w = selection.right - selection.left,
                    .h = line_height,
                };
                painter.rect(selection_rect, {selection_color}, {}, {});
            }
        }

        // Text over its selection, drawn from its baseline.
        if (!shown.empty()) {
            const Vec2 baseline{
                .x = x,
                .y = top + metrics.ascent(font),
            };
            painter.text(baseline, font, appearance.color, shown);
        }
    }

    // Caret, when it blinks on.
    if (appearance.focused && context.interaction().caret_visible()) {
        const std::size_t caret_index = context.interaction().editor().caret();
        const Vec2 caret = caret_point(metrics, font, appearance.text, caret_index, layout.lines);
        const Rect caret_rect{
            .x = origin.x + caret.x,
            .y = origin.y + caret.y,
            .w = caret_width(widget),
            .h = line_height,
        };
        painter.rect(caret_rect, {appearance.color}, {}, {});
    }

    painter.pop_clip();
    context.scroll_bars(widget, layout.scroll);
}

}   // namespace sle
