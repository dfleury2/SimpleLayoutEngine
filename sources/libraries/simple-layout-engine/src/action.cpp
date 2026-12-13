#include <sle/internal/call_action.hpp>

#include <fmt/format.h>

#include <cmath>

namespace sle {

namespace {

// Largest integer that a double represents exactly, and all the integers below it: 2^53.
constexpr double kMaxExactInteger = 9007199254740992.0;

}   // namespace

// --------------------------------------------------------------------------
std::optional<ActionArg> to_action_arg(const Value& value, const ParamType type, const IntRange range)
{
    switch (type) {
        case ParamType::Bool:
            if (const auto* boolean = value.get<bool>()) {
                return ActionArg(*boolean);
            }
            break;

        case ParamType::Integer:
            // Integer exactly represented by a double, without a fractional part, within the bounds of the type.
            if (const auto* number = value.get<double>()) {
                const bool whole = std::trunc(*number) == *number;
                const bool exact = std::abs(*number) <= kMaxExactInteger;
                if (whole && exact) {
                    if (const auto integer = static_cast<std::int64_t>(*number); range.contains(integer)) {
                        return ActionArg(integer);
                    }
                }
            }
            break;

        case ParamType::Real:
            if (const auto* number = value.get<double>()) {
                return ActionArg(*number);
            }
            break;

        case ParamType::String:
            if (const auto* text = value.get<std::string>()) {
                return ActionArg(*text);
            }
            break;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::string expected_arg(const ParamType type, const IntRange range, const Value& given)
{
    // Bounds of the integer, when they are what the given number missed.
    if (type == ParamType::Integer && range != IntRange{} && given.is<double>()) {
        return fmt::format("integer from {} to {}", range.min, range.max);
    }

    return std::string(param_type_name(type));
}

// --------------------------------------------------------------------------
std::string given_arg(const Value& value)
{
    if (value.is<double>()) {
        return fmt::format("number {}", value.to_text());
    }

    return value.describe();
}

// --------------------------------------------------------------------------
std::optional<ParamType> event_value_type(const std::string& type, const std::string& event)
{
    if (type == "Toggle" && event == "change") {
        return ParamType::Bool;
    }
    if (type == "TreeItem" && event == "change") {
        return ParamType::Bool;
    }
    if ((type == "Combo" || type == "Tabs") && event == "change") {
        return ParamType::Integer;
    }
    if (type == "Slider" && (event == "change" || event == "release")) {
        return ParamType::Real;
    }
    if (type == "Splitter" && event == "change") {
        return ParamType::Real;
    }
    if (type == "TextEdit" && (event == "change" || event == "submit")) {
        return ParamType::String;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
bool call_action(const ActionSpec& spec, const std::string& name, std::span<const Value> args, const ast::Pos& pos, RuntimeLog& log)
{
    // Action declared without its lambda, or called with another number of arguments.
    if (!spec.invoke) {
        log.warn(pos, fmt::format("action {}: declared without a lambda, call ignored", name));
        return false;
    }
    if (args.size() != spec.params.size()) {
        log.warn(pos, fmt::format("action {}: {} argument(s) expected, {} given", name, spec.params.size(), args.size()));
        return false;
    }

    // Each argument converted to the type of its parameter; the first unsuitable one cancels the call.
    std::vector<ActionArg> converted;
    converted.reserve(args.size());
    for (std::size_t index = 0; index < args.size(); ++index) {
        const ParamType type = spec.params[index];
        const IntRange range = spec.range(index);
        auto arg = to_action_arg(args[index], type, range);
        if (!arg) {
            const std::string expected = expected_arg(type, range, args[index]);
            log.warn(pos, fmt::format("action {}: argument {}: expected {}, given {}; call ignored", name, index + 1, expected,
                                      given_arg(args[index])));
            return false;
        }
        converted.push_back(std::move(*arg));
    }

    spec.invoke(converted);

    return true;
}

}   // namespace sle
