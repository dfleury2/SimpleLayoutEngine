// Unit tests of internal/call_action.hpp: conversion of the arguments and call of the host actions.
#include <sle/internal/call_action.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;

TEST_SUITE("call_action")
{
    // ----------------------------------------------------------------------
    TEST_CASE("to_action_arg: strict conversions")
    {
        CHECK_EQ(to_action_arg(Value::Bool(true), ParamType::Bool), ActionArg(true));
        CHECK_FALSE(to_action_arg(Value::Number(1), ParamType::Bool));
        CHECK_EQ(to_action_arg(Value::Number(3), ParamType::Integer), ActionArg(static_cast<std::int64_t>(3)));
        CHECK_EQ(to_action_arg(Value::Number(-2), ParamType::Integer), ActionArg(static_cast<std::int64_t>(-2)));
        CHECK_FALSE(to_action_arg(Value::Number(2.5), ParamType::Integer));
        CHECK_FALSE(to_action_arg(Value::Px(3), ParamType::Integer));
        CHECK_EQ(to_action_arg(Value::Number(2.5), ParamType::Real), ActionArg(2.5));
        CHECK_FALSE(to_action_arg(Value::Percent(50), ParamType::Real));
        CHECK_EQ(to_action_arg(Value::String("a"), ParamType::String), ActionArg(std::string("a")));
        CHECK_FALSE(to_action_arg(Value::Symbol("a"), ParamType::String));
        CHECK_FALSE(to_action_arg(Value::Number(1), ParamType::String));
        CHECK_FALSE(to_action_arg(Value::Null(), ParamType::Real));
        CHECK(to_action_arg(Value::Number(255), ParamType::Integer, {0, 255}));
        CHECK_FALSE(to_action_arg(Value::Number(256), ParamType::Integer, {0, 255}));
        CHECK_FALSE(to_action_arg(Value::Number(-1), ParamType::Integer, {0, 255}));
        CHECK_FALSE(to_action_arg(Value::Number(1e300), ParamType::Integer));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("event_value_type: type of $value for built-in types")
    {
        CHECK_EQ(event_value_type("Toggle", "change"), ParamType::Bool);
        CHECK_EQ(event_value_type("Combo", "change"), ParamType::Integer);
        CHECK_EQ(event_value_type("Slider", "change"), ParamType::Real);
        CHECK_EQ(event_value_type("Slider", "release"), ParamType::Real);
        CHECK_EQ(event_value_type("TextEdit", "submit"), ParamType::String);
        CHECK_EQ(event_value_type("Splitter", "change"), ParamType::Real);
        CHECK_FALSE(event_value_type("Button", "click"));
        CHECK_FALSE(event_value_type("Badge", "change"));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("call_action: conversion then call")
    {
        int track = 0;
        float volume = 0;
        const ActionSpec spec = make_action([&](int t, float v) {
            track = t;
            volume = v;
        });
        RuntimeLog log;
        const std::vector<Value> args = {Value::Number(2), Value::Number(0.5)};
        CHECK(call_action(spec, "volume", args, {"t.layout", 1, 1}, log));
        CHECK_EQ(track, 2);
        CHECK_EQ(volume, doctest::Approx(0.5));
        CHECK(log.take().empty());
    }

    // ----------------------------------------------------------------------
    TEST_CASE("call_action: wrong type or count, call ignored and warning")
    {
        int calls = 0;
        const ActionSpec spec = make_action([&](int) { ++calls; });
        RuntimeLog log;
        const std::vector<Value> text = {Value::String("x")};
        CHECK_FALSE(call_action(spec, "select", text, {.file = "t.layout", .line = 2, .column = 3}, log));
        const std::vector<Value> none;
        CHECK_FALSE(call_action(spec, "select", none, {.file = "t.layout", .line = 4, .column = 1}, log));
        CHECK_EQ(calls, 0);
        const auto d = log.take();
        REQUIRE_EQ(d.size(), 2);
        CHECK_EQ(d[0].message, "action select: argument 1: expected integer, given string; call ignored");
        CHECK_EQ(d[0].line, 2);

        const ActionSpec narrow = make_action([&](unsigned char) { ++calls; });
        const std::vector<Value> big = {Value::Number(256)};
        CHECK_FALSE(call_action(narrow, "level", big, {.file = "t.layout", .line = 6, .column = 1}, log));
        CHECK_EQ(calls, 0);
        CHECK_EQ(log.take().at(0).message, "action level: argument 1: expected integer from 0 to 255, given number 256; call ignored");

        const ActionSpec empty{{ParamType::String}, {}};   // without a lambda: call ignored
        CHECK_FALSE(call_action(empty, "pick", text, {.file = "t.layout", .line = 5, .column = 1}, log));
    }
}
