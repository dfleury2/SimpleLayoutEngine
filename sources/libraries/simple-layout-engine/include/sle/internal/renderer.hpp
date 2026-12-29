#pragma once

#include <sle/font_metrics.hpp>
#include <sle/internal/assets.hpp>
#include <sle/internal/context_menu.hpp>
#include <sle/internal/runtime_log.hpp>
#include <sle/internal/widget.hpp>
#include <sle/internal/widget_type.hpp>
#include <sle/painter.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Rendering stage: Renderer, layout then drawing of a widget tree (render.cpp).
namespace sle {

class Interaction;   // interaction.hpp

// --------------------------------------------------------------------------
// Layout then drawing of a built tree. `interaction`: state of an interactive output
// (null for a static output): hovered Splitter, focused TextEdit with its editing state (text, selection,
// caret), open list of a Combo, tooltip shown. `tooltip`: appearance of the tooltip (build_tooltip_style), the
// fallbacks of the type Tooltip if null.
// --------------------------------------------------------------------------
struct FrameContext
{
    const Assets& assets;
    const DrawOptions& options;
    RuntimeLog& log;
    const Interaction* interaction = nullptr;
    const Widget* tooltip = nullptr;
};

// --------------------------------------------------------------------------
// Layout only: resolved properties (Widget::box) and rectangles (Widget::rect), children of a Scroll moved
// according to the scroll of `interaction` (at the start, without bars, for a static output), sizes chosen by
// the Splitter nodes.
// --------------------------------------------------------------------------
void layout_tree(Widget& root, const Rect& area, const FrameContext& frame);

// --------------------------------------------------------------------------
// Drawing of a laid out tree, rectangles added to `boxes` in traversal order. Open Dialog nodes are drawn above
// the tree, then the open Overlay nodes, each one with its Dialog nodes, then the open list of a Combo, then the
// open context menu, then the tooltip.
// --------------------------------------------------------------------------
void draw_tree(Widget& root, const FrameContext& frame, Painter& painter, std::vector<LayoutBox>& boxes);

// --------------------------------------------------------------------------
void layout_and_draw(Widget& root, const Rect& area, const FrameContext& frame, Painter& painter, std::vector<LayoutBox>& boxes);

// --------------------------------------------------------------------------
// Painter that passes everything to `target`, with the opacity of the colors multiplied by `opacity`: a node
// disabled without a :disabled block is drawn that way, primitive by primitive (like DisabledAlpha of ImGui).
// --------------------------------------------------------------------------
class OpacityPainter final : public Painter
{
  public:
    explicit OpacityPainter(Painter& target) : target_(target) {}

    float opacity = 1;

    void rect(const Rect& rect, const Fill& fill, const Stroke& line, const Corners& corners) override
    {
        target_.rect(rect, apply(fill), apply(line), corners);
    }
    void circle(Vec2 center, float radius, const Fill& fill, const Stroke& line) override
    {
        target_.circle(center, radius, apply(fill), apply(line));
    }
    void path(std::span<const PathCmd> commands, const Fill& fill, const Stroke& line) override
    {
        target_.path(commands, apply(fill), apply(line));
    }
    void text(Vec2 baseline, const Font& font, Color color, std::string_view text) override
    {
        target_.text(baseline, font, apply(color), text);
    }
    void image(const ImageFile& image, const ImageFill& fill) override
    {
        ImageFill dimmed = fill;
        dimmed.opacity *= opacity;
        target_.image(image, dimmed);
    }
    void push_clip(const Rect& rect) override { target_.push_clip(rect); }
    void pop_clip() override { target_.pop_clip(); }
    void begin_node(const LayoutBox& box) override { target_.begin_node(box); }
    void end_node() override { target_.end_node(); }

  private:
    [[nodiscard]] Color apply(Color color) const
    {
        color.a = static_cast<std::uint8_t>(std::lround(float(color.a) * opacity));
        return color;
    }
    [[nodiscard]] Fill apply(Fill fill) const
    {
        fill.color = apply(fill.color);
        return fill;
    }
    [[nodiscard]] Stroke apply(Stroke stroke) const
    {
        stroke.color = apply(stroke.color);
        return stroke;
    }

