#include "canvas_edit.hpp"

#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace editor {

namespace {

// --------------------------------------------------------------------------
bool is_floating(const std::string& type)
{
    return type == "Overlay" || type == "Dialog" || type == "ContextMenu";
}

// --------------------------------------------------------------------------
// Containers that draw a single child.
// --------------------------------------------------------------------------
bool has_single_child(const std::string& type)
{
    return type == "Scroll" || type == "Overlay" || type == "Dialog" || type == "Tab";
}

// --------------------------------------------------------------------------
// Containers whose children are side by side; one above the other in those that are left.
// --------------------------------------------------------------------------
bool is_horizontal(const std::string& type)
{
    return type == "Row" || type == "Button" || type == "Grid" || type == "Tabs";
}

// --------------------------------------------------------------------------
// Size in output pixels, written in px.
// --------------------------------------------------------------------------
std::string size_text(const float pixels, const float scale)
{
    return fmt::format("{}px", std::max(std::lround(pixels / scale), 1L));
}

// --------------------------------------------------------------------------
// Closest node drawn by a component that contains `index`, itself included.
// --------------------------------------------------------------------------
std::optional<std::size_t> instance_around(const LayoutNodes& nodes, std::optional<std::size_t> index,
                                           const std::function<bool(const LayoutNode&)>& is_instance)
{
    while (index && !is_instance(nodes.all()[*index])) {
        index = nodes.all()[*index].parent;
    }

    return index;
}

// --------------------------------------------------------------------------
// The point is before the middle of a child, in the reading order for the cells of a Grid.
// --------------------------------------------------------------------------
bool is_before(const std::string& container, const sle::Rect& child, const sle::Vec2 point)
{
    const bool before_middle = is_horizontal(container) ? point.x < child.x + child.w / 2 : point.y < child.y + child.h / 2;
    if (container != "Grid") {
        return before_middle;
    }

    return point.y < child.y || (point.y < child.bottom() && before_middle);
}

// --------------------------------------------------------------------------
// Line at the start or at the end of a child.
// --------------------------------------------------------------------------
sle::Rect line_beside(const std::string& container, const sle::Rect& child, const Place place)
{
    const bool before = place == Place::Before;
    if (is_horizontal(container)) {
        return {
            .x = before ? child.x : child.right(),
            .y = child.y,
            .w = 0,
            .h = child.h,
        };
    }

    return {
        .x = child.x,
        .y = before ? child.y : child.bottom(),
        .w = child.w,
        .h = 0,
    };
}

}   // namespace

// --------------------------------------------------------------------------
sle::Vec2 handle_center(const sle::Rect& rect, const Handle handle)
{
    return {
        .x = handle == Handle::Bottom ? rect.x + rect.w / 2 : rect.right(),
        .y = handle == Handle::Right ? rect.y + rect.h / 2 : rect.bottom(),
    };
}

// --------------------------------------------------------------------------
std::vector<Handle> handles_of(const LayoutNodes& nodes, const LayoutNode& node)
{
    const bool is_cell = node.parent && nodes.all()[*node.parent].box.type == "Grid";
    if (!node.parent || is_cell || !node.place || !sle::builtin_registry().contains(node.box.type)) {
        return {};
    }

    // An Icon is square.
    if (node.box.type == "Icon") {
        return {Handle::Corner};
    }
    const sle::WidgetType& type = sle::builtin_type(node.box.type);
    if (!type.accepts("width") || !type.accepts("height")) {
        return {};
    }

    return {Handle::Corner, Handle::Right, Handle::Bottom};
}

// --------------------------------------------------------------------------
std::optional<Handle> handle_at(const LayoutNodes& nodes, const LayoutNode& node, const sle::Vec2 point, const float reach)
{
    for (const Handle handle : handles_of(nodes, node)) {
        const sle::Vec2 center = handle_center(node.box.rect, handle);
        if (std::abs(point.x - center.x) <= reach && std::abs(point.y - center.y) <= reach) {
            return handle;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::vector<PropertyValue> resized(const sle::LayoutBox& start, const Handle handle, const sle::Vec2 delta)
{
    const std::string width = size_text(start.rect.w + delta.x, start.scale);
    const std::string height = size_text(start.rect.h + delta.y, start.scale);
    if (start.type == "Icon") {
        const float larger = std::max(delta.x, delta.y);
        return {
            {
                .name = "size",
                .value = size_text(start.rect.w + larger, start.scale),
            },
        };
    }

    std::vector<PropertyValue> values;
    if (handle != Handle::Bottom) {
        values.push_back({
            .name = "width",
            .value = width,
        });
    }
    if (handle != Handle::Right) {
        values.push_back({
            .name = "height",
            .value = height,
        });
    }

    return values;
}

// --------------------------------------------------------------------------
bool is_positioned(const LayoutNodes& nodes, const LayoutNode& node)
{
    if (is_floating(node.box.type)) {
        return node.box.type == "Dialog";
    }

    return node.parent && nodes.all()[*node.parent].box.type == "Stack";
}

// --------------------------------------------------------------------------
std::optional<Drop> drop_at(const LayoutNodes& nodes, const std::size_t dragged, const sle::Vec2 point, const float edge,
                            const std::function<bool(const LayoutNode&)>& is_instance)
{
    // The children between which a node goes: neither the floating ones, nor itself.
    const LayoutNode& moved = nodes.all()[dragged];
    const auto neighbors = [&](const LayoutNode& container) {
        std::vector<std::size_t> children;
        for (const std::size_t child : container.children) {
            if (child != dragged && !is_floating(nodes.all()[child].box.type)) {
                children.push_back(child);
            }
        }
        return children;
    };

    // Container that accepts it, from the innermost node outwards.
    const auto component = instance_around(nodes, moved.parent, is_instance);
    const auto accepts = [&](const LayoutNode& container, const std::size_t index) {
        const sle::Rect& rect = container.box.rect;
        const bool in_dragged = index == dragged || container.box.path.starts_with(moved.box.path + "/");
        const bool near_border =
            point.x < rect.x + edge || point.x >= rect.right() - edge || point.y < rect.y + edge || point.y >= rect.bottom() - edge;
        const bool full = has_single_child(container.box.type) && !neighbors(container).empty();
        return container.place && !in_dragged && !full && !(near_border && container.parent) &&
               allows_child(container.box.type, moved.box.type) && !is_instance(container) &&
               instance_around(nodes, index, is_instance) == component;
    };
    std::optional<std::size_t> found = nodes.at_point(point);
    while (found && !accepts(nodes.all()[*found], *found)) {
        found = nodes.all()[*found].parent;
    }
    if (!found) {
        return std::nullopt;
    }

    // Without a neighbor, or above the others in a Stack.
    const LayoutNode& container = nodes.all()[*found];
    const std::vector<std::size_t> children = neighbors(container);
    if (children.empty() || container.box.type == "Stack") {
        return Drop{
            .container = *found,
            .target = *found,
            .place = Place::Inside,
            .mark = container.box.rect,
        };
    }

    // Before the first child after the point, otherwise after the last one.
    const auto next = std::ranges::find_if(
        children, [&](const std::size_t child) { return is_before(container.box.type, nodes.all()[child].box.rect, point); });
    const Place place = next != children.end() ? Place::Before : Place::After;
    const std::size_t target = next != children.end() ? *next : children.back();

    return Drop{
        .container = *found,
        .target = target,
        .place = place,
        .mark = line_beside(container.box.type, nodes.all()[target].box.rect, place),
    };
}

}   // namespace editor
