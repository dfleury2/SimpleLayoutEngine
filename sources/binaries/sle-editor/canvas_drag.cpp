#include "canvas_drag.hpp"

#include <sle/internal/parser.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace editor {

namespace {

// --------------------------------------------------------------------------
// Number written for a property in px; 0 if it is not written, or not as a number.
// --------------------------------------------------------------------------
float written_number(const std::vector<NodeProperty>& properties, const std::string& name)
{
    const auto property = std::ranges::find(properties, name, &NodeProperty::name);
    const bool written = property != properties.end() && property->written;
    const auto value = written ? sle::number_value(property->value) : std::nullopt;

    return value ? static_cast<float>(value->number()) : 0.0f;
}

}   // namespace

// --------------------------------------------------------------------------
std::string CanvasDrag::press(const Document& document, const sle::Vec2 point, const Reach& reach)
{
    *this = {};
    reach_ = reach;
    pressed_ = point;

    // Handle of the selected node, above the others.
    const LayoutNode* selected = document.selected();
    if (const auto handle = selected ? handle_at(document.nodes(), *selected, point, reach.handle) : std::nullopt) {
        action_ = Action::Resize;
        handle_ = *handle;
        start_ = selected->box;
        return {};
    }

    // Node dragged: the selected one if the point is in it, otherwise the one under the point.
    const auto hovered = document.nodes().at_point(point);
    if (!hovered) {
        return {};
    }
    const LayoutNode& under = document.nodes().all()[*hovered];
    const bool in_selected = selected && (under.box.path == selected->box.path || under.box.path.starts_with(selected->box.path + "/"));
    const LayoutNode& node = in_selected ? *selected : under;
    clicked_ = under.box.path;
    start_ = node.box;

    // What the drag does.
    const bool floating = node.box.type == "Overlay" || node.box.type == "ContextMenu";
    action_ = Action::Select;
    if (node.place && is_positioned(document.nodes(), node)) {
        action_ = Action::Position;
    }
    else if (node.place && node.parent && !floating) {
        action_ = Action::Move;
    }

    return in_selected ? std::string() : under.box.path;
}

// --------------------------------------------------------------------------
void CanvasDrag::move(Document& document, const sle::Vec2 point)
{
    const sle::Vec2 delta{
        .x = point.x - pressed_.x,
        .y = point.y - pressed_.y,
    };
    dragging_ = dragging_ || std::max(std::abs(delta.x), std::abs(delta.y)) >= reach_.threshold;
    drop_.reset();
    const auto index = document.nodes().find(start_.path);
    if (!active() || !dragging_ || !index || !document.nodes_current()) {
        return;
    }

    // A node just pressed is selected on the next frame, and an edit is on the selected one.
    const LayoutNode& node = document.nodes().all()[*index];
    const bool edits_properties = action_ == Action::Resize || action_ == Action::Position;
    if (edits_properties && document.selected() != &node) {
        return;
    }
    switch (action_) {
        case Action::Resize:
            write(document, resized(start_, handle_, delta), "resize " + path_segment(start_.path));
            break;
        case Action::Position:
            drag_position(document, node, delta);
            break;
        case Action::Move:
            drop_ = drop_at(document.nodes(), *index, point, reach_.edge,
                            [&](const LayoutNode& candidate) { return document.is_instance(candidate); });
            break;
        default:
            break;
    }
}

// --------------------------------------------------------------------------
void CanvasDrag::drag_position(Document& document, const LayoutNode& node, const sle::Vec2 delta)
{
    // Position before the drag: the written one, corrected by what the first edit did if a style or an expression gave
    // another one.
    if (!edited_) {
        const std::vector<NodeProperty> properties = document.selected_properties();
        origin_ = {
            .x = written_number(properties, "x"),
            .y = written_number(properties, "y"),
        };
        written_ = origin_;
    }
    else if (!origin_known_) {
        const float scale = start_.scale;
        const sle::Vec2 expected{
            .x = start_.rect.x + (written_.x - origin_.x) * scale,
            .y = start_.rect.y + (written_.y - origin_.y) * scale,
        };
        origin_.x += (expected.x - node.box.rect.x) / scale;
        origin_.y += (expected.y - node.box.rect.y) / scale;
        origin_known_ = true;
    }

    // Both, so that the correction holds for both.
    written_ = {
        .x = std::round(origin_.x + delta.x / start_.scale),
        .y = std::round(origin_.y + delta.y / start_.scale),
    };
    const std::vector<PropertyValue> values = {
        {
            .name = "x",
            .value = fmt::format("{:.0f}px", written_.x + 0.0f),
        },
        {
            .name = "y",
            .value = fmt::format("{:.0f}px", written_.y + 0.0f),
        },
    };
    write(document, values, "place " + path_segment(start_.path));
}

// --------------------------------------------------------------------------
void CanvasDrag::write(Document& document, const std::vector<PropertyValue>& values, const std::string& label)
{
    const std::string error = document.set_properties(values, label);
    if (!error.empty()) {
        document.report(fmt::format("{}: {}", label, error));
        action_ = Action::Refused;
        return;
    }

    // Only if something was read again: the same values change nothing.
    edited_ = edited_ || !document.nodes_current();
}

// --------------------------------------------------------------------------
CanvasDrag::Release CanvasDrag::release(const Document& document)
{
    Release result;
    if (active() && !dragging_) {
        result.selected = clicked_;
    }
    else if (drop_) {
        result.moved = start_.path;
        result.target = document.nodes().all()[drop_->target].box.path;
        result.place = drop_->place;
    }
    *this = {};

    return result;
}

// --------------------------------------------------------------------------
void CanvasDrag::cancel(Document& document)
{
    if (edited_) {
        document.undo();
    }
    *this = {};
}

}   // namespace editor
