#pragma once

#include <sle/geometry.hpp>

#include <optional>
#include <span>
#include <vector>

// Size and place of an image in a rectangle: node Image and background images.
namespace sle {

// --------------------------------------------------------------------------
// `contain`: whole image; `cover`: whole rectangle, the image being cut; `fill`: stretched to the rectangle.
// --------------------------------------------------------------------------
enum class ImageFit { Contain, Cover, Fill };

// --------------------------------------------------------------------------
// Size of an image of size `natural` for the sizes that are given: the natural one without any, the proportions of the
// image for the one that is missing.
// --------------------------------------------------------------------------
[[nodiscard]] Vec2 proportional_size(Vec2 natural, std::optional<float> width, std::optional<float> height);

// --------------------------------------------------------------------------
// Size of an image of size `natural` fitted in a rectangle of size `room`; zero for an image without pixels.
// --------------------------------------------------------------------------
[[nodiscard]] Vec2 fit_size(ImageFit fit, Vec2 natural, Vec2 room);

// --------------------------------------------------------------------------
// Image of size `natural` fitted in `rect`, centered in it; larger than it with `cover`.
// --------------------------------------------------------------------------
[[nodiscard]] Rect fit_rect(ImageFit fit, Vec2 natural, const Rect& rect);

// --------------------------------------------------------------------------
// Part common to two rectangles; without width or height if there is none.
// --------------------------------------------------------------------------
[[nodiscard]] Rect intersection(const Rect& first, const Rect& second);

// --------------------------------------------------------------------------
// Part of the visible area of `fill` that its copies cover: the area itself on a repeated axis.
// --------------------------------------------------------------------------
[[nodiscard]] Rect covered_area(const ImageFill& fill);

// --------------------------------------------------------------------------
// Start of the first repeated copy that reaches `from`: copies of size `size`, one of them starting at `copy`.
// --------------------------------------------------------------------------
[[nodiscard]] float first_copy(float copy, float size, float from);

// --------------------------------------------------------------------------
// Part of a convex polygon in `rect`, in the order of its points; empty if there is none.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<Vec2> clip_polygon(std::span<const Vec2> polygon, const Rect& rect);

}   // namespace sle
