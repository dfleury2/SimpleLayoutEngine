#pragma once

#include <sle/geometry.hpp>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace sle {

// --------------------------------------------------------------------------
// Event handler of a node, resolved while drawing into an action call: the `trigger` of
// components are followed up to the handler of the instance. Arguments are evaluated with the drawn data;
// those equal to `$value` (value of the event, only known on interaction) are `null` and their positions are
// in `value_args`. Those computed from `$value` (`($value * 2)`) are `null` too, with their positions in
// `computed_args`: Engine::frame() evaluates them when the event occurs.
// --------------------------------------------------------------------------
struct EventHandler
{
    std::string event;    // click, change, submit…
    std::string action;   // registered action
    std::vector<nlohmann::json> args;
    std::vector<std::size_t> value_args;
    std::string source;   // "file:line:column" of the handler that calls the action
    std::vector<std::size_t> computed_args;
};

// --------------------------------------------------------------------------
// Computed rectangle of a node, for debugging, tests and the hit tests of an interactive host: path, type, source
// and event handlers. Also given to Painter::begin_node, for the outputs that group primitives.
// --------------------------------------------------------------------------
struct LayoutBox
{
    std::string path;
    std::string type;
    std::string source;
    Rect rect;
    float scale = 1;   // output pixels of one px of the node: scale of the output and `zoom` of the node and of those around it
    int depth = 0;
    std::vector<EventHandler> handlers;
};

}   // namespace sle
