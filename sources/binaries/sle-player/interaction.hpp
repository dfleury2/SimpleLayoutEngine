#pragma once

#include <sle/engine.hpp>

#include <nlohmann/json.hpp>

#include <optional>
#include <span>
#include <string>

// Debugging helpers of the player, on the rectangles of the last draw (Engine::boxes()): list of the handlers
// on loading, one ImGui item per node for the ID Stack Tool. Interactions and action calls are done by the
// engine (Engine::frame).
namespace player {

// --------------------------------------------------------------------------
// Readable action call: `name(arg, …)`, `$value` replaced by `value` if it is given.
// --------------------------------------------------------------------------
std::string format_call(const sle::EventHandler& handler, const std::optional<nlohmann::json>& value);

// --------------------------------------------------------------------------
// List of the handlers found in the rectangles, written on loading.
// --------------------------------------------------------------------------
void print_handlers(std::span<const sle::LayoutBox> boxes);

// --------------------------------------------------------------------------
// Declares one ImGui item per node, in the current window (that of the layout), without behavior: one PushID
// per path segment ("main", "row1"…), then the identifier of the last segment. The deepest node under the
// pointer becomes the hovered item of ImGui, which the ID Stack Tool shows.
// --------------------------------------------------------------------------
void submit_items(std::span<const sle::LayoutBox> boxes);

}   // namespace player
