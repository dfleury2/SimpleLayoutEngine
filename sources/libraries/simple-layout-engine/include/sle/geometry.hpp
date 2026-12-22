#pragma once

#include <sle/color.hpp>

#include <string>
#include <vector>

// Geometric and rendering types shared by the engine and the outputs.
// Coordinates in output pixels: scale and `zoom` already applied.
namespace sle {

// --------------------------------------------------------------------------
struct Vec2
{
    float x = 0, y = 0;

    bool operator==(const Vec2&) const = default;
};

// --------------------------------------------------------------------------
struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;

    [[nodiscard]] float right() const { return x + w; }
    [[nodiscard]] float bottom() const { return y + h; }
    // Left and top edges included, right and bottom ones excluded.
    [[nodiscard]] bool contains(Vec2 p) const { return p.x >= x && p.x < right() && p.y >= y && p.y < bottom(); }
    bool operator==(const Rect&) const = default;
};

// --------------------------------------------------------------------------
// Path command: move, line, cubic Bézier, close.
// --------------------------------------------------------------------------
struct PathCmd
{
    enum class Kind { Move, Line, Cubic, Close };
    Kind kind = Kind::Move;
    Vec2 p;        // end point
    Vec2 c1, c2;   // control points (Cubic)
};

// --------------------------------------------------------------------------
// Fill and stroke; a transparent color means "none".
// --------------------------------------------------------------------------
struct Fill
{
    Color color{0, 0, 0, 0};
};

// --------------------------------------------------------------------------
struct Stroke
{
    Color color{0, 0, 0, 0};
    float width = 0;
    bool round_caps = false;   // caps and joins: square and mitered (like ImGui) by default
};

// --------------------------------------------------------------------------
// Corner radii: top-left, top-right, bottom-right, bottom-left.
// --------------------------------------------------------------------------
struct Corners
{
    float tl = 0, tr = 0, br = 0, bl = 0;

    static Corners all(float r) { return {r, r, r, r}; }
    bool uniform() const { return tl == tr && tr == br && br == bl; }
};

// --------------------------------------------------------------------------
// Place of an image: one copy, stretched to `copy`, repeated on each axis asked for in both directions, and seen only in
// `area`, whose corners are rounded.
// --------------------------------------------------------------------------
struct ImageFill
{
    Rect copy;
    bool repeat_x = false;
    bool repeat_y = false;
    Rect area;
    Corners corners;
    float opacity = 1;
};

// --------------------------------------------------------------------------
// Weight and style of a face of a font family (`font-weight`, `font-style`).
// --------------------------------------------------------------------------
enum class FontWeight { Regular, Bold };
enum class FontStyle { Normal, Italic };

// --------------------------------------------------------------------------
// Font of an already placed text: loaded family, face actually used (the regular face when the family does not
// have the one asked for), line size in pixels (ImGui convention: ascent − descent) and corresponding em size (CSS
// / SVG convention).
// --------------------------------------------------------------------------
struct Font
{
    std::string family;
    FontWeight weight = FontWeight::Regular;
    FontStyle style = FontStyle::Normal;
    float size = 12;            // line height in pixels
    float em_size = 12;         // em size in pixels (SVG font-size)
    float letter_spacing = 0;   // pixels added between two letters
};

}   // namespace sle
