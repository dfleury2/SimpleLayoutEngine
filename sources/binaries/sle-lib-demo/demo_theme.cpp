#include "demo_theme.hpp"

#include <fmt/format.h>

#include <nlohmann/json.hpp>

#include <cstdio>
#include <stdexcept>
#include <variant>

#include <cmath>
#include <initializer_list>
#include <utility>

namespace demo {

namespace {

using sle::Color;
using sle::IconDef;
using sle::IconShape;
using sle::PathCmd;
using sle::Vec2;

// --------------------------------------------------------------------------
// Paths of the icons, on a 24 × 24 grid.
// --------------------------------------------------------------------------
PathCmd move(float x, float y)
{
    return {PathCmd::Kind::Move, {x, y}};
}

// --------------------------------------------------------------------------
PathCmd line(float x, float y)
{
    return {PathCmd::Kind::Line, {x, y}};
}

// --------------------------------------------------------------------------
PathCmd close()
{
    return {PathCmd::Kind::Close};
}

// --------------------------------------------------------------------------
// Polyline, closed or not.
// --------------------------------------------------------------------------
IconShape poly(std::initializer_list<Vec2> points, bool closed, bool fill = false)
{
    IconShape s;
    s.fill = fill;
    bool first = true;
    for (const Vec2& p : points) {
        s.path.push_back(first ? move(p.x, p.y) : line(p.x, p.y));
        first = false;
    }
    if (closed)
        s.path.push_back(close());
    return s;
}

// --------------------------------------------------------------------------
// Circle approximated by four cubic Bézier curves.
// --------------------------------------------------------------------------
IconShape circle(float cx, float cy, float r, bool fill = false)
{
    constexpr float k = 0.5523f;
    const float d = r * k;
    IconShape s;
    s.fill = fill;
    s.path = {
        move(cx + r, cy),
        {PathCmd::Kind::Cubic, {cx, cy + r}, {cx + r, cy + d}, {cx + d, cy + r}},
        {PathCmd::Kind::Cubic, {cx - r, cy}, {cx - d, cy + r}, {cx - r, cy + d}},
        {PathCmd::Kind::Cubic, {cx, cy - r}, {cx - r, cy - d}, {cx - d, cy - r}},
        {PathCmd::Kind::Cubic, {cx + r, cy}, {cx + d, cy - r}, {cx + r, cy - d}},
        close(),
    };
    return s;
}

// --------------------------------------------------------------------------
// Five-pointed star, filled.
// --------------------------------------------------------------------------
IconShape star()
{
    IconShape s;
    s.fill = true;
    constexpr float pi = 3.14159265f;
    for (int i = 0; i < 10; ++i) {
        const float r = i % 2 == 0 ? 10.0f : 4.2f;
        const float a = -pi / 2 + float(i) * pi / 5;
        const float x = 12 + r * std::cos(a), y = 12.5f + r * std::sin(a);
        s.path.push_back(i == 0 ? move(x, y) : line(x, y));
    }
    s.path.push_back(close());
    return s;
}

// --------------------------------------------------------------------------
// Icons of the demo, given to `t.icon(name, def)`.
// --------------------------------------------------------------------------
template <class Target>
void register_icons(Target& t)
{
    t.icon("play", {poly({{7, 4}, {20, 12}, {7, 20}}, true, true)});
    t.icon("pause", {poly({{6, 4}, {10, 4}, {10, 20}, {6, 20}}, true, true), poly({{14, 4}, {18, 4}, {18, 20}, {14, 20}}, true, true)});
    t.icon("stop", {poly({{5, 5}, {19, 5}, {19, 19}, {5, 19}}, true, true)});
    t.icon("plus", {poly({{12, 5}, {12, 19}}, false), poly({{5, 12}, {19, 12}}, false)});
    t.icon("minus", {poly({{5, 12}, {19, 12}}, false)});
    t.icon("close", {poly({{6, 6}, {18, 18}}, false), poly({{18, 6}, {6, 18}}, false)});
    t.icon("check", {poly({{5, 12.5f}, {10, 17.5f}, {19, 7}}, false)});
    t.icon("chevron", {poly({{6, 9}, {12, 15}, {18, 9}}, false)});
    t.icon("chevron-right", {poly({{9, 6}, {15, 12}, {9, 18}}, false)});
    t.icon("search", {circle(10.5f, 10.5f, 6.5f), poly({{15.5f, 15.5f}, {20, 20}}, false)});
    t.icon("star", {star()});
    t.icon("home", {poly({{3, 11}, {12, 3}, {21, 11}}, false), poly({{5.5f, 9.5f}, {5.5f, 20}, {18.5f, 20}, {18.5f, 9.5f}}, false)});
    t.icon("user", {circle(12, 8, 4), poly({{4, 21}, {4, 18}, {8, 14.5f}, {16, 14.5f}, {20, 18}, {20, 21}}, false)});
    t.icon("folder", {poly({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19}}, true)});
    t.icon("music", {poly({{9, 18}, {9, 5}, {20, 3}, {20, 16}}, false), circle(6.5f, 18, 2.5f, true), circle(17.5f, 16, 2.5f, true)});
    t.icon("bell", {poly({{6, 17}, {6, 10}, {8, 6}, {12, 4.5f}, {16, 6}, {18, 10}, {18, 17}, {20, 18}, {4, 18}, {6, 17}}, false),
                    poly({{10, 21}, {14, 21}}, false)});
    t.icon("settings",
           {poly({{4, 7}, {20, 7}}, false), circle(9, 7, 2.2f, true), poly({{4, 17}, {20, 17}}, false), circle(15, 17, 2.2f, true)});
}

}   // namespace

