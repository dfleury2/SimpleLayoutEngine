#pragma once

#include <sle/action.hpp>
#include <sle/internal/ast.hpp>
#include <sle/internal/runtime_log.hpp>
#include <sle/internal/value.hpp>

#include <optional>
#include <span>
#include <string>

// Calls of the host actions: conversion and checks of the arguments.
namespace sle {

// --------------------------------------------------------------------------
// Value converted for a parameter of type `type`, or nothing if it is not suitable: boolean for Bool; number
// without unit for Real, and for Integer without a fractional part and within `range`; string for String.
// --------------------------------------------------------------------------
std::optional<ActionArg> to_action_arg(const Value& value, ParamType type, IntRange range = {});

// --------------------------------------------------------------------------
// Diagnostics of a rejected argument: expected type ("integer from 0 to 255" if bounded and the given value
// is a number) and given value ("number 300", "number in px", "string"…).
// --------------------------------------------------------------------------
std::string expected_arg(ParamType type, IntRange range, const Value& given);
std::string given_arg(const Value& value);

// --------------------------------------------------------------------------
// Type of `$value` for the event `event` of a builtin type, or nothing if it is not known on
// loading (registered widget, component, event without value).
// --------------------------------------------------------------------------
std::optional<ParamType> event_value_type(const std::string& type, const std::string& event);

// --------------------------------------------------------------------------
// Call of the action `name` with `args`: number and types checked, then conversion. An unsuitable argument
// produces a warning at `pos` and the call is ignored. Returns true if the action was called.
// --------------------------------------------------------------------------
bool call_action(const ActionSpec& spec, const std::string& name, std::span<const Value> args, const ast::Pos& pos, RuntimeLog& log);

}   // namespace sle
