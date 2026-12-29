#pragma once

#include <sle/internal/widget_type.hpp>

#include <sle/font_metrics.hpp>
#include <sle/geometry.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

// Text whose parts have their own appearance (language, `markup` and `text-decoration`): lines of runs on a shared
// baseline, with their frames and their decorations. Measured and drawn in the same way by all the types that have a
// `text`; the positions are in output pixels.
namespace sle {

// --------------------------------------------------------------------------
// Text of `widget` read with its tags, or nullptr when it is shown as it is.
// --------------------------------------------------------------------------
[[nodiscard]] const MarkupText* shown_markup(const Widget& widget, const std::string& property = Property::text);

// --------------------------------------------------------------------------
// The same for `source`, any text that `widget` shows: its `text`, one of its `items`…
// --------------------------------------------------------------------------
[[nodiscard]] const MarkupText* find_markup(const Widget& widget, const std::string& source);

// --------------------------------------------------------------------------
// Lines of `text-decoration`.
// --------------------------------------------------------------------------
struct TextDecoration
{
    bool underline = false;
    bool overline = false;
    bool line_through = false;

    [[nodiscard]] bool visible() const { return underline || overline || line_through; }
    bool operator==(const TextDecoration&) const = default;
};
[[nodiscard]] TextDecoration text_decoration_of(const Value& value);

// --------------------------------------------------------------------------
// Part of a text that has its own appearance: the whole text of the node, or a tag. The colors contain the opacity.
// --------------------------------------------------------------------------
struct RichElement
{
    std::size_t parent = 0;   // element that contains it, before it; itself for the node
    Font font;
    Color color;
    TextDecoration decoration;   // written by the element itself, not by those that contain it

    // Frame, indexed by Box::Side; none for the node.
    Color background = Colors::Transparent;
    std::array<float, 4> padding = {};
    FrameBorder border;
};

// --------------------------------------------------------------------------
// Characters of the same element.
// --------------------------------------------------------------------------
struct RichRun
{
    std::string text;
    std::size_t element = 0;

    bool operator==(const RichRun&) const = default;
};
using RichRuns = std::vector<RichRun>;

// --------------------------------------------------------------------------
struct RichText
{
    static constexpr std::size_t kNode = 0;   // element of the node, always there

    std::vector<RichElement> elements;
    RichRuns runs;

    // Elements that contain `element`, from the node to `element` itself.
    [[nodiscard]] std::vector<std::size_t> chain(std::size_t element) const;
};

// --------------------------------------------------------------------------
// Text of a resolved `widget`, or `source`, another text that it shows: its runs if it is read with its tags, otherwise
// a single one.
// --------------------------------------------------------------------------
[[nodiscard]] RichText rich_text(const Widget& widget);
[[nodiscard]] RichText rich_text(const Widget& widget, const std::string& source);

// --------------------------------------------------------------------------
// True if the text of `widget`, or `source`, needs a RichText: it is read with its tags, or it has a decoration.
// --------------------------------------------------------------------------
[[nodiscard]] bool is_rich_text(const Widget& widget);
[[nodiscard]] bool is_rich_text(const Widget& widget, const std::string& source);

// --------------------------------------------------------------------------
// Run placed in a line, and part of a line covered by an element, its horizontal padding included; from the left of the
// line.
// --------------------------------------------------------------------------
struct RichPiece
{
    RichRun run;
    float x = 0;
};
struct RichSpan
{
    std::size_t element = 0;
    float left = 0;
    float right = 0;
};

// --------------------------------------------------------------------------
// Line of a text: from the highest ascent to the lowest descent of its fonts, that of the node included.
// --------------------------------------------------------------------------
struct RichLine
{
    std::vector<RichPiece> pieces;
    std::vector<RichSpan> spans;   // an element comes after those that contain it
    float width = 0;
    float ascent = 0;
    float height = 0;
};

// --------------------------------------------------------------------------
// Runs of each line of a text, separated by the line feeds; a line may have none.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<RichRuns> split_rich_lines(const RichRuns& runs);

// --------------------------------------------------------------------------
// Line made of `runs`, without line feeds.
// --------------------------------------------------------------------------
[[nodiscard]] RichLine layout_rich_line(const RichText& text, const RichRuns& runs, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Lines of a text.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<RichLine> layout_rich_text(const RichText& text, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Size of a block of lines.
// --------------------------------------------------------------------------
[[nodiscard]] Vec2 rich_text_size(const std::vector<RichLine>& lines);

// --------------------------------------------------------------------------
// `line` if it fits in `max_width`, otherwise cut: the run where it is cut ends with "…", in its own appearance, and its
// frames are closed after it.
// --------------------------------------------------------------------------
[[nodiscard]] RichLine truncate_rich_line(const RichText& text, const RichLine& line, const FontMetrics& metrics, float max_width);

// --------------------------------------------------------------------------
// Frame of `span`, in a line whose baseline starts at `baseline`.
// --------------------------------------------------------------------------
[[nodiscard]] Rect rich_frame(const RichText& text, const RichSpan& span, Vec2 baseline, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Rectangle of each line of the decoration of an element, empty for those that it does not have. They cover the text of
// `span`, padding excluded.
// --------------------------------------------------------------------------
struct DecorationRects
{
    Rect underline;
    Rect overline;
    Rect line_through;
};
[[nodiscard]] DecorationRects decoration_rects(const RichText& text, const RichSpan& span, Vec2 baseline, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Draws `line` in `rect`, as wide as the node and as high as the line: cut with "…" if `ellipsis`, clipped to its width
// otherwise.
// --------------------------------------------------------------------------
void draw_rich_line(DrawContext& context, const RichText& text, const RichLine& line, const Rect& rect, Box::TextAlign align,
                    bool ellipsis);

// --------------------------------------------------------------------------
// Text of `widget`, or `source`, on a single line, in a type that is not a Label: with its tags and its decorations, or
// as it is. A line feed between two runs is a space.
// --------------------------------------------------------------------------
[[nodiscard]] RichLine single_rich_line(const RichText& text, const FontMetrics& metrics);
[[nodiscard]] Vec2 text_line_size(const Widget& widget, const FontMetrics& metrics);
[[nodiscard]] Vec2 text_line_size(const Widget& widget, const std::string& source, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Draws this line in `rect`, centered vertically and cut with "…", with the font and the color of the Box.
// --------------------------------------------------------------------------
void draw_text_line(DrawContext& context, const Widget& widget, const Rect& rect, Box::TextAlign align);
void draw_text_line(DrawContext& context, const Widget& widget, const std::string& source, const Rect& rect, Box::TextAlign align);

}   // namespace sle
