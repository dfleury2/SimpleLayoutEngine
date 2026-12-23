#pragma once

#include "data_usage.hpp"

#include <sle/internal/ast.hpp>

#include <functional>
#include <span>
#include <string>

namespace editor {

// --------------------------------------------------------------------------
// JSON document with the variables that the layouts read without declaring them, in reading order, for a layout that has
// no data yet: an example value for each one, by its use. An array has one element. A variable whose use says nothing,
// or that is displayed, is a text: its own name. Those only read on the left of a `??` are left out.
// --------------------------------------------------------------------------
std::string data_template(std::span<const std::reference_wrapper<const sle::ast::Document>> documents);

// --------------------------------------------------------------------------
// Example of a single value.
// --------------------------------------------------------------------------
Hint::Json example_of(const DataSlot& slot);

}   // namespace editor
