// sle-example-custom: a type of widget of the host, `Rating`, added by Engine::add_type and used in the layout like a
// builtin type. It describes its properties with their fallbacks (`value`, `count`), its event `change`, measures
// its stars, draws them, and emits `change` with the star clicked (pressed and released over it). The ratings are kept in the host data;
// each change is written on the console. Backend chosen by --sdl (default) or --glfw.
//
// The API of the types (sle/internal/widget_type.hpp) is provisional: it is the one of the builtin types.
//
// Layout: layouts/sle-example-custom.layout, embedded at build time (simple_layout_embed, kLayout).
#include <sle/engine.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/base.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <numbers>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>   // SetConsoleOutputCP
#endif

#include "check.hpp"
#include "embedded/sle-example-custom.layout.hpp"

namespace {

// --------------------------------------------------------------------------
// Rating: `count` stars in a row, the first `value` ones filled with the primary color, the others drawn in
// outline; a click on a star emits `change` with its rank (1 to `count`).
// --------------------------------------------------------------------------
class RatingType final : public sle::WidgetType
{
  public:
    static constexpr float kStar = 20, kGap = 4;   // size of a star and gap between two, in px

    RatingType() : WidgetType("Rating", properties(), {"click", "right-click", "double-click", "change"}) {}

    [[nodiscard]] sle::Vec2 measure(const sle::Widget& w, const sle::MeasureContext&) const override
    {
        const float n = float(count(w)), k = w.box.k;
        return {n > 0 ? (n * kStar + (n - 1) * kGap) * k : 0, kStar * k};
    }

    void draw(const sle::Widget& w, sle::DrawContext& context) const override
    {
        const float k = w.box.k;
        const double value = sle::get(w, "value").number();
        const sle::Color filled = context.named(sle::EngineColor::Primary);
        const sle::Color empty = context.named(sle::EngineColor::Muted);
        for (int i = 0; i < count(w); ++i) {
            const sle::Rect r = star_rect(w, i);
            if (double(i) < value) {
                fill_star(context.painter(), r, filled);
            }
            else {
                outline_star(context.painter(), r, empty, std::max(1.0f, 1.5f * k));
            }
        }
    }

    [[nodiscard]] bool takes_clicks() const override { return true; }

    // The star under the press is kept until the release; `change` if the release is over the Rating, like the
    // click of a Button.
    void press(const sle::Widget& w, sle::PointerContext& context) const override
    {
        context.capture(w, false);
        const float x = context.input().pointer.x;
        for (int i = 0; i < count(w); ++i) {
            const sle::Rect r = star_rect(w, i);
            if (x >= r.x && x < r.right() + kGap * w.box.k) {
                context.state() = i + 1;
                return;
            }
        }
    }

    void release(const sle::Widget& w, const bool over, sle::PointerContext& context) const override
    {
        if (over && !context.state().is_null()) {
            context.emit(w, "change", context.state());
        }
    }

  private:
    // ----------------------------------------------------------------------
    // Common properties (size, margin, flex, color...), and those of a Rating with their own fallback.
    // ----------------------------------------------------------------------
    static std::vector<sle::PropertyDef> properties()
    {
        std::vector<sle::PropertyDef> out = sle::common_properties();
        out.push_back({"value", sle::PropKind::Number, {}, sle::Fallback::Own(sle::Value::Number(0))});
        out.push_back({"count", sle::PropKind::Number, {}, sle::Fallback::Own(sle::Value::Number(5))});
        return out;
    }

    static int count(const sle::Widget& w) { return std::clamp(int(sle::get(w, "count").number()), 0, 10); }

    // Square of star `i`, vertically centered in the rectangle of the node.
    static sle::Rect star_rect(const sle::Widget& w, const int i)
    {
        const float k = w.box.k, size = kStar * k;
        const sle::Rect& r = w.rect;
        return {r.x + float(i) * (kStar + kGap) * k, r.y + (r.h - size) * 0.5f, size, size};
    }

    // Points of a star in `r`: outer ones at even indices, inner ones at odd indices, the first one at the top.
    static std::array<sle::Vec2, 10> star_points(const sle::Rect& r)
    {
        std::array<sle::Vec2, 10> points;
        const sle::Vec2 c{r.x + r.w * 0.5f, r.y + r.h * 0.53f};
        const float outer = r.w * 0.5f, inner = outer * 0.45f;
        for (std::size_t i = 0; i < points.size(); ++i) {
            const double angle = -std::numbers::pi / 2 + double(i) * std::numbers::pi / 5;
            const float radius = i % 2 == 0 ? outer : inner;
            points[i] = {c.x + radius * float(std::cos(angle)), c.y + radius * float(std::sin(angle))};
        }
        return points;
    }

    // Filled star: the inner pentagon and the five points, all convex (ImGui only fills convex shapes).
    static void fill_star(sle::Painter& painter, const sle::Rect& r, const sle::Color color)
    {
        const auto p = star_points(r);
        std::array<sle::PathCmd, 6> pentagon;
        for (std::size_t i = 0; i < 5; ++i) {
            pentagon[i] = {i == 0 ? sle::PathCmd::Kind::Move : sle::PathCmd::Kind::Line, p[2 * i + 1], {}, {}};
            const std::array<sle::PathCmd, 4> tip = {{
                {sle::PathCmd::Kind::Move, p[(2 * i + 9) % 10], {}, {}},
                {sle::PathCmd::Kind::Line, p[2 * i], {}, {}},
                {sle::PathCmd::Kind::Line, p[2 * i + 1], {}, {}},
                {sle::PathCmd::Kind::Close, {}, {}, {}},
            }};
            painter.path(tip, {color}, {});
        }
        pentagon[5] = {sle::PathCmd::Kind::Close, {}, {}, {}};
        painter.path(pentagon, {color}, {});
    }

    static void outline_star(sle::Painter& painter, const sle::Rect& r, const sle::Color color, const float width)
    {
        const auto p = star_points(r);
        std::array<sle::PathCmd, 11> cmds;
        for (std::size_t i = 0; i < p.size(); ++i) {
            cmds[i] = {i == 0 ? sle::PathCmd::Kind::Move : sle::PathCmd::Kind::Line, p[i], {}, {}};
        }
        cmds[10] = {sle::PathCmd::Kind::Close, {}, {}, {}};
        painter.path(cmds, {}, {color, width});
    }
};

}   // namespace

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW,
                   {
                       .title = std::string("SimpleLayout custom widget ") + (is_sdl ? "(SDL)" : "(GLFW)"),
                       .width = 480,
                       .height = 320,
                   });
    engine.debug_tools(true);   // F1: ID stack of ImGui
    engine.add_type(std::make_unique<RatingType>());

    nlohmann::json data = {{"coffee", 4}, {"service", 2}, {"noise", 7}};

    engine.on("rate", [&data](const std::string& name, const int value) {
        fmt::println("{} = {}", name, value);
        data[name] = value;
    });

    if (!engine.load_text(kLayout, data, "sle-example-custom.layout")) {
        for (const auto& d : engine.diagnostics()) {
            fmt::println(stderr, "{}", d.to_string());
        }
        return EXIT_FAILURE;
    }

    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