    Painter& target_;
};

// --------------------------------------------------------------------------
// Opacity of a node disabled without a :disabled block, and of its content.
// --------------------------------------------------------------------------
inline constexpr float kDisabledOpacity = 0.5f;

// --------------------------------------------------------------------------
// True if `widget` is drawn at kDisabledOpacity: it is disabled, and the outermost disabled node that contains it
// (it included) has no :disabled block.
// --------------------------------------------------------------------------
[[nodiscard]] bool drawn_dimmed(const Widget& widget);

// --------------------------------------------------------------------------
// True if `widget` takes the computed value of `name` from its parent: its type does not accept the property,
// or the value read by get() is that of the parent. Otherwise the value is computed on the node.
// --------------------------------------------------------------------------
[[nodiscard]] bool inherits_from_parent(const Widget& widget, const std::string& name);

// --------------------------------------------------------------------------
// Child of a row or column container on the main axis of the CSS flex algorithm (without wrapping): hypothetical
// size `base`, bounds, size `target` once resolved, flex factors, margins on both axes.
// --------------------------------------------------------------------------
struct FlexItem
{
    Widget& widget;
    float base = 0;
    float min = 0;
    float max = std::numeric_limits<float>::infinity();
    float target = 0;
    float grow = 0;
    float shrink = 0;
    float margin_start = 0;
    float margin_end = 0;
    float margin_cross_start = 0;
    float margin_cross_end = 0;
    bool frozen = false;

    [[nodiscard]] float margins() const { return margin_start + margin_end; }
};

// --------------------------------------------------------------------------
// Resolution of flexible lengths (CSS flex): the items grow in `available` (the space of the main axis, gaps
// deducted) or shrink, within their bounds, the bounded items being frozen round after round. `target` of each
// item must hold its hypothetical size, bounded, on entry.
// --------------------------------------------------------------------------
void resolve_flexible_lengths(std::span<FlexItem> items, float available);

// --------------------------------------------------------------------------
// Remaining space of a row or a column given by `justify`: before the first item, and between two items.
// --------------------------------------------------------------------------
struct JustifySpacing
{
    float start = 0;
    float between = 0;
};

// --------------------------------------------------------------------------
JustifySpacing justify_spacing(Box::Justify justify, float rest, std::size_t count);

// --------------------------------------------------------------------------
// Top-left corner of a node of size `size` placed in `inner` by `anchor` (top-left, top, center, bottom-right…).
// --------------------------------------------------------------------------
Vec2 anchor_point(const std::string& anchor, const Rect& inner, Vec2 size);

// --------------------------------------------------------------------------
class Renderer : public DrawContext
{
  public:
    static constexpr float kInf = std::numeric_limits<float>::infinity();

    Renderer(const FrameContext& frame, Painter& painter, std::vector<LayoutBox>& boxes);

    // DrawContext, for the types that draw themselves.
    Painter& painter() override { return painter_; }
    [[nodiscard]] Color color(const Widget& widget, const Value& value) const override
    {
        return color_of(value, widget.pos, Colors::Transparent);
    }
    [[nodiscard]] Color named(const EngineColor color) const override { return assets_.color(color); }
    [[nodiscard]] const DrawOptions& options() const override { return options_; }
    [[nodiscard]] ImagePtr image(const Widget& widget, const Value& value) const override;
    void text(const Font& font, const std::string& text, const Rect& rect, Color color, Box::TextAlign align, bool ellipsis) override
    {
        text_in(font, text, rect, color, align, ellipsis);
    }
    void icon(const std::string& name, const Rect& rect, Color color, float stroke) override;
    [[nodiscard]] bool has_icon(const std::string& name) const override { return assets_.find_icon(name) != nullptr; }
    void background(const Widget& widget, const Color color) override { draw_background(widget, color); }
    void background_images(const Widget& widget) override { draw_background_images(widget, widget.rect); }
    void border(const Widget& widget) override { draw_border(widget); }
    void border(const Widget& widget, const Color color) override { draw_border(widget, color); }
    [[nodiscard]] bool hovered(const Widget& widget) const override { return !hovered_.empty() && widget.path == hovered_; }
    void warn(const Widget& widget, const std::string& message) const override { log_.warn(widget.pos, message); }
    [[nodiscard]] const FontMetrics& metrics() const override { return metrics_; }
    [[nodiscard]] bool interactive() const override { return interaction_ != nullptr; }
    [[nodiscard]] const Interaction& interaction() const override;
    void scroll_bars(const Widget& widget, const ScrollLayout& layout) override { draw_bars(widget, layout); }

