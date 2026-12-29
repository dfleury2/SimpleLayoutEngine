#include <sle/internal/properties.hpp>
#include <sle/internal/rich_text.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <string_view>

namespace sle {

namespace {

// Thickness of a decoration: a part of the font size, at least one output pixel.
constexpr float kDecorationsPerFontSize = 14;
constexpr float kMinDecorationThickness = 1;

// --------------------------------------------------------------------------
// Value of a property that not all the types with a `text` have.
// --------------------------------------------------------------------------
float number_or(const Widget& widget, const std::string& name, const float fallback)
{
    return widget.widget_type().accepts(name) ? float(get(widget, name).number()) : fallback;
}

// --------------------------------------------------------------------------
// Font of the Box of `widget`, with the letter-spacing, written in em, in pixels.
// --------------------------------------------------------------------------
Font spaced_font(const Widget& widget)
{
    Font font = widget.box.font;
    font.letter_spacing = number_or(widget, Property::letter_spacing, 0) * font.size;

    return font;
}

// --------------------------------------------------------------------------
// Value of `text`, and `text-decoration`: a Combo, whose items may have tags, has neither of them.
// --------------------------------------------------------------------------
std::string node_text(const Widget& widget)
{
    return widget.widget_type().accepts(Property::text) ? get(widget, Property::text).to_text() : std::string();
}

// --------------------------------------------------------------------------
TextDecoration node_decoration(const Widget& widget)
{
    const bool has_decoration = widget.widget_type().accepts(Property::text_decoration);

    return has_decoration ? text_decoration_of(get(widget, Property::text_decoration)) : TextDecoration{};
}

}   // namespace

// --------------------------------------------------------------------------
const MarkupText* shown_markup(const Widget& widget, const std::string& property)
{
    if (widget.markups.empty() || !widget.widget_type().accepts(property)) {
        return nullptr;
    }

    return find_markup(widget, get(widget, property).to_text());
}

// --------------------------------------------------------------------------
const MarkupText* find_markup(const Widget& widget, const std::string& source)
{
    if (widget.markups.empty() || !get(widget, Property::markup).truthy()) {
        return nullptr;
    }

    const auto it = std::ranges::find(widget.markups, source, &MarkupText::source);

    return it != widget.markups.end() ? &*it : nullptr;
}

// --------------------------------------------------------------------------
TextDecoration text_decoration_of(const Value& value)
{
    TextDecoration decoration;
    for (const Value& item : value.items()) {
        if (!item.is<Symbol>() && !item.is<std::string>()) {
            continue;
        }
        const std::string& name = item.text();
        decoration.underline = decoration.underline || name == Keyword::underline;
        decoration.overline = decoration.overline || name == Keyword::overline;
        decoration.line_through = decoration.line_through || name == Keyword::line_through;
    }

    return decoration;
}

// --------------------------------------------------------------------------
std::vector<std::size_t> RichText::chain(std::size_t element) const
{
    std::vector<std::size_t> chain = {element};
    while (element != kNode) {
        element = elements[element].parent;
        chain.push_back(element);
    }
    std::ranges::reverse(chain);

    return chain;
}

// --------------------------------------------------------------------------
RichText rich_text(const Widget& widget)
{
    return rich_text(widget, node_text(widget));
}

// --------------------------------------------------------------------------
RichText rich_text(const Widget& widget, const std::string& source)
{
    // The node: its font, its color, its decoration.
    std::vector<float> opacities = {number_or(widget, Property::opacity, 1)};
    RichText text;
    text.elements.push_back({
        .parent = RichText::kNode,
        .font = spaced_font(widget),
        .color = widget.box.color.with_opacity(opacities.front()),
        .decoration = node_decoration(widget),
    });

    // Text without tags.
    const MarkupText* markup = find_markup(widget, source);
    if (!markup) {
        text.runs.push_back({
            .text = source,
            .element = RichText::kNode,
        });
        return text;
    }

    // Tags, after the node: their opacity is multiplied by that of the text around, frame included.
    const auto element_of = [](const std::optional<std::size_t> tag) { return tag ? *tag + 1 : RichText::kNode; };
    for (std::size_t index = 0; index < markup->tags.size(); ++index) {
        const Widget& tag = markup->tags[index];
        const Box& box = tag.box;
        const std::size_t parent = element_of(markup->parents[index]);
        const float opacity = opacities[parent] * number_or(tag, Property::opacity, 1);
        opacities.push_back(opacity);

        FrameBorder border{
            .widths = std::to_array(box.border),
            .colors = std::to_array(box.border_color),
            .rounding = box.rounding,
        };
        for (Color& color : border.colors) {
            color = color.with_opacity(opacity);
        }
        text.elements.push_back({
            .parent = parent,
            .font = spaced_font(tag),
            .color = box.color.with_opacity(opacity),
            .decoration = text_decoration_of(get(tag, Property::text_decoration)),
            .background = box.background.with_opacity(opacity),
            .padding = std::to_array(box.padding),
            .border = border,
        });
    }

    // Runs.
    for (const MarkupRun& run : markup->runs) {
        text.runs.push_back({
            .text = run.text,
            .element = element_of(run.tag),
        });
    }

    return text;
}

// --------------------------------------------------------------------------
bool is_rich_text(const Widget& widget)
{
    return is_rich_text(widget, node_text(widget));
}

// --------------------------------------------------------------------------
bool is_rich_text(const Widget& widget, const std::string& source)
{
    return find_markup(widget, source) || node_decoration(widget).visible();
}

// --------------------------------------------------------------------------
std::vector<RichRuns> split_rich_lines(const RichRuns& runs)
{
    std::vector<RichRuns> lines(1);
    for (const RichRun& run : runs) {
        // Part of the run on each line; the empty ones are not kept.
        std::string_view rest = run.text;
        while (true) {
            const std::size_t end = rest.find('\n');
            if (const std::string_view part = rest.substr(0, end); !part.empty()) {
                lines.back().push_back({
                    .text = std::string(part),
                    .element = run.element,
                });
            }
            if (end == std::string_view::npos) {
                break;
            }
            lines.emplace_back();
            rest.remove_prefix(end + 1);
        }
    }

    return lines;
}

// --------------------------------------------------------------------------
RichLine layout_rich_line(const RichText& text, const RichRuns& runs, const FontMetrics& metrics)
{
    // Ascent and descent of the node, even if no run has its font.
    const Font& node_font = text.elements[RichText::kNode].font;
    RichLine line;
    line.ascent = metrics.ascent(node_font);
    float descent = node_font.size - line.ascent;

    // Spans being covered, from the node to the innermost, by their index in `line.spans`.
    std::vector<std::size_t> open;
    const auto close = [&] {
        RichSpan& span = line.spans[open.back()];
        line.width += text.elements[span.element].padding[Box::Right];
        span.right = line.width;
        open.pop_back();
    };

    for (const RichRun& run : runs) {
        // Elements that end before this run.
        const std::vector<std::size_t> chain = text.chain(run.element);
        const auto contains_run = [&](const std::size_t depth) {
            return depth < chain.size() && line.spans[open[depth]].element == chain[depth];
        };
        while (!open.empty() && !contains_run(open.size() - 1)) {
            close();
        }

        // Letter-spacing between the last letter of the previous run and the first one of this run.
        if (!line.pieces.empty()) {
            line.width += text.elements[line.pieces.back().run.element].font.letter_spacing;
        }

        // Elements that start with this run.
        while (open.size() < chain.size()) {
            const std::size_t element = chain[open.size()];
            open.push_back(line.spans.size());
            line.spans.push_back({
                .element = element,
                .left = line.width,
            });
            line.width += text.elements[element].padding[Box::Left];
        }

        // The run itself.
        const Font& font = text.elements[run.element].font;
        const float ascent = metrics.ascent(font);
        line.ascent = std::max(line.ascent, ascent);
        descent = std::max(descent, font.size - ascent);
        line.pieces.push_back({
            .run = run,
            .x = line.width,
        });
        line.width += metrics.width(font, run.text);
    }

    while (!open.empty()) {
        close();
    }
    line.height = line.ascent + descent;

    return line;
}

// --------------------------------------------------------------------------
std::vector<RichLine> layout_rich_text(const RichText& text, const FontMetrics& metrics)
{
    std::vector<RichLine> lines;
    for (const RichRuns& runs : split_rich_lines(text.runs)) {
        lines.push_back(layout_rich_line(text, runs, metrics));
    }

    return lines;
}

// --------------------------------------------------------------------------
Vec2 rich_text_size(const std::vector<RichLine>& lines)
{
    Vec2 size;
    for (const RichLine& line : lines) {
        size.x = std::max(size.x, line.width);
        size.y += line.height;
    }

    return size;
}

// --------------------------------------------------------------------------
RichLine truncate_rich_line(const RichText& text, const RichLine& line, const FontMetrics& metrics, const float max_width)
{
    if (line.width <= max_width) {
        return line;
    }

    // Last run where the mark fits, with the padding that closes its frames; the first one in any case.
    for (std::size_t index = line.pieces.size(); index-- > 0;) {
        const RichPiece& piece = line.pieces[index];
        const std::vector<std::size_t> chain = text.chain(piece.run.element);
        const float closing = std::accumulate(chain.begin(), chain.end(), 0.0f, [&](const float sum, const std::size_t element) {
            return sum + text.elements[element].padding[Box::Right];
        });
        const Font& font = text.elements[piece.run.element].font;
        const float room = max_width - piece.x - closing;
        const std::string mark = metrics.ellipsize(font, "", room);
        if (index > 0 && metrics.width(font, mark) > room) {
            continue;
        }

        // Runs before it, then its beginning.
        RichRuns kept;
        for (std::size_t before = 0; before < index; ++before) {
            kept.push_back(line.pieces[before].run);
        }
        kept.push_back({
            .text = metrics.ellipsize(font, piece.run.text, room),
            .element = piece.run.element,
        });
        return layout_rich_line(text, kept, metrics);
    }

    return line;
}

// --------------------------------------------------------------------------
Rect rich_frame(const RichText& text, const RichSpan& span, const Vec2 baseline, const FontMetrics& metrics)
{
    const RichElement& element = text.elements[span.element];
    const float padding_top = element.padding[Box::Top];
    const float padding_bottom = element.padding[Box::Bottom];

    return {
        .x = baseline.x + span.left,
        .y = baseline.y - metrics.ascent(element.font) - padding_top,
        .w = span.right - span.left,
        .h = element.font.size + padding_top + padding_bottom,
    };
}

// --------------------------------------------------------------------------
DecorationRects decoration_rects(const RichText& text, const RichSpan& span, const Vec2 baseline, const FontMetrics& metrics)
{
    const RichElement& element = text.elements[span.element];
    const float left = span.left + element.padding[Box::Left];
    const float right = span.right - element.padding[Box::Right];
    const float thickness = std::max(kMinDecorationThickness, std::round(element.font.size / kDecorationsPerFontSize));

    // Line of the whole width of the text, from its top, on an output pixel.
    const auto rect = [&](const bool written, const float top) {
        if (!written) {
            return Rect{};
        }
        return Rect{
            .x = baseline.x + left,
            .y = std::round(top),
            .w = right - left,
            .h = thickness,
        };
    };

    // Under the baseline by its own thickness; at the top of the line; at half the height of the lowercase letters.
    const float middle = baseline.y - metrics.x_height(element.font) / 2;

    return {
        .underline = rect(element.decoration.underline, baseline.y + thickness),
        .overline = rect(element.decoration.overline, baseline.y - metrics.ascent(element.font)),
        .line_through = rect(element.decoration.line_through, middle - thickness / 2),
    };
}

// --------------------------------------------------------------------------
void draw_rich_line(DrawContext& context, const RichText& text, const RichLine& line, const Rect& rect, const Box::TextAlign align,
                    const bool ellipsis)
{
    // Line shown, and the start of its baseline; the height of the line does not change when it is cut.
    const FontMetrics& metrics = context.metrics();
    const RichLine shown = ellipsis ? truncate_rich_line(text, line, metrics, rect.w + kTruncateTolerance) : line;
    const Vec2 baseline{
        .x = rect.x + align_offset(align, rect.w - shown.width),
        .y = rect.y + line.ascent,
    };

    // Clipped to the width of the node only: a frame may go over the neighboring lines.
    Painter& painter = context.painter();
    if (!ellipsis) {
        float top = rect.y;
        float bottom = rect.bottom();
        for (const RichSpan& span : shown.spans) {
            const Rect frame = rich_frame(text, span, baseline, metrics);
            top = std::min(top, frame.y);
            bottom = std::max(bottom, frame.bottom());
        }
        painter.push_clip({
            .x = rect.x,
            .y = top,
            .w = rect.w,
            .h = bottom - top,
        });
    }

    // Frames, each one over those that contain it.
    for (const RichSpan& span : shown.spans) {
        const RichElement& element = text.elements[span.element];
        const Rect frame = rich_frame(text, span, baseline, metrics);
        if (element.background.visible()) {
            painter.rect(frame, {element.background}, {}, Corners::all(element.border.rounding));
        }
        stroke_border(painter, frame, element.border);
    }

    // Underlines and overlines behind the text.
    const auto draw_decoration = [&](const RichSpan& span, Rect DecorationRects::* decoration) {
        const Rect line_rect = decoration_rects(text, span, baseline, metrics).*decoration;
        const Color color = text.elements[span.element].color;
        if (line_rect.h > 0 && color.visible()) {
            painter.rect(line_rect, {color}, {}, {});
        }
    };
    for (const RichSpan& span : shown.spans) {
        draw_decoration(span, &DecorationRects::underline);
        draw_decoration(span, &DecorationRects::overline);
    }

    // Text.
    for (const RichPiece& piece : shown.pieces) {
        const RichElement& element = text.elements[piece.run.element];
        painter.text({baseline.x + piece.x, baseline.y}, element.font, element.color, piece.run.text);
    }

    // Lines through the text, over it.
    for (const RichSpan& span : shown.spans) {
        draw_decoration(span, &DecorationRects::line_through);
    }

    if (!ellipsis) {
        painter.pop_clip();
    }
}

// --------------------------------------------------------------------------
RichLine single_rich_line(const RichText& text, const FontMetrics& metrics)
{
    RichRuns runs = text.runs;
    for (RichRun& run : runs) {
        std::ranges::replace(run.text, '\n', ' ');
    }

    return layout_rich_line(text, runs, metrics);
}

// --------------------------------------------------------------------------
Vec2 text_line_size(const Widget& widget, const FontMetrics& metrics)
{
    return text_line_size(widget, node_text(widget), metrics);
}

// --------------------------------------------------------------------------
Vec2 text_line_size(const Widget& widget, const std::string& source, const FontMetrics& metrics)
{
    if (is_rich_text(widget, source)) {
        const RichLine line = single_rich_line(rich_text(widget, source), metrics);
        return {
            .x = line.width,
            .y = line.height,
        };
    }

    // Nothing to measure without a text.
    const Font& font = widget.box.font;
    const float width = source.empty() ? 0 : metrics.width(font, source);

    return {
        .x = width,
        .y = font.size,
    };
}

// --------------------------------------------------------------------------
void draw_text_line(DrawContext& context, const Widget& widget, const Rect& rect, const Box::TextAlign align)
{
    draw_text_line(context, widget, node_text(widget), rect, align);
}

// --------------------------------------------------------------------------
void draw_text_line(DrawContext& context, const Widget& widget, const std::string& source, const Rect& rect, const Box::TextAlign align)
{
    if (!is_rich_text(widget, source)) {
        context.text(widget.box.font, source, rect, widget.box.color, align, true);
        return;
    }

    // Line centered vertically; it may go over the rectangle.
    const RichText text = rich_text(widget, source);
    const RichLine line = single_rich_line(text, context.metrics());
    const Rect line_rect{
        .x = rect.x,
        .y = rect.y + (rect.h - line.height) / 2,
        .w = rect.w,
        .h = line.height,
    };
    draw_rich_line(context, text, line, line_rect, align, true);
}

}   // namespace sle
