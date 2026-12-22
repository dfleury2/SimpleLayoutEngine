#include <sle/internal/image_layout.hpp>

#include <algorithm>
#include <cmath>

namespace sle {

namespace {

// Center of a rectangle, in fraction of its size.
constexpr float kCenter = 0.5f;

}   // namespace

// --------------------------------------------------------------------------
Vec2 proportional_size(const Vec2 natural, const std::optional<float> width, const std::optional<float> height)
{
    const bool empty = natural.x <= 0 || natural.y <= 0;
    if (width && !height && !empty) {
        return {
            .x = *width,
            .y = *width * natural.y / natural.x,
        };
    }
    if (height && !width && !empty) {
        return {
            .x = *height * natural.x / natural.y,
            .y = *height,
        };
    }

    return {
        .x = width.value_or(natural.x),
        .y = height.value_or(natural.y),
    };
}

// --------------------------------------------------------------------------
Vec2 fit_size(const ImageFit fit, const Vec2 natural, const Vec2 room)
{
    if (natural.x <= 0 || natural.y <= 0) {
        return {};
    }
    if (fit == ImageFit::Fill) {
        return room;
    }

    // Same factor on both axes: the smallest one shows the whole image, the largest one covers the room.
    const float horizontal = room.x / natural.x;
    const float vertical = room.y / natural.y;
    const float factor = fit == ImageFit::Contain ? std::min(horizontal, vertical) : std::max(horizontal, vertical);

    return {
        .x = natural.x * factor,
        .y = natural.y * factor,
    };
}

// --------------------------------------------------------------------------
Rect fit_rect(const ImageFit fit, const Vec2 natural, const Rect& rect)
{
    const Vec2 size = fit_size(fit, natural, {.x = rect.w, .y = rect.h});

    return {
        .x = rect.x + (rect.w - size.x) * kCenter,
        .y = rect.y + (rect.h - size.y) * kCenter,
        .w = size.x,
        .h = size.y,
    };
}

// --------------------------------------------------------------------------
Rect intersection(const Rect& first, const Rect& second)
{
    const float left = std::max(first.x, second.x);
    const float top = std::max(first.y, second.y);
    const float right = std::min(first.right(), second.right());
    const float bottom = std::min(first.bottom(), second.bottom());

    return {
        .x = left,
        .y = top,
        .w = std::max(0.0f, right - left),
        .h = std::max(0.0f, bottom - top),
    };
}

// --------------------------------------------------------------------------
Rect covered_area(const ImageFill& fill)
{
    // A repeated axis covers the whole area.
    Rect copies = fill.copy;
    if (fill.repeat_x) {
        copies.x = fill.area.x;
        copies.w = fill.area.w;
    }
    if (fill.repeat_y) {
        copies.y = fill.area.y;
        copies.h = fill.area.h;
    }

    return intersection(copies, fill.area);
}

// --------------------------------------------------------------------------
float first_copy(const float copy, const float size, const float from)
{
    return copy + std::floor((from - copy) / size) * size;
}

// --------------------------------------------------------------------------
std::vector<Vec2> clip_polygon(const std::span<const Vec2> polygon, const Rect& rect)
{
    // Part of `points` where `inside`, a signed distance to a side, is not negative (Sutherland-Hodgman).
    const auto keep = [](const std::vector<Vec2>& points, const auto& inside) {
        std::vector<Vec2> kept;
        for (std::size_t index = 0; index < points.size(); ++index) {
            const Vec2 current = points[index];
            const Vec2 next = points[(index + 1) % points.size()];
            const float distance = inside(current);
            const float next_distance = inside(next);
            if (distance >= 0) {
                kept.push_back(current);
            }

            // Side crossed between the two points.
            if ((distance > 0 && next_distance < 0) || (distance < 0 && next_distance > 0)) {
                const float fraction = distance / (distance - next_distance);
                kept.push_back({
                    .x = current.x + (next.x - current.x) * fraction,
                    .y = current.y + (next.y - current.y) * fraction,
                });
            }
        }
        return kept;
    };

    // Each side of the rectangle in turn.
    std::vector<Vec2> points(polygon.begin(), polygon.end());
    points = keep(points, [&](const Vec2 point) { return point.x - rect.x; });
    points = keep(points, [&](const Vec2 point) { return rect.right() - point.x; });
    points = keep(points, [&](const Vec2 point) { return point.y - rect.y; });
    points = keep(points, [&](const Vec2 point) { return rect.bottom() - point.y; });

    return points;
}

}   // namespace sle
