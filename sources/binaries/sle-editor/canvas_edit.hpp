#pragma once

#include "layout_nodes.hpp"
#include "property_edit.hpp"
#include "structure_edit.hpp"

#include <sle/geometry.hpp>
#include <sle/layout_box.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// Geometry of the edits made on the drawing, in output pixels: handles that resize the selected node, place where a
// dragged node is dropped.
namespace editor {

// --------------------------------------------------------------------------
// Handles of a rectangle: middle of its right edge, middle of its bottom edge, corner between them.
// --------------------------------------------------------------------------
enum class Handle { Right, Bottom, Corner };

sle::Vec2 handle_center(const sle::Rect& rect, Handle handle);

// --------------------------------------------------------------------------
// Handles that change something for a node: those of the size of its type. None for a root, whose size is that of the
// window, for a cell, whose size is that of its Grid, nor for a node that cannot be edited.
// --------------------------------------------------------------------------
std::vector<Handle> handles_of(const LayoutNodes& nodes, const LayoutNode& node);

// Handle of the node at less than `reach` of the point on each axis, the corner first.
std::optional<Handle> handle_at(const LayoutNodes& nodes, const LayoutNode& node, sle::Vec2 point, float reach);

// --------------------------------------------------------------------------
// Size properties of a node once `handle` is dragged by `delta` from the box `start`: whole px, at least one.
// --------------------------------------------------------------------------
std::vector<PropertyValue> resized(const sle::LayoutBox& start, Handle handle, sle::Vec2 delta);

// --------------------------------------------------------------------------
// The node is placed by `x` and `y`: child of a Stack, or Dialog.
// --------------------------------------------------------------------------
bool is_positioned(const LayoutNodes& nodes, const LayoutNode& node);

// --------------------------------------------------------------------------
// Place where a dragged node goes. `container`: node that receives it; `mark`: line between two children, without width
// or without height, or the rectangle of the container if the node goes in it without a neighbor.
// --------------------------------------------------------------------------
struct Drop
{
    std::size_t container = 0;
    std::size_t target = 0;
    Place place = Place::Inside;
    sle::Rect mark;
};

// --------------------------------------------------------------------------
// Drop of the node `dragged` at a point: in the innermost container that accepts it, between the children around the
// point. At less than `edge` of the border of a container: beside it, in the one that contains it. A node neither enters
// nor leaves the content of a component, written elsewhere; `is_instance`: node drawn by a component.
// --------------------------------------------------------------------------
std::optional<Drop> drop_at(const LayoutNodes& nodes, std::size_t dragged, sle::Vec2 point, float edge,
                            const std::function<bool(const LayoutNode&)>& is_instance);

}   // namespace editor
