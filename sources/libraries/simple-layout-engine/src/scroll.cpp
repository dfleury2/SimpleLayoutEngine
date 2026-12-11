#include <sle/internal/scroll.hpp>

#include <algorithm>

namespace sle {

namespace {

// --------------------------------------------------------------------------
// Component of a point, start and length of a rectangle on an axis.
// --------------------------------------------------------------------------
float& along(Vec2& point, const Axis axis)
{
    return axis == Axis::X ? point.x : point.y;
}

// --------------------------------------------------------------------------
float along(const Vec2& point, const Axis axis)
{
    return axis == Axis::X ? point.x : point.y;
}

// --------------------------------------------------------------------------
float start(const Rect& rect, const Axis axis)
{
    return axis == Axis::X ? rect.x : rect.y;
}

// --------------------------------------------------------------------------
float length(const Rect& rect, const Axis axis)
{
    return axis == Axis::X ? rect.w : rect.h;
}

}   // namespace

// --------------------------------------------------------------------------
Vec2 ScrollLayout::max_position() const
{
    return {
        .x = std::max(0.0f, content.x - view.w),
        .y = std::max(0.0f, content.y - view.h),
    };
}

// --------------------------------------------------------------------------
Vec2 ScrollLayout::clamp(const Vec2 position) const
{
    const Vec2 max = max_position();

    return {
        .x = std::clamp(position.x, 0.0f, max.x),
        .y = std::clamp(position.y, 0.0f, max.y),
    };
}

// --------------------------------------------------------------------------
std::optional<Axis> ScrollLayout::bar_at(const Vec2 point) const
{
    for (const Axis axis : {Axis::X, Axis::Y}) {
        if (bar(axis).visible && bar(axis).track.contains(point)) {
            return axis;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
Rect ScrollLayout::thumb(const Axis axis, const float thickness) const
{
    Rect thumb_rect = bar(axis).track;
    const float track = length(thumb_rect, axis);

    // Length: that of the track in proportion of the visible part, at least two thicknesses, at most the track.
    // The content is longer than the visible part when the bar is visible, hence positive.
    const float proportional = track * length(view, axis) / along(content, axis);
    const float size = std::min(track, std::max(2 * thickness, proportional));

    // Offset along the track: the free room of the track in proportion of the scroll.
    const float offset = (track - size) * along(position, axis) / along(max_position(), axis);

    if (axis == Axis::X) {
        thumb_rect.x += offset;
        thumb_rect.w = size;
    }
    else {
        thumb_rect.y += offset;
        thumb_rect.h = size;
    }

    return thumb_rect;
}

// --------------------------------------------------------------------------
ScrollLayout scroll_layout(const Rect& area, const Vec2 content, const float thickness, const Vec2 position)
{
    // Bars needed: a bar takes room from the content, and may make the other one necessary. A vertical bar
    // added last does not change the horizontal one, already necessary without it.
    const bool room_for_horizontal = area.h > thickness;
    const bool room_for_vertical = area.w > thickness;
    bool vertical = room_for_vertical && content.y > area.h;
    const float width_left = vertical ? area.w - thickness : area.w;
    const bool horizontal = room_for_horizontal && content.x > width_left;
    if (horizontal && !vertical) {
        vertical = room_for_vertical && content.y > area.h - thickness;
    }

    // Visible part: the area without the bars.
    const float vertical_bar = vertical ? thickness : 0;
    const float horizontal_bar = horizontal ? thickness : 0;
    ScrollLayout layout;
    layout.view = {
        .x = area.x,
        .y = area.y,
        .w = std::max(0.0f, area.w - vertical_bar),
        .h = std::max(0.0f, area.h - horizontal_bar),
    };
    layout.content = content;
    layout.position = layout.clamp(position);

    // Bars along the bottom and the right of the visible part, with their thumbs.
    if (horizontal) {
        layout.horizontal.visible = true;
        layout.horizontal.track = {
            .x = layout.view.x,
            .y = layout.view.bottom(),
            .w = layout.view.w,
            .h = thickness,
        };
        layout.horizontal.thumb = layout.thumb(Axis::X, thickness);
    }
    if (vertical) {
        layout.vertical.visible = true;
        layout.vertical.track = {
            .x = layout.view.right(),
            .y = layout.view.y,
            .w = thickness,
            .h = layout.view.h,
        };
        layout.vertical.thumb = layout.thumb(Axis::Y, thickness);
    }

    return layout;
}

// --------------------------------------------------------------------------
void ScrollState::move_by(const ScrollLayout& layout, const Vec2 delta)
{
    // From the position clamped first: the content may have shrunk.
    const Vec2 from = layout.clamp(position_);
    move_to(layout, {
                        .x = from.x + delta.x,
                        .y = from.y + delta.y,
                    });
}

// --------------------------------------------------------------------------
bool ScrollState::press(const ScrollLayout& layout, const Vec2 point)
{
    // Outside the bars: not taken.
    const auto axis = layout.bar_at(point);
    if (!axis) {
        return false;
    }

    // On the thumb: start of the drag, from where it was grabbed.
    const Rect& thumb = layout.bar(*axis).thumb;
    const float grab = along(point, *axis) - start(thumb, *axis);
    if (grab >= 0 && grab < length(thumb, *axis)) {
        dragged_ = axis;
        grab_ = grab;
        return true;
    }

    // Elsewhere on the track: one page towards the pointer.
    const float page_length = length(layout.view, *axis);
    Vec2 page;
    along(page, *axis) = grab < 0 ? -page_length : page_length;
    move_by(layout, page);

    return true;
}

// --------------------------------------------------------------------------
void ScrollState::drag(const ScrollLayout& layout, const Vec2 point)
{
    if (!dragged_) {
        return;
    }

    // The content now fits in the area: no more bar to drag.
    const Axis axis = *dragged_;
    const ScrollBar& bar = layout.bar(axis);
    if (!bar.visible) {
        release();
        return;
    }

    // Thumb as long as the track: it cannot move.
    const float travel = length(bar.track, axis) - length(bar.thumb, axis);
    if (travel <= 0) {
        return;
    }

    // Position in proportion of the way of the thumb on the track, where the pointer holds it.
    const float thumb_start = along(point, axis) - grab_ - start(bar.track, axis);
    Vec2 position = position_;
    along(position, axis) = thumb_start / travel * along(layout.max_position(), axis);
    move_to(layout, position);
}

}   // namespace sle
