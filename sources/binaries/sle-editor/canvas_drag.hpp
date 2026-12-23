#pragma once

#include "canvas_edit.hpp"
#include "document.hpp"

#include <sle/geometry.hpp>
#include <sle/layout_box.hpp>

#include <optional>
#include <string>

namespace editor {

// --------------------------------------------------------------------------
// Left button of the pointer on the drawing, from its press to its release: selects a node, resizes the selected one by a
// handle, changes the `x` and `y` of a node placed by them, or moves another one in the structure. The text changes
// during the drag, except for the structure, moved by the release. To be called with the nodes of the last drawing.
// --------------------------------------------------------------------------
class CanvasDrag
{
  public:
    // Distances in output pixels.
    struct Reach
    {
        float handle = 0;      // half of the side of a handle
        float threshold = 0;   // of the pointer before a drag starts
        float edge = 0;        // border of a container, see drop_at
    };

    // Press. Returns the node to select at once; empty if there is none, or if the point is in the selected node: it can
    // then be dragged by its content, and the release selects.
    std::string press(const Document& document, sle::Vec2 point, const Reach& reach);

    // The pointer moved, or not; edits the text.
    void move(Document& document, sle::Vec2 point);

    // Release: node to select, if nothing was dragged, or node to move in the structure.
    struct Release
    {
        std::string selected;
        std::string moved;
        std::string target;
        Place place = Place::Inside;
    };
    Release release(const Document& document);

    // Gives up, as if nothing had been dragged.
    void cancel(Document& document);

    [[nodiscard]] bool active() const { return action_ != Action::None; }
    // The pointer went far enough: it is not a click.
    [[nodiscard]] bool dragging() const { return active() && dragging_; }
    [[nodiscard]] bool resizing() const { return dragging() && action_ == Action::Resize; }
    // Place where the release moves the node; none if it does nothing.
    [[nodiscard]] const std::optional<Drop>& drop() const { return drop_; }

  private:
    enum class Action { None, Select, Resize, Position, Move, Refused };

    void drag_position(Document& document, const LayoutNode& node, sle::Vec2 delta);
    void write(Document& document, const std::vector<PropertyValue>& values, const std::string& label);

    Action action_ = Action::None;
    Reach reach_;
    sle::Vec2 pressed_;      // where the button was pressed
    std::string clicked_;    // node to select if nothing is dragged
    sle::LayoutBox start_;   // dragged node, before the drag
    Handle handle_ = Handle::Corner;
    bool dragging_ = false;
    bool edited_ = false;
    std::optional<Drop> drop_;

    // `x` and `y`, in px: before the drag, then the last ones written.
    sle::Vec2 origin_;
    sle::Vec2 written_;
    bool origin_known_ = false;   // checked on a drawing
};

}   // namespace editor
