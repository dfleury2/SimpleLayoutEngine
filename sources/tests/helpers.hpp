#pragma once

// Helpers of the unit tests of the stages (program, loader, builder, renderer): host registrations, loading of
// a single file, painter that counts the rectangles. SIMPLE_LAYOUT_FONT_DIR is defined by CMake.
#include <sle/internal/assets.hpp>
#include <sle/internal/builder.hpp>
#include <sle/internal/parser.hpp>
#include <sle/internal/program.hpp>
#include <sle/internal/renderer.hpp>

#include <sle/engine.hpp>
#include <sle/painter.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace sle::test {

// --------------------------------------------------------------------------
class NullPainter final : public Painter
{
  public:
    int rects = 0;
    std::vector<std::string> texts;   // in drawing order

    void rect(const Rect&, const Fill&, const Stroke&, const Corners&) override { ++rects; }
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke&) override {}
    void text(Vec2, const Font&, Color, std::string_view s) override { texts.emplace_back(s); }
    void image(const ImageFile&, const ImageFill&) override {}
    void push_clip(const Rect&) override {}
    void pop_clip() override {}
};

// --------------------------------------------------------------------------
// Host registrations, like those of Engine::Impl.
// --------------------------------------------------------------------------
struct Host
{
    Assets assets;   // without font or icon, `ui` added by make_host()
    Actions actions;
};

// --------------------------------------------------------------------------
inline Host make_host()
{
    Host r;
    r.assets.colors.border = Color::rgb(0x808080);
    r.actions["play"] = make_action([] {});
    r.actions["pick"] = make_action([](const std::string&) {});
    r.actions["select"] = make_action([](int) {});
    r.actions["rename"] = make_action([](const std::string&) {});
    r.actions["volume"] = make_action([](int, float) {});
    r.actions["mute"] = make_action([](bool) {});
    r.actions["level"] = make_action([](unsigned char) {});
    // A family is required by the layout, even without text.
    (void)r.assets.load_font(FontFile::load(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf"), {.family = "ui"});
    return r;
}

// --------------------------------------------------------------------------
inline std::string errors(const std::vector<Diagnostic>& diagnostics)
{
    std::string s;
    for (const auto& d : diagnostics) {
        s += d.to_string() + "\n";
    }
    return s;
}

// --------------------------------------------------------------------------
// Parsing of a single file, "t.layout".
// --------------------------------------------------------------------------
inline std::vector<ast::Document> parse(const std::string& source, std::vector<Diagnostic>& diagnostics)
{
    std::vector<ast::Document> docs(1);
    if (!parse_document(source, "t.layout", docs[0], diagnostics)) {
        docs.clear();
    }
    return docs;
}

// --------------------------------------------------------------------------
// Parsing then loading of a single file, like a new Engine.
// --------------------------------------------------------------------------
struct Loaded
{
    bool ok = false;
    Program program;
    std::vector<Diagnostic> diagnostics;

    [[nodiscard]] std::string errors() const { return test::errors(diagnostics); }
};

// --------------------------------------------------------------------------
inline Loaded load(const std::string& source, const Host& host, const StrictData& data = {})
{
    Loaded l;
    const auto docs = parse(source, l.diagnostics);
    if (docs.empty()) {
        return l;
    }
    l.ok = load_program(docs, host.assets, host.actions, builtin_registry(), data, l.program, l.diagnostics);
    return l;
}

// --------------------------------------------------------------------------
// Tree of the root `id` of a loaded program, built without data, linked, then laid out in `area` (Widget::box and
// Widget::rect), floating nodes included.
// --------------------------------------------------------------------------
inline Widget laid_out(const Loaded& l, const Host& host, const std::string& id, const Rect& area, RuntimeLog& log)
{
    Widget root = build_tree(l.program, l.program.nodes.at(id), nlohmann::json::object(), log);
    link_parents(root);
    const DrawOptions options;
    layout_tree(root, area, FrameContext{host.assets, options, log});
    return root;
}

}   // namespace sle::test
