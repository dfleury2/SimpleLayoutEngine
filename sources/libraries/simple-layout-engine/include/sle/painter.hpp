#pragma once

#include <sle/geometry.hpp>
#include <sle/image.hpp>
#include <sle/layout_box.hpp>

#include <span>
#include <string_view>

namespace sle {

// --------------------------------------------------------------------------
// Drawing output: small set of primitives that each output implements.
// --------------------------------------------------------------------------
class Painter
{
  public:
    virtual ~Painter() = default;
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    virtual void rect(const Rect& rect, const Fill& fill, const Stroke& line, const Corners& corners) = 0;
    virtual void circle(Vec2 center, float radius, const Fill& fill, const Stroke& line) = 0;
    virtual void path(std::span<const PathCmd> commands, const Fill& fill, const Stroke& line) = 0;
    virtual void text(Vec2 baseline, const Font& font, Color color, std::string_view text) = 0;
    virtual void image(const ImageFile& image, const ImageFill& fill) = 0;
    virtual void push_clip(const Rect& rect) = 0;
    virtual void pop_clip() = 0;
    virtual void begin_node(const LayoutBox&) {}
    virtual void end_node() {}
};

}   // namespace sle
