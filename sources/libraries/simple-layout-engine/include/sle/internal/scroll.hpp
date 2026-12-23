#pragma once

#include <sle/geometry.hpp>

#include <optional>

// Scrolling of a content larger than its area: placement of the bars, position, drag. Without reading input
// (interaction.hpp), without drawing (render.cpp), and with nothing specific to text.
namespace sle {

// --------------------------------------------------------------------------
enum class Axis { X, Y };

// Thickness of the bars, in px.
constexpr float kScrollBarThickness = 12;

// --------------------------------------------------------------------------
// Scroll bar: track and thumb; empty rectangles if it is not visible.
// --------------------------------------------------------------------------
struct ScrollBar
{
    bool visible = false;
    Rect track, thumb;
};

// --------------------------------------------------------------------------
// Area split into a visible part and bars, on the right and at the bottom. The corner between two bars is
// empty.
// --------------------------------------------------------------------------
struct ScrollLayout
{
    Rect view;       // visible part of the content
    Vec2 content;    // size of the content
    Vec2 position;   // scroll, clamped to the bounds
    ScrollBar horizontal, vertical;

    [[nodiscard]] const ScrollBar& bar(Axis axis) const { return axis == Axis::X ? horizontal : vertical; }

    // Largest scroll, 0 on an axis where the whole content is visible.
    [[nodiscard]] Vec2 max_position() const;
    [[nodiscard]] Vec2 clamp(Vec2 position) const;

    // Axis of the bar under `p`, or nothing.
    [[nodiscard]] std::optional<Axis> bar_at(Vec2 p) const;

    // Thumb on the track of the visible bar of `axis`: proportional to the visible part, at least two
    // `thickness` long (or as long as the track), placed along the track from the scroll position.
    [[nodiscard]] Rect thumb(Axis axis, float thickness) const;
};

// --------------------------------------------------------------------------
// Bars needed for `content` in `area`, with the given `thickness`. A bar takes space from the content, and
// may therefore make the other one necessary; there is none in an area that is not thicker than it. The thumb
// is proportional to the visible part, at least two thicknesses long (or as long as the track). Infinite
// thickness: never a bar.
// --------------------------------------------------------------------------
ScrollLayout scroll_layout(const Rect& area, Vec2 content, float thickness, Vec2 position = {});

// --------------------------------------------------------------------------
// Scroll position and dragged bar, kept from frame to frame. The layout given to each method is that of the
// frame (scroll_layout with position()).
// --------------------------------------------------------------------------
class ScrollState
{
  public:
    [[nodiscard]] Vec2 position() const { return position_; }

    // Position not bounded yet: the next layout does it.
    void place(const Vec2 position) { position_ = position; }

    // Move, bounded by `layout`.
    void move_to(const ScrollLayout& layout, Vec2 position) { position_ = layout.clamp(position); }
    void move_by(const ScrollLayout& layout, Vec2 delta);

    // Press at `p`: on a thumb, start of the drag; elsewhere on the track, one page towards the pointer.
    // Returns true if the press is on a bar, which takes it.
    bool press(const ScrollLayout& layout, Vec2 p);
    // Pointer at `p`, button held down: the dragged thumb follows the pointer, even outside the bar.
    void drag(const ScrollLayout& layout, Vec2 p);
    void release() { dragged_.reset(); }

    // Bar whose thumb is dragged, or nothing.
    [[nodiscard]] std::optional<Axis> dragged() const { return dragged_; }

  private:
    Vec2 position_;
    std::optional<Axis> dragged_;
    float grab_ = 0;   // from the start of the thumb to the pointer, at the press
};

}   // namespace sle