    // ----------------------------------------------------------------------
    // Layout of a tree: resolve_root, measure, place in `area`, then place_floating.
    // ----------------------------------------------------------------------
    void layout(Widget& root, const Rect& area);

    // ----------------------------------------------------------------------
    // Resolved properties of the tree; the root inherits from the virtual root.
    // ----------------------------------------------------------------------
    void resolve_root(Widget& root);

    // ----------------------------------------------------------------------
    // Drawing of a laid out tree: the tree, the open Dialog nodes, the open Overlay nodes with theirs, the
    // open list of a Combo, the tooltip.
    // ----------------------------------------------------------------------
    void paint(const Widget& root);

    // ----------------------------------------------------------------------
    // Measured size of a resolved node (Widget::measured_w, measured_h), its children included, in the
    // available space (infinite: no constraint).
    // ----------------------------------------------------------------------
    void measure(Widget& widget, float available_width, float available_height);

    // ----------------------------------------------------------------------
    // Rectangle of a measured node (Widget::rect) and of its children.
    // ----------------------------------------------------------------------
    void place(Widget& widget, const Rect& rect);

    // ----------------------------------------------------------------------
    // Open Overlay and Dialog nodes of the tree, in the rectangle of the root.
    // ----------------------------------------------------------------------
    void place_floating(Widget& widget, const Rect& area);

  private:
    // ----------------------------------------------------------------------
    void draw_dialogs(const Widget& base);

    // ----------------------------------------------------------------------
    // Open context menu of the interaction, in front of everything but the tooltip: the frame of the ContextMenu
    // around each menu, then its rows. The ContextMenu kept by the interaction is resolved again, with the state
    // :hover of the highlighted rows.
    // ----------------------------------------------------------------------
    void draw_menu();

    // ----------------------------------------------------------------------
    // Row of a menu in `rect`: background when highlighted (`border`, unless a :hover writes it), icon, text,
    // shortcut, chevron of a Menu; line of a Separator.
    // ----------------------------------------------------------------------
    void draw_menu_row(const Widget& row, const Rect& rect, const MenuPanel& panel, bool highlighted);

    // ----------------------------------------------------------------------
    // Tooltip shown by the interaction, in front of everything: a node Tooltip with one Label, laid out and
    // drawn alone, under the pointer and in the root.
    // ----------------------------------------------------------------------
    void draw_tooltip(const Widget& root);

    // ----------------------------------------------------------------------
    // Box from which the root inherits: default font and color `foreground`.
    // ----------------------------------------------------------------------
    [[nodiscard]] Box root_box() const;

    // ======================================================================
    // Reading of properties
    // ======================================================================

    // ----------------------------------------------------------------------
    // Value of `name` on `widget` (sle::get: written, otherwise the fallback of its type), null if its type does
    // not accept it.
    // ----------------------------------------------------------------------
    static const Value& value(const Widget& widget, const std::string& name);

    // ----------------------------------------------------------------------
    float number(const Widget& widget, const std::string& name, float fallback) const;

    // ----------------------------------------------------------------------
    std::string symbol(const Widget& widget, const std::string& name, std::string fallback = {}) const;

    // ----------------------------------------------------------------------
    // Output pixels of a number: a `dpx` as it is, otherwise multiplied by `k`; 0 for another value.
    // ----------------------------------------------------------------------
    float px(const Value& value, float k) const;

    // ----------------------------------------------------------------------
    Length length(const Widget& widget, const std::string& name, float k) const;

    // ----------------------------------------------------------------------
    // Color: color value, registered symbol, or string read from the global scope.
    // ----------------------------------------------------------------------
    Color color_of(const Value& value, const ast::Pos& pos, const Color fallback) const;