// --------------------------------------------------------------------------
sle::ThemeOptions colors()
{
    return {
        .background = Color::rgb(0x14161A),
        .foreground = Color::rgb(0xE8E9EC),
        .control = Color::rgb(0x1D2127),
        .border = Color::rgb(0x2A2E35),
        .primary = Color::rgb(0x4C8DF6),
        .muted = Color::rgb(0x9BA1AB),
    };
}

// --------------------------------------------------------------------------
Color background()
{
    return colors().background;
}

namespace {

// --------------------------------------------------------------------------
// Writes `name(arg, …)` on the standard output, arguments in the JSON model.
// --------------------------------------------------------------------------
void print_call(const std::string& name, const std::vector<nlohmann::json>& args)
{
    std::string out = fmt::format("action {}(", name);
    for (std::size_t i = 0; i < args.size(); ++i)
        out += (i > 0 ? ", " : "") + args[i].dump();
    std::printf("%s)\n", out.c_str());
    std::fflush(stdout);
}

// --------------------------------------------------------------------------
// Action typed by `A...` that writes its call.
// --------------------------------------------------------------------------
template <class... A>
std::pair<std::string, sle::ActionSpec> printing_action(std::string name)
{
    auto spec = sle::make_action([name](A... args) { print_call(name, {nlohmann::json(args)...}); });
    return {std::move(name), std::move(spec)};
}

}   // namespace

// --------------------------------------------------------------------------
void register_action(sle::Engine& e, const std::string& spec)
{
    const auto colon = spec.find(':');
    const std::string name(spec.substr(0, colon));
    sle::ActionSpec action;
    for (std::size_t start = colon == std::string::npos ? spec.size() : colon + 1; start < spec.size();) {
        const std::size_t comma = std::min(spec.find(',', start), spec.size());
        const std::string type = spec.substr(start, comma - start);
        if (type == "bool")
            action.params.push_back(sle::ParamType::Bool);
        else if (type == "int")
            action.params.push_back(sle::ParamType::Integer);
        else if (type == "number")
            action.params.push_back(sle::ParamType::Real);
        else if (type == "string")
            action.params.push_back(sle::ParamType::String);
        else
            throw std::runtime_error(fmt::format("action {}: unknown parameter type '{}' (bool, int, number, string)", name, type));
        start = comma + 1;
    }
    action.invoke = [name](std::span<const sle::ActionArg> args) {
        std::vector<nlohmann::json> values;
        for (const auto& a : args)
            values.push_back(std::visit([](const auto& v) { return nlohmann::json(v); }, a));
        print_call(name, values);
    };
    e.register_action(name, std::move(action));
}

// --------------------------------------------------------------------------
std::vector<std::pair<std::string, sle::ActionSpec>> actions()
{
    return {
        printing_action<>("click"),
        printing_action<>("play"),
        printing_action<>("pause"),
        printing_action<>("stop"),
        printing_action<>("add"),
        printing_action<int>("select"),
        printing_action<std::string>("choose"),
        printing_action<std::string>("open"),
        printing_action<int>("remove"),
        printing_action<bool>("toggle"),
        printing_action<int>("mute"),
        printing_action<std::string>("search"),
        printing_action<std::string, double>("set"),
    };
}

// --------------------------------------------------------------------------
void register_theme(sle::Engine& e, const std::vector<LoadedFont>& fonts)
{
    for (const auto& f : fonts) {
        e.load_font(f.file, f.face);
    }
    if (!fonts.empty()) {
        e.default_font(fonts.front().face.family, 13);
    }
    register_icons(e);

    for (auto& [name, spec] : actions()) {
        e.register_action(name, std::move(spec));
    }
}

}   // namespace demo

namespace demo {

// --------------------------------------------------------------------------
sle::Assets assets(const std::vector<LoadedFont>& fonts)
{
    sle::Assets a;
    a.colors = colors();
    for (const auto& f : fonts) {
        (void)a.load_font(f.file, f.face);
    }
    if (!fonts.empty()) {
        a.default_font(fonts.front().face.family, 13);
    }
    register_icons(a);
    return a;
}

}   // namespace demo