    // ----------------------------------------------------------------------
    // Sides `sides` (top, right, bottom, left) of a margin or a padding, in output pixels; 0 for a side that the
    // type does not accept.
    // ----------------------------------------------------------------------
    void spacing(const Widget& widget, const std::array<std::string, 4>& sides, float k, float out[4]) const;

    // ----------------------------------------------------------------------
    // Width and color of each side of the border.
    // ----------------------------------------------------------------------
    void border(const Widget& widget, Box& box) const;

    // ======================================================================
    // Resolution of boxes, inheritance
    // ======================================================================

    // ----------------------------------------------------------------------
    void resolve(Widget& widget, const Box& parent);

    // ----------------------------------------------------------------------
    // Font of a resolved node: family, size, weight and style, each one computed on the node that writes it,
    // otherwise those of the parent.
    // ----------------------------------------------------------------------
    void resolve_font(Widget& widget, const Box& parent);

    // ----------------------------------------------------------------------
    // Tags of the text, or of the items, of a resolved node, if they are read. `around`: Box of the text that contains the tag.
    // ----------------------------------------------------------------------
    void resolve_markup(Widget& widget);
    void resolve_tag(Widget& tag, const Box& around);

    // ======================================================================
    // Measurement
    // ======================================================================

    // ----------------------------------------------------------------------
    static float horizontal_sum(std::span<const float, 4> sides) { return sides[Box::Right] + sides[Box::Left]; }
    static float vertical_sum(std::span<const float, 4> sides) { return sides[Box::Top] + sides[Box::Bottom]; }

    // ----------------------------------------------------------------------
    // Space taken by the border: none by default (like frame() of ImGui), all of it in CSS mode.
    // ----------------------------------------------------------------------
    std::array<float, 4> space(const Box& box) const;

    // ----------------------------------------------------------------------
    // Content of a row or column container: sum on the main axis, maximum on the other.
    // ----------------------------------------------------------------------
    Vec2 measure_flow(Widget& widget, bool horizontal, float inner_width, float inner_height);

    // ----------------------------------------------------------------------
    // Content of a node whose children are laid on top of each other (Stack, Scroll, Dialog): the largest child,
    // its margin included.
    // ----------------------------------------------------------------------
    Vec2 measure_layers(Widget& widget, float inner_width, float inner_height);

    // ----------------------------------------------------------------------
    // Content of a Tabs: its bar, the visible tabs side by side, over the largest page of these tabs, its margin
    // included; every page is measured, shown or not.
    // ----------------------------------------------------------------------
    Vec2 measure_tabs(Widget& tabs, float inner_width, float inner_height);

    // ----------------------------------------------------------------------
    // Content of a Tree: its rows (tree_rows) one under the other, separated by the gap; width of the widest one.
    // ----------------------------------------------------------------------
    Vec2 measure_tree(Widget& tree, float inner_width, float inner_height);

    // ----------------------------------------------------------------------
    // Content of a TreeItem: its own content (indentation, arrow, icon, text), then the children of its row, after
    // the gap; not its sub-items, which are rows of the Tree.
    // ----------------------------------------------------------------------
    Vec2 measure_tree_row(Widget& item, float inner_width, float inner_height);

    // ----------------------------------------------------------------------
    // Cells of a Grid in a content of width `content_width`: number of columns, size of a cell.
    // ----------------------------------------------------------------------
    struct GridCells
    {
        int columns = 1;
        float width = 0;
        float height = 0;
    };
    GridCells grid_cells(const Widget& grid, float content_width) const;

    // ======================================================================
    // Placement: CSS flex algorithm without wrapping.
    // ======================================================================

    // ----------------------------------------------------------------------
    // Item of a visible child on the main axis; a size chosen by a Splitter no longer grows, and gives way if space
    // is short.
    // ----------------------------------------------------------------------
    FlexItem flex_item(Widget& child, bool horizontal, float inner_main) const;

    // ----------------------------------------------------------------------
    // Node resized by each Splitter: the previous one, or the next one if only the previous one grows. It can
    // take the free space (`rest`) and the space that the growing nodes can give up.
    // ----------------------------------------------------------------------
    void place_splitters(std::vector<FlexItem>& items, Axis axis, float rest);

    // ----------------------------------------------------------------------
    void place_flow(Widget& widget, const Rect& inner, bool horizontal, Box::Align align, Box::Justify justify);

    // ----------------------------------------------------------------------
    // Scrolling axes of a Scroll (horizontal, vertical).
    // ----------------------------------------------------------------------
    std::pair<bool, bool> scroll_axes(const Widget& widget) const;

    // ----------------------------------------------------------------------
    // Scroll: the area is inside the border; the padding scrolls with the child, as in CSS. On a scrolling
    // axis, the child has its measured size, or all the space if it is smaller; on the other, all the space.
    // ----------------------------------------------------------------------
    void place_scroll(Widget& widget);

    // ----------------------------------------------------------------------
    // Top-left corner of a node of size `size` placed in `inner` by `anchor`, `x` and `y`.
    // ----------------------------------------------------------------------
    Vec2 anchored(const Widget& child, const Rect& inner, Vec2 size) const;

    // ----------------------------------------------------------------------
    // Dialog: at its measured size, at most that of the root, at its written place moved by the user, always
    // in the root.
    // ----------------------------------------------------------------------
    void place_dialog(Widget& dialog, const Rect& area);

    // ----------------------------------------------------------------------
    // Content of a Dialog: its child takes all the space under the title bar, inside the padding.
    // ----------------------------------------------------------------------
    void place_dialog_content(Widget& dialog, const Rect& inner);

    // ----------------------------------------------------------------------
    // Content of a Tabs: the visible tabs from the left, at their measured width and the height of the tallest
    // one, then the page of the chosen tab in all the space under them.
    // ----------------------------------------------------------------------
    void place_tabs(Widget& tabs, const Rect& inner);

    // ----------------------------------------------------------------------
    // Content of a Tree: its rows from the top, across the whole width, at their measured height.
    // ----------------------------------------------------------------------
    void place_tree(Widget& tree, const Rect& inner);

    // ----------------------------------------------------------------------
    // Overlay: it fills the whole root, its child is centered in it at its measured size, at most that of the
    // space inside the padding.
    // ----------------------------------------------------------------------
    void place_overlay(Widget& overlay, const Rect& area);

    // ======================================================================
    // Drawing
    // ======================================================================

    // ----------------------------------------------------------------------
    void draw_background(const Widget& widget, const Color color);

    // ----------------------------------------------------------------------
    // Background images of `widget` in `rect`, its rectangle, the first one in front, cut at its rounded corners.
    // ----------------------------------------------------------------------
    void draw_background_images(const Widget& widget, const Rect& rect);

    // ----------------------------------------------------------------------
    // Uniform border stroked inside the rectangle, over the padding; all its sides in `color` if given.
    // ----------------------------------------------------------------------
    void draw_border(const Widget& widget, std::optional<Color> color = std::nullopt);

    // ----------------------------------------------------------------------
    // Text placed in `rect`: truncated, aligned, vertically centered; baseline computed by the engine.
    // ----------------------------------------------------------------------
    void text_in(const Font& font, const std::string& text, const Rect& rect, Color color, Box::TextAlign align, bool ellipsis);

    // ----------------------------------------------------------------------
    // Scroll bars: thumbs only, transparent track, inset from the frame.
    // ----------------------------------------------------------------------
    void draw_bars(const Widget& widget, const ScrollLayout& layout);

    // ----------------------------------------------------------------------
    void draw(const Widget& widget, int depth);

    const Assets& assets_;
    Widget virtual_root_;   // with the default font and the colors of assets_
    VirtualRootScope virtual_root_scope_;
    FontMetrics metrics_;   // fonts of assets_
    const DrawOptions& options_;
    RuntimeLog& log_;
    const Interaction* interaction_;
    const Widget* tooltip_style_;
    std::string hovered_;
    OpacityPainter painter_;   // over the given painter
    std::vector<LayoutBox>& boxes_;
};

}   // namespace sle
