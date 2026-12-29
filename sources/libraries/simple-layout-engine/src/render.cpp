#include <sle/internal/background.hpp>
#include <sle/internal/builder.hpp>
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/image_layout.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/renderer.hpp>
#include <sle/internal/rich_text.hpp>
#include <sle/internal/schema.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <vector>

namespace sle {

namespace {

// Half of a length: to center.
constexpr float kHalf = 0.5f;

// Sides of a margin, a padding or a border (Box::Side).
constexpr std::size_t kSideCount = 4;

// Depth of the nodes drawn above the tree: Dialog and Overlay, then menus and the tooltip.
constexpr int kFloatingDepth = 1;
constexpr int kPopupDepth = 2;

// Icons are drawn on a grid of 24 × 24.
constexpr float kIconGrid = 24;

// Strokes of the icon and of the chevron of a menu row, in px; chevron placed a quarter of its size from the edge.
constexpr float kMenuIconStroke = 2;
constexpr float kMenuChevronStroke = 1.5f;
constexpr float kMenuChevronMargin = 0.25f;

// Check mark of a menu row, in its square of the font size: stroke in px, then its three points as fractions of the
// square (start, bottom, end).
constexpr float kMenuCheckStroke = 1.5f;
constexpr Vec2 kMenuCheckStart{
    .x = 0.2f,
    .y = 0.52f,
};
constexpr Vec2 kMenuCheckBottom{
    .x = 0.42f,
    .y = 0.74f,
};
constexpr Vec2 kMenuCheckEnd{
    .x = 0.82f,
    .y = 0.28f,
};

// Thumb of a scroll bar: inset from the bar, rounding, in px.
constexpr float kScrollThumbInset = 2;
constexpr float kScrollThumbRounding = 4;

// --------------------------------------------------------------------------
// Child laid out in the flow of its parent: visible, and not a sub-item of a TreeItem, which is a row of the Tree.
// --------------------------------------------------------------------------
bool in_flow(const Widget& child)
{
    return child.box.visible && child.type != "TreeItem";
}

// --------------------------------------------------------------------------
// `value` kept between `low` and `high`; `low` wins if the bounds cross.
// --------------------------------------------------------------------------
float clamp_between(const float value, const float low, const float high)
{
    return std::max(low, std::min(value, high));
}

// --------------------------------------------------------------------------
// Output without effect, for layout only.
// --------------------------------------------------------------------------
class NullPainter final : public Painter
{
  public:
    void rect(const Rect&, const Fill&, const Stroke&, const Corners&) override {}
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd>, const Fill&, const Stroke&) override {}
    void text(Vec2, const Font&, Color, std::string_view) override {}
    void image(const ImageFile&, const ImageFill&) override {}
    void push_clip(const Rect&) override {}
    void pop_clip() override {}
};

// --------------------------------------------------------------------------
// Nodes with a background, a border, a padding, a rounding and a gap: those whose type accepts a background
// (containers, Button, Overlay, Dialog, and the types of the host that want them).
// --------------------------------------------------------------------------
bool has_decor(const Widget& widget)
{
    return widget.widget_type().accepts(Property::background_color);
}

// --------------------------------------------------------------------------
// Name of a face in the diagnostics: "bold", "italic", "bold italic".
// --------------------------------------------------------------------------
std::string face_name(const FontWeight weight, const FontStyle style)
{
    const bool bold = weight == FontWeight::Bold;
    const bool italic = style == FontStyle::Italic;
    if (bold && italic) {
        return "bold italic";
    }
    if (bold) {
        return "bold";
    }
    if (italic) {
        return "italic";
    }

    return "regular";
}

// --------------------------------------------------------------------------
Box::Align align_of(const std::string& keyword)
{
    if (keyword == Keyword::start) {
        return Box::Align::Start;
    }
    if (keyword == Keyword::center) {
        return Box::Align::Center;
    }
    if (keyword == Keyword::end) {
        return Box::Align::End;
    }

    return Box::Align::Stretch;
}

// --------------------------------------------------------------------------
Box::Justify justify_of(const std::string& keyword)
{
    if (keyword == Keyword::center) {
        return Box::Justify::Center;
    }
    if (keyword == Keyword::end) {
        return Box::Justify::End;
    }
    if (keyword == Keyword::space_between) {
        return Box::Justify::SpaceBetween;
    }

    return Box::Justify::Start;
}

// --------------------------------------------------------------------------
Box::TextAlign text_align_of(const std::string& keyword)
{
    if (keyword == Keyword::center) {
        return Box::TextAlign::Center;
    }
    if (keyword == Keyword::right) {
        return Box::TextAlign::Right;
    }

    return Box::TextAlign::Left;
}

// --------------------------------------------------------------------------
// Virtual root of a draw: that of the engine, with its default font and its colors.
// --------------------------------------------------------------------------
Widget engine_virtual_root(const Assets& assets)
{
    Widget root = default_virtual_root();
    root.props[Property::font_name] = Value::Symbol(assets.default_family);
    root.props[Property::font_size] = Value::Px(assets.default_font_size);
    root.props[Property::color] = Value::Color(assets.color(EngineColor::Foreground));
    root.props[Property::box_color] = Value::Color(assets.color(EngineColor::Primary));
    root.props[Property::title_background] = Value::Color(assets.color(EngineColor::Control));

    return root;
}

}   // namespace

// --------------------------------------------------------------------------
Renderer::Renderer(const FrameContext& frame, Painter& painter, std::vector<LayoutBox>& boxes)
    : assets_(frame.assets), virtual_root_(engine_virtual_root(frame.assets)), virtual_root_scope_(virtual_root_),
      metrics_(frame.assets.fonts), options_(frame.options), log_(frame.log), interaction_(frame.interaction),
      tooltip_style_(frame.tooltip), hovered_(interaction_ ? interaction_->hovered() : std::string()), painter_(painter), boxes_(boxes)
{
}

// --------------------------------------------------------------------------
void Renderer::layout(Widget& root, const Rect& area)
{
    // The root fills exactly the given rectangle.
    resolve_root(root);
    measure(root, area.w, area.h);
    place(root, area);
    place_floating(root, area);
}

// --------------------------------------------------------------------------
Box Renderer::root_box() const
{
    Box parent;
    parent.zoom = 1;
    parent.family = assets_.default_family;
    parent.font_size = assets_.default_font_size;
    parent.weight = FontWeight::Regular;
    parent.style = FontStyle::Normal;
    parent.color = named(EngineColor::Foreground);

    return parent;
}

// --------------------------------------------------------------------------
void Renderer::resolve_root(Widget& root)
{
    // The root that does not write its font or its color inherits them from the virtual root, which has those of the
    // engine (virtual_root_).
    resolve(root, root_box());
}

// --------------------------------------------------------------------------
void Renderer::paint(const Widget& root)
{
    // The tree, its Dialog nodes, then each open Overlay with its own.
    draw(root, 0);
    draw_dialogs(root);
    for (const Widget* overlay : open_overlays(root)) {
        draw(*overlay, kFloatingDepth);
        draw_dialogs(*overlay);
    }

    // Open list of a Combo.
    if (interaction_ && !interaction_->combo().empty()) {
        if (const Widget* combo = find_widget(root, interaction_->combo())) {
            dynamic_cast<const ComboType&>(combo->widget_type()).draw_list(*combo, root.rect, *this);
        }
    }

    draw_menu();
    draw_tooltip(root);
}

// --------------------------------------------------------------------------
void Renderer::draw_menu()
{
    if (!interaction_ || !interaction_->menu()) {
        return;
    }

    // The ContextMenu with the state of its highlighted rows; its px and its font follow the zoom of the node in
    // which it is written.
    const OpenMenu& open = *interaction_->menu();
    const std::vector<std::string> highlighted = open.highlighted_rows();
    Widget menu = open.tree;
    relink_parents(menu);
    apply_states(menu, highlighted, {});
    Box parent = root_box();
    parent.zoom = open.tree.box.zoom;
    resolve(menu, parent);

    // Each menu: the frame of the ContextMenu around it, its rows clipped to its view, its scroll bars.
    for (const MenuPanel& panel : open.layout.panels) {
        menu.rect = panel.rect;
        const LayoutBox& box = boxes_.emplace_back(LayoutBox{
            .path = panel.container->path + "/menu",
            .type = "ContextMenu",
            .source = panel.container->pos.to_string(),
            .rect = panel.rect,
            .scale = menu.box.k,
            .depth = kPopupDepth,
        });
        painter_.begin_node(box);
        draw_background(menu, menu.box.background);
        draw_background_images(menu, menu.rect);

        painter_.push_clip(panel.scroll.view);
        for (const MenuRow& row : panel.rows) {
            const Widget* node = find_widget(menu, row.node->path);
            if (!node) {
                continue;
            }
            const float row_opacity = drawn_dimmed(*node) ? kDisabledOpacity : 1.0f;
            const float opacity = std::exchange(painter_.opacity, row_opacity);
            const bool is_highlighted = std::ranges::find(highlighted, node->path) != highlighted.end();
            draw_menu_row(*node, row.rect, panel, is_highlighted);
            painter_.opacity = opacity;
        }
        painter_.pop_clip();

        Widget bars;
        bars.path = panel.container->path;
        bars.box.k = menu.box.k;
        draw_bars(bars, panel.scroll);
        draw_border(menu);
        painter_.end_node();
    }
}

// --------------------------------------------------------------------------
void Renderer::draw_menu_row(const Widget& row, const Rect& rect, const MenuPanel& panel, const bool highlighted)
{
    const Box& box = row.box;

    // Separator: a line across the row.
    if (row.type == "Separator") {
        const float thickness = output_px(sle::get(row, Property::thickness), box.k);
        painter_.rect(
            {
                .x = rect.x,
                .y = rect.y + (rect.h - thickness) * kHalf,
                .w = rect.w,
                .h = thickness,
            },
            {box.color}, {}, {});
        return;
    }

    // Background of a highlighted row: `border`, unless a :hover of the row writes it.
    const bool own_hover_background = row.state == ast::State::Hover && std::ranges::any_of(row.states, [](const StateProp& property) {
                                          return property.state == ast::State::Hover && is_background_property(property.name);
                                      });
    const Color background = highlighted && !own_hover_background ? named(EngineColor::Border) : box.background;
    if (background.a > 0) {
        painter_.rect(rect, {background}, {}, Corners::all(box.rounding));
    }
    draw_background_images(row, rect);

    // Icon or check mark, in their column.
    const Rect content{
        .x = rect.x + box.padding[Box::Left],
        .y = rect.y,
        .w = std::max(0.0f, rect.w - horizontal_sum(box.padding)),
        .h = rect.h,
    };
    const float k = panel.container->box.k;
    float x = content.x;
    if (panel.icon > 0) {
        const float size = box.font.size;
        const Rect square{
            .x = x,
            .y = content.y + (content.h - size) * kHalf,
            .w = size,
            .h = size,
        };
        if (menu_checkable(row) && sle::get(row, Property::checked).truthy()) {
            // Checked: a check mark in place of the icon.
            const auto point = [&](const Vec2 fraction) {
                return Vec2{
                    .x = square.x + square.w * fraction.x,
                    .y = square.y + square.h * fraction.y,
                };
            };
            const PathCmd check[] = {
                {.kind = PathCmd::Kind::Move, .p = point(kMenuCheckStart)},
                {.kind = PathCmd::Kind::Line, .p = point(kMenuCheckBottom)},
                {.kind = PathCmd::Kind::Line, .p = point(kMenuCheckEnd)},
            };
            painter_.path(check, {},
                          {
                              .color = box.color,
                              .width = kMenuCheckStroke * k,
                              .round_caps = true,
                          });
        }
        else if (const std::string icon = menu_text(row, Property::icon); !icon.empty()) {
            this->icon(icon, square, box.color, kMenuIconStroke);
        }
        x += panel.icon;
    }

    // Text, up to the columns of the shortcut and the chevron.
    const float text_end = content.right() - panel.chevron - panel.shortcut;
    const Rect text_rect{
        .x = x,
        .y = content.y,
        .w = std::max(0.0f, text_end - x),
        .h = content.h,
    };
    draw_text_line(*this, row, text_rect, box.text_align);

    // Shortcut, muted, aligned to the right of its column.
    const Color muted = named(EngineColor::Muted);
    if (const std::string shortcut = menu_text(row, Property::shortcut); !shortcut.empty() && panel.shortcut > 0) {
        const float gap = kMenuShortcutGap * k;
        const Rect shortcut_rect{
            .x = text_end + gap,
            .y = content.y,
            .w = std::max(0.0f, panel.shortcut - gap),
            .h = content.h,
        };
        text_in(box.font, shortcut, shortcut_rect, muted, Box::TextAlign::Right, true);
    }

    // Chevron of a Menu, at the right edge.
    if (row.type == "Menu") {
        const float size = kMenuChevron * k;
        const float left = content.right() - size * kHalf - size * kMenuChevronMargin;
        const float middle = content.y + content.h * kHalf;
        const PathCmd chevron[] = {
            {.kind = PathCmd::Kind::Move, .p = {left, middle - size * kHalf}},
            {.kind = PathCmd::Kind::Line, .p = {left + size * kHalf, middle}},
            {.kind = PathCmd::Kind::Line, .p = {left, middle + size * kHalf}},
        };
        painter_.path(chevron, {},
                      {
                          .color = muted,
                          .width = kMenuChevronStroke * k,
                          .round_caps = true,
                      });
    }
}

// --------------------------------------------------------------------------
void Renderer::draw_tooltip(const Widget& root)
{
    if (!interaction_ || !interaction_->tooltip()) {
        return;
    }
    const Widget* node = find_widget(root, interaction_->tooltip()->path);
    const std::string text = node ? tooltip_text(*node) : std::string();
    if (text.empty()) {
        return;
    }

    // A Tooltip node from its type style, with one Label.
    Widget tip = tooltip_style_ ? *tooltip_style_ : Widget{};
    tip.type = "Tooltip";
    tip.path = "tooltip";
    tip.children.clear();
    Widget& label = tip.children.emplace_back();
    label.type = "Label";
    label.path = "tooltip/0";
    label.pos = tip.pos;
    label.props[Property::text] = Value::String(text);
    if (const Value* spacing = tip.props.find(Property::letter_spacing)) {
        label.props[Property::letter_spacing] = *spacing;
    }

    // Tags of the text, already read with the node; their font and their color are those of the tooltip.
    if (const MarkupText* markup = shown_markup(*node, Property::tooltip)) {
        label.props[Property::markup] = Value::Bool(true);
        label.markups.push_back(*markup);
    }
    link_parents(tip);

    // Its px and its font follow the zoom of the node; at most the size of the root.
    Box parent = root_box();
    parent.zoom = node->box.zoom;
    resolve(tip, parent);
    const Rect& area = root.rect;
    measure(tip, area.w, area.h);
    const float width = std::min(tip.measured_w, area.w);
    const float height = std::min(tip.measured_h, area.h);

    // Under the pointer, above it if it does not fit there and there is more room above; always in the root.
    const Vec2 pointer = interaction_->tooltip()->pointer;
    const float bottom = area.bottom();
    float y = pointer.y + kTooltipOffset * tip.box.k;
    if (y + height > bottom && pointer.y - area.y > bottom - y) {
        y = pointer.y - height;
    }
    place(tip, {
                   .x = clamp_between(pointer.x, area.x, area.right() - width),
                   .y = clamp_between(y, area.y, bottom - height),
                   .w = width,
                   .h = height,
               });
    draw(tip, kPopupDepth);
}

// --------------------------------------------------------------------------
void Renderer::draw_dialogs(const Widget& base)
{
    const auto order = interaction_ ? interaction_->dialog_order() : std::span<const std::string>();
    for (const Widget* dialog : open_dialogs(base, order)) {
        draw(*dialog, kFloatingDepth);
    }
}

// --------------------------------------------------------------------------
const Value& Renderer::value(const Widget& widget, const std::string& name)
{
    static const Value none;
    if (!widget.widget_type().accepts(name)) {
        return none;
    }

    return sle::get(widget, name);
}

// --------------------------------------------------------------------------
float Renderer::number(const Widget& widget, const std::string& name, const float fallback) const
{
    const Value& read = value(widget, name);
    if (!read.is_quantity()) {
        return fallback;
    }

    return float(read.number());
}

// --------------------------------------------------------------------------
std::string Renderer::symbol(const Widget& widget, const std::string& name, std::string fallback) const
{
    const Value& read = value(widget, name);
    if (!read.is<Symbol>() && !read.is<std::string>()) {
        return fallback;
    }

    return read.text();
}

// --------------------------------------------------------------------------
float Renderer::px(const Value& value, const float k) const
{
    if (!value.is_quantity()) {
        return 0;
    }
    if (value.is<Dpx>()) {
        return float(value.number());
    }

    return float(value.number()) * k;
}

// --------------------------------------------------------------------------
Length Renderer::length(const Widget& widget, const std::string& name, const float k) const
{
    const Value& read = value(widget, name);
    if (!read.is_quantity()) {
        return {};
    }
    if (const auto* percent = read.get<Percent>()) {
        return {Length::Kind::Percent, float(percent->value)};
    }

    return {Length::Kind::Px, px(read, k)};
}

// --------------------------------------------------------------------------
Color Renderer::color_of(const Value& value, const ast::Pos& pos, const Color fallback) const
{
    if (const auto* color = value.get<Color>()) {
        return *color;
    }

    // Text: a color of the engine, otherwise `#rrggbb` or `rgb(…)`.
    if (value.is<Symbol>() || value.is<std::string>()) {
        const std::string& text = value.text();
        if (const auto engine = find_engine_color(text)) {
            return named(*engine);
        }
        bool clamped = false;
        if (const auto color = Color::FromString(text, clamped)) {
            if (clamped) {
                log_.warn(pos, fmt::format("rgb(): value out of range, clamped: {}", text));
            }
            return *color;
        }
    }

    if (!value.is_null()) {
        log_.warn(pos, fmt::format("invalid color: {}", value.to_text()));
    }

    return fallback;
}

// --------------------------------------------------------------------------
void Renderer::spacing(const Widget& widget, const std::array<std::string, 4>& sides, const float k, float out[4]) const
{
    for (std::size_t side = 0; side < sides.size(); ++side) {
        out[side] = px(value(widget, sides[side]), k);
    }
}

// --------------------------------------------------------------------------
void Renderer::border(const Widget& widget, Box& box) const
{
    if (!widget.widget_type().accepts(Property::border)) {
        return;
    }

    // Each side: `width color`, the color of the text when it is not written.
    for (std::size_t side = 0; side < Property::border_sides.size(); ++side) {
        const auto items = sle::get(widget, Property::border_sides[side]).items();
        box.border[side] = items.empty() ? 0 : px(items[0], box.k);
        box.border_color[side] = items.size() > 1 ? color_of(items[1], widget.pos, Color{}) : box.color;
    }
}

// --------------------------------------------------------------------------
void Renderer::resolve(Widget& widget, const Box& parent)
{
    // A state may have removed a property since the previous layout.
    Box& box = widget.box;
    box = {};

    // Zoom, scale, visibility; disabled when a node that contains it is.
    const WidgetType& type = widget.widget_type();
    box.zoom = parent.zoom * number(widget, Property::zoom, 1.0f);
    box.k = options_.scale * box.zoom;
    box.visible = value(widget, Property::visible).truthy() || !type.accepts(Property::visible);
    box.enabled = parent.enabled && (value(widget, Property::enabled).truthy() || !type.accepts(Property::enabled));

    // Sizes, flex, spacings, alignments.
    box.width = length(widget, Property::width, box.k);
    box.height = length(widget, Property::height, box.k);
    box.min_w = length(widget, Property::min_width, box.k);
    box.max_w = length(widget, Property::max_width, box.k);
    box.min_h = length(widget, Property::min_height, box.k);
    box.max_h = length(widget, Property::max_height, box.k);
    box.grow = number(widget, Property::flex_grow, 0);
    box.shrink = number(widget, Property::flex_shrink, 0);
    box.basis = length(widget, Property::flex_basis, box.k);
    spacing(widget, Property::margin_sides, box.k, box.margin);
    spacing(widget, Property::padding_sides, box.k, box.padding);
    box.rounding = px(value(widget, Property::rounding), box.k);
    box.gap = px(value(widget, Property::gap), box.k);
    box.align = align_of(symbol(widget, Property::align, Keyword::stretch));
    box.justify = justify_of(symbol(widget, Property::justify, Keyword::start));

    // Inherited: font, color, text alignment. An invalid color: that of the virtual root for the root.
    resolve_font(widget, parent);
    box.color = parent.color;
    if (!inherits_from_parent(widget, Property::color)) {
        const Color fallback = widget.parent() ? Color{} : parent.color;
        box.color = color_of(sle::get(widget, Property::color), widget.pos, fallback);
    }
    box.text_align = parent.text_align;
    if (!inherits_from_parent(widget, Property::text_align)) {
        box.text_align = text_align_of(sle::get(widget, Property::text_align).text());
    }

    // Background and border: written, otherwise the fallback of the type (`control` and `1dpx border` for a Button,
    // `1dpx border` for the frame of a Combo, a Slider or a TextEdit).
    if (has_decor(widget)) {
        box.background = color_of(sle::get(widget, Property::background_color), widget.pos, Colors::Transparent);
        const Value::LayerList images = background_layers(value(widget, Property::background_image));
        box.background_image = std::ranges::any_of(images, [](const Value::Layer& layer) { return !layer.values.front().is_null(); });
    }
    border(widget, box);
    resolve_markup(widget);

    // Icon named by the data, which the host has not registered.
    if (type.accepts(Property::icon)) {
        const std::string& icon = sle::get(widget, Property::icon).text();
        if (!icon.empty() && !assets_.find_icon(icon)) {
            log_.warn(widget.pos, fmt::format("unknown icon: {}", icon));
        }
    }

    // Children and floating nodes.
    for (auto& child : widget.children) {
        resolve(child, box);
    }
    for (auto& floating : widget.floating) {
        resolve(floating, box);
    }

    // A Tab shows its page only when it is chosen, and no other child.
    if (widget.type == "Tab") {
        const Widget* page = widget.checked ? tab_page(widget) : nullptr;
        for (auto& child : widget.children) {
            child.box.visible = child.box.visible && &child == page;
        }
    }

    // A closed TreeItem hides its sub-items.
    if (widget.type == "TreeItem" && !widget.open) {
        for (auto& child : widget.children) {
            child.box.visible = child.box.visible && child.type != "TreeItem";
        }
    }
}

// --------------------------------------------------------------------------
void Renderer::resolve_markup(Widget& widget)
{
    if (widget.markups.empty()) {
        return;
    }

    // Texts that the node shows itself; its tooltip is resolved when it is drawn, with its own font.
    std::vector<const MarkupText*> shown = {shown_markup(widget)};
    if (widget.type == "Combo") {
        for (const std::string& item : combo_items(widget)) {
            shown.push_back(find_markup(widget, item));
        }
    }

    for (MarkupText& markup : widget.markups) {
        if (std::ranges::find(shown, &markup) == shown.end()) {
            continue;
        }

        // Each tag from the text around it: the tag that contains it, already resolved, or the node.
        for (std::size_t index = 0; index < markup.tags.size(); ++index) {
            const auto parent = markup.parents[index];
            resolve_tag(markup.tags[index], parent ? markup.tags[*parent].box : widget.box);
        }
    }
}

// --------------------------------------------------------------------------
void Renderer::resolve_tag(Widget& tag, const Box& around)
{
    Box& box = tag.box;
    box = {};
    box.zoom = around.zoom;
    box.k = around.k;

    // Font and color of the text; an invalid color changes nothing.
    resolve_font(tag, around);
    box.color = around.color;
    if (!inherits_from_parent(tag, Property::color)) {
        box.color = color_of(sle::get(tag, Property::color), tag.pos, around.color);
    }

    // Frame.
    spacing(tag, Property::padding_sides, box.k, box.padding);
    box.rounding = px(value(tag, Property::rounding), box.k);
    box.background = color_of(sle::get(tag, Property::background_color), tag.pos, Colors::Transparent);
    border(tag, box);
}

// --------------------------------------------------------------------------
void Renderer::resolve_font(Widget& widget, const Box& parent)
{
    Box& box = widget.box;
    box.family = parent.family;
    box.font_size = parent.font_size;
    box.font_dpx = parent.font_dpx;
    box.weight = parent.weight;
    box.style = parent.style;

    // Family: a known one, otherwise the default family.
    const bool own_family = !inherits_from_parent(widget, Property::font_name);
    if (own_family) {
        if (const Value& name = sle::get(widget, Property::font_name); name.is<Symbol>() || name.is<std::string>()) {
            box.family = name.text();
        }
        if (!metrics_.has_family(box.family)) {
            log_.warn(widget.pos, fmt::format("unknown font family: {}", box.family));
            box.family = assets_.default_family;
        }
    }

    // Size: > 0 (a zero size makes no sense for measurement or for ImGui); `em` a factor of the inherited size,
    // whose unit is kept.
    if (!inherits_from_parent(widget, Property::font_size)) {
        const Value& size = sle::get(widget, Property::font_size);
        if (size.is_quantity() && !(size.number() > 0)) {
            log_.warn(widget.pos, fmt::format("invalid font size: {}", size.to_text()));
        }
        else if (const auto* em = size.get<Em>()) {
            box.font_size = parent.font_size * float(em->value);
        }
        else if (size.is_quantity()) {
            box.font_size = float(size.number());
            box.font_dpx = size.is<Dpx>();
        }
    }

    // Weight and style.
    const bool own_weight = !inherits_from_parent(widget, Property::font_weight);
    const bool own_style = !inherits_from_parent(widget, Property::font_style);
    if (own_weight) {
        const bool bold = symbol(widget, Property::font_weight, Keyword::regular) == Keyword::bold;
        box.weight = bold ? FontWeight::Bold : FontWeight::Regular;
    }
    if (own_style) {
        const bool italic = symbol(widget, Property::font_style, Keyword::normal) == Keyword::italic;
        box.style = italic ? FontStyle::Italic : FontStyle::Normal;
    }

    // A face that the family does not have: its regular face, with a warning on the node that asks for it.
    const bool asks_face = own_weight || own_style || own_family;
    const bool regular = box.weight == FontWeight::Regular && box.style == FontStyle::Normal;
    if (asks_face && !regular && !metrics_.has_face(box.family, box.weight, box.style)) {
        log_.warn(widget.pos,
                  fmt::format("font family {} has no {} face: regular face used", box.family, face_name(box.weight, box.style)));
    }

    // Font in output pixels: a `dpx` size without scale or zoom.
    const float zoom = box.font_dpx ? 1.0f : box.zoom * options_.scale;
    float size = box.font_size * options_.font_scale * zoom;
    if (options_.round_font_size) {
        size = std::round(size);
    }
    box.font = metrics_.font(box.family, size, box.weight, box.style);
}

// --------------------------------------------------------------------------
std::array<float, 4> Renderer::space(const Box& box) const
{
    if (!options_.border_takes_space) {
        return {};
    }

    return std::to_array(box.border);
}

// --------------------------------------------------------------------------
Vec2 Renderer::measure_flow(Widget& widget, const bool horizontal, const float inner_width, const float inner_height)
{
    // Visible children: sum on the main axis, maximum on the other, margins included.
    float main = 0;
    float cross = 0;
    int count = 0;
    for (auto& child : widget.children) {
        if (!in_flow(child)) {
            continue;
        }
        measure(child, inner_width, inner_height);
        const float width = child.measured_w + horizontal_sum(child.box.margin);
        const float height = child.measured_h + vertical_sum(child.box.margin);
        main += horizontal ? width : height;
        cross = std::max(cross, horizontal ? height : width);
        ++count;
    }

    // Gaps between them.
    if (count > 1) {
        main += widget.box.gap * float(count - 1);
    }

    if (horizontal) {
        return {
            .x = main,
            .y = cross,
        };
    }

    return {
        .x = cross,
        .y = main,
    };
}

// --------------------------------------------------------------------------
Vec2 Renderer::measure_layers(Widget& widget, const float inner_width, const float inner_height)
{
    Vec2 content;
    for (auto& child : widget.children) {
        if (!child.box.visible) {
            continue;
        }
        measure(child, inner_width, inner_height);
        content.x = std::max(content.x, child.measured_w + horizontal_sum(child.box.margin));
        content.y = std::max(content.y, child.measured_h + vertical_sum(child.box.margin));
    }

    return content;
}

// --------------------------------------------------------------------------
Vec2 Renderer::measure_tabs(Widget& tabs, const float inner_width, const float inner_height)
{
    // Bar: the visible tabs side by side, separated by the gap, as tall as the tallest one.
    Vec2 bar;
    int count = 0;
    for (auto& tab : tabs.children) {
        if (tab.type != "Tab" || !tab.box.visible) {
            continue;
        }
        measure(tab, inner_width, inner_height);
        bar.x += tab.measured_w;
        bar.y = std::max(bar.y, tab.measured_h);
        ++count;
    }
    if (count > 1) {
        bar.x += tabs.box.gap * float(count - 1);
    }

    // Largest page of the visible tabs, shown or not, in the space under the bar.
    Vec2 page_size;
    for (auto& tab : tabs.children) {
        Widget* page = tab.type == "Tab" && tab.box.visible ? tab_page(tab) : nullptr;
        if (!page) {
            continue;
        }
        measure(*page, inner_width, inner_height - bar.y);
        page_size.x = std::max(page_size.x, page->measured_w + horizontal_sum(page->box.margin));
        page_size.y = std::max(page_size.y, page->measured_h + vertical_sum(page->box.margin));
    }

    return {
        .x = std::max(bar.x, page_size.x),
        .y = bar.y + page_size.y,
    };
}

// --------------------------------------------------------------------------
Vec2 Renderer::measure_tree(Widget& tree, const float inner_width, const float inner_height)
{
    // Rows one under the other, separated by the gap, as wide as the widest one.
    Vec2 content;
    const std::vector<Widget*> rows = tree_rows(tree);
    for (Widget* row : rows) {
        measure(*row, inner_width, inner_height);
        content.x = std::max(content.x, row->measured_w);
        content.y += row->measured_h;
    }
    if (rows.size() > 1) {
        content.y += tree.box.gap * float(rows.size() - 1);
    }

    return content;
}

// --------------------------------------------------------------------------
Vec2 Renderer::measure_tree_row(Widget& item, const float inner_width, const float inner_height)
{
    // Own content: indentation, arrow, icon and text.
    const Vec2 own = item.widget_type().measure(item, *this);

    // Children of the row after it, in a row, separated by the gap.
    const float before = own.x + item.box.gap;
    const Vec2 children = measure_flow(item, true, std::max(0.0f, inner_width - before), inner_height);
    if (children.x <= 0) {
        return own;
    }

    return {
        .x = before + children.x,
        .y = std::max(own.y, children.y),
    };
}

// --------------------------------------------------------------------------
void Renderer::place_tree(Widget& tree, const Rect& inner)
{
    // Each row across the whole content, from the top, separated by the gap.
    float top = inner.y;
    for (Widget* row : tree_rows(tree)) {
        place(*row, {
                        .x = inner.x,
                        .y = top,
                        .w = inner.w,
                        .h = row->measured_h,
                    });
        top += row->measured_h + tree.box.gap;
    }
}

// --------------------------------------------------------------------------
Renderer::GridCells Renderer::grid_cells(const Widget& grid, const float content_width) const
{
    const int columns = std::max(1, int(number(grid, Property::columns, 1)));

    return {
        .columns = columns,
        .width = (content_width - grid.box.gap * float(columns - 1)) / float(columns),
        .height = px(value(grid, Property::cell_height), grid.box.k),
    };
}

// --------------------------------------------------------------------------
void Renderer::measure(Widget& widget, const float available_width, const float available_height)
{
    // Frame of the content: padding, space of the border, title bar of a Dialog.
    const Box& box = widget.box;
    const std::array<float, 4> border_space = space(box);
    const float title = widget.type == "Dialog" ? DialogType::title_height(widget) : 0;
    const float frame_width = horizontal_sum(box.padding) + horizontal_sum(border_space);
    const float frame_height = vertical_sum(box.padding) + vertical_sum(border_space) + title;

    // Space of the content: the written size, otherwise the available one, frame deducted.
    const auto written_width = box.width.resolve(available_width);
    const auto written_height = box.height.resolve(available_height);
    const float inner_width = written_width.value_or(available_width) - frame_width;
    const float inner_height = written_height.value_or(available_height) - frame_height;

    // Content of the children, by type; the lines of a tooltip are in a column.
    Vec2 content;
    const std::string& type = widget.type;
    if (type == "Row" || type == "Button") {
        content = measure_flow(widget, true, inner_width, inner_height);
    }
    else if (type == "Column" || type == "Tooltip") {
        content = measure_flow(widget, false, inner_width, inner_height);
    }
    else if (type == "Grid") {
        // All the width when it is known; an invisible child takes no cell.
        const float grid_width = std::isfinite(inner_width) ? inner_width : 0;
        const GridCells cells = grid_cells(widget, grid_width);
        int count = 0;
        for (auto& child : widget.children) {
            if (!child.box.visible) {
                continue;
            }
            measure(child, cells.width - horizontal_sum(child.box.margin), cells.height - vertical_sum(child.box.margin));
            ++count;
        }
        const int rows = (count + cells.columns - 1) / cells.columns;
        content.x = grid_width;
        if (rows > 0) {
            content.y = float(rows) * cells.height + float(rows - 1) * box.gap;
        }
    }
    else if (type == "Scroll") {
        // Without constraint on a scrolling axis.
        const auto [scroll_x, scroll_y] = scroll_axes(widget);
        const float width = scroll_x ? kInf : inner_width;
        const float height = scroll_y ? kInf : inner_height;
        content = measure_layers(widget, width, height);
    }
    else if (type == "Stack" || type == "Dialog") {
        content = measure_layers(widget, inner_width, inner_height);
    }
    else if (type == "Tabs") {
        content = measure_tabs(widget, inner_width, inner_height);
    }
    else if (type == "Tree") {
        content = measure_tree(widget, inner_width, inner_height);
    }
    else if (type == "TreeItem") {
        content = measure_tree_row(widget, inner_width, inner_height);
    }

    // Content of the type itself: text, icon, box of a Toggle, title of a Dialog...
    Vec2 own = widget.widget_type().measure(widget, *this);
    if (type == "Image") {
        own = proportional_size(own, written_width, written_height);
    }
    content.x = std::max(content.x, own.x);
    content.y = std::max(content.y, own.y);

    // Written size, otherwise that of the content and its frame, within the bounds.
    const float width = written_width.value_or(content.x + frame_width);
    const float height = written_height.value_or(content.y + frame_height);
    widget.measured_w =
        clamp_between(width, box.min_w.resolve(available_width).value_or(0), box.max_w.resolve(available_width).value_or(kInf));
    widget.measured_h =
        clamp_between(height, box.min_h.resolve(available_height).value_or(0), box.max_h.resolve(available_height).value_or(kInf));
}

// --------------------------------------------------------------------------
void Renderer::place_splitters(std::vector<FlexItem>& items, const Axis axis, const float rest)
{
    const auto is_splitter = [](const FlexItem& item) { return item.widget.type == "Splitter"; };
    for (std::size_t index = 0; index < items.size(); ++index) {
        if (!is_splitter(items[index])) {
            continue;
        }

        // Between two nodes that are not Splitter nodes.
        FlexItem* before = index > 0 && !is_splitter(items[index - 1]) ? &items[index - 1] : nullptr;
        FlexItem* after = index + 1 < items.size() && !is_splitter(items[index + 1]) ? &items[index + 1] : nullptr;
        if (!before || !after) {
            continue;
        }

        // Resized node; room: the free space and what the other growing nodes can give up.
        const bool next = before->grow > 0 && after->grow <= 0;
        const FlexItem& target = next ? *after : *before;
        float room = rest;
        for (const auto& item : items) {
            if (&item == &target || item.grow <= 0) {
                continue;
            }
            const float floor = item.shrink > 0 ? item.min : clamp_between(item.base, item.min, item.max);
            room += std::max(0.0f, item.target - floor);
        }

        const float largest = target.target + std::max(0.0f, room);
        items[index].widget.split = SplitInfo{
            .axis = axis,
            .target = target.widget.path,
            .size = target.target,
            .min = std::min(target.min, target.target),
            .max = std::max(target.target, std::min(target.max, largest)),
            .direction = next ? -1.0f : 1.0f,
        };
    }
}

// --------------------------------------------------------------------------
FlexItem Renderer::flex_item(Widget& child, const bool horizontal, const float inner_main) const
{
    const Box& box = child.box;
    FlexItem item{.widget = child};

    // Hypothetical size: the basis, otherwise the written size, otherwise the measured one.
    const auto basis = box.basis.resolve(inner_main);
    const auto written = (horizontal ? box.width : box.height).resolve(inner_main);
    const float measured = horizontal ? child.measured_w : child.measured_h;
    item.base = basis.value_or(written.value_or(measured));
    item.min = (horizontal ? box.min_w : box.min_h).resolve(inner_main).value_or(0);
    item.max = (horizontal ? box.max_w : box.max_h).resolve(inner_main).value_or(kInf);

    // Margins on the main axis and the cross axis.
    if (horizontal) {
        item.margin_start = box.margin[Box::Left];
        item.margin_end = box.margin[Box::Right];
        item.margin_cross_start = box.margin[Box::Top];
        item.margin_cross_end = box.margin[Box::Bottom];
    }
    else {
        item.margin_start = box.margin[Box::Top];
        item.margin_end = box.margin[Box::Bottom];
        item.margin_cross_start = box.margin[Box::Left];
        item.margin_cross_end = box.margin[Box::Right];
    }
    item.grow = box.grow;
    item.shrink = box.shrink;

    // Size chosen by a Splitter: it no longer grows, and gives way if space is short.
    if (interaction_) {
        if (const auto size = interaction_->split_size(child, horizontal ? Axis::X : Axis::Y)) {
            item.base = *size;
            item.grow = 0;
            item.shrink = std::max(item.shrink, 1.0f);
        }
    }
    item.target = clamp_between(item.base, item.min, item.max);

    return item;
}

// --------------------------------------------------------------------------
void Renderer::place_flow(Widget& widget, const Rect& inner, const bool horizontal, const Box::Align align, const Box::Justify justify)
{
    const float inner_main = horizontal ? inner.w : inner.h;
    const float inner_cross = horizontal ? inner.h : inner.w;

    // Items of the visible children.
    std::vector<FlexItem> items;
    for (auto& child : widget.children) {
        if (child.type == "TreeItem") {
            continue;
        }
        if (!child.box.visible) {
            child.rect = {};
            continue;
        }
        items.push_back(flex_item(child, horizontal, inner_main));
    }
    if (items.empty()) {
        return;
    }

    // Lengths grown or shrunk to the space, gaps deducted.
    const float gaps = widget.box.gap * float(items.size() - 1);
    resolve_flexible_lengths(items, inner_main - gaps);

    // Remaining space: room of the Splitter nodes, then justify.
    float total = gaps;
    for (const auto& item : items) {
        total += item.target + item.margins();
    }
    place_splitters(items, horizontal ? Axis::X : Axis::Y, inner_main - total);
    const JustifySpacing spacing = justify_spacing(justify, std::max(0.0f, inner_main - total), items.size());
    float cursor = (horizontal ? inner.x : inner.y) + spacing.start;

    for (auto& item : items) {
        // Size on the cross axis: written, otherwise all the space when stretched (always for a Splitter),
        // otherwise the measured one; within the bounds.
        const Box& box = item.widget.box;
        const float available_cross = inner_cross - item.margin_cross_start - item.margin_cross_end;
        const float cross_min = (horizontal ? box.min_h : box.min_w).resolve(inner_cross).value_or(0);
        const float cross_max = (horizontal ? box.max_h : box.max_w).resolve(inner_cross).value_or(kInf);
        const auto written_cross = (horizontal ? box.height : box.width).resolve(inner_cross);
        const bool stretched = align == Box::Align::Stretch || item.widget.type == "Splitter";
        float cross = horizontal ? item.widget.measured_h : item.widget.measured_w;
        if (written_cross) {
            cross = *written_cross;
        }
        else if (stretched) {
            cross = available_cross;
        }
        cross = clamp_between(cross, cross_min, cross_max);

        // Position on the cross axis by `align`.
        float cross_position = (horizontal ? inner.y : inner.x) + item.margin_cross_start;
        if (align == Box::Align::Center) {
            cross_position += (available_cross - cross) * kHalf;
        }
        else if (align == Box::Align::End) {
            cross_position += available_cross - cross;
        }

        // Rectangle, then the next position on the main axis.
        cursor += item.margin_start;
        if (horizontal) {
            place(item.widget, {
                                   .x = cursor,
                                   .y = cross_position,
                                   .w = item.target,
                                   .h = cross,
                               });
        }
        else {
            place(item.widget, {
                                   .x = cross_position,
                                   .y = cursor,
                                   .w = cross,
                                   .h = item.target,
                               });
        }
        cursor += item.target + item.margin_end + widget.box.gap + spacing.between;
    }
}

// --------------------------------------------------------------------------
std::pair<bool, bool> Renderer::scroll_axes(const Widget& widget) const
{
    const std::string direction = symbol(widget, Property::direction, Keyword::vertical);

    return {direction != Keyword::vertical, direction != Keyword::horizontal};
}

// --------------------------------------------------------------------------
void Renderer::place_scroll(Widget& widget)
{
    // Padding inside the border, which takes space or not; area inside the border.
    const Box& box = widget.box;
    const Rect& rect = widget.rect;
    std::array<float, kSideCount> padding{};
    for (std::size_t side = 0; side < kSideCount; ++side) {
        padding[side] = options_.border_takes_space ? box.padding[side] : std::max(0.0f, box.padding[side] - box.border[side]);
    }
    const Rect area{
        .x = rect.x + box.border[Box::Left],
        .y = rect.y + box.border[Box::Top],
        .w = std::max(0.0f, rect.w - horizontal_sum(box.border)),
        .h = std::max(0.0f, rect.h - vertical_sum(box.border)),
    };

    // Size of the content on the scrolling axes, then the view and the bars (none for a static output).
    const auto [scroll_x, scroll_y] = scroll_axes(widget);
    Vec2 content;
    for (const auto& child : widget.children) {
        if (!child.box.visible) {
            continue;
        }
        if (scroll_x) {
            content.x = std::max(content.x, child.measured_w + horizontal_sum(child.box.margin) + horizontal_sum(padding));
        }
        if (scroll_y) {
            content.y = std::max(content.y, child.measured_h + vertical_sum(child.box.margin) + vertical_sum(padding));
        }
    }
    const float thickness = interaction_ ? kScrollBarThickness * box.k : kInf;
    const Vec2 position = interaction_ ? interaction_->scroll_position(widget.path) : Vec2{};
    widget.scroll = scroll_layout(area, content, thickness, position);

    // Children moved by the scroll.
    const Rect& view = widget.scroll->view;
    for (auto& child : widget.children) {
        if (!child.box.visible) {
            child.rect = {};
            continue;
        }
        const auto& margin = child.box.margin;
        const float available_width = view.w - horizontal_sum(padding) - horizontal_sum(margin);
        const float available_height = view.h - vertical_sum(padding) - vertical_sum(margin);
        const float scrolled_width = scroll_x ? child.measured_w : 0.0f;
        const float scrolled_height = scroll_y ? child.measured_h : 0.0f;
        place(child, {
                         .x = view.x + padding[Box::Left] + margin[Box::Left] - widget.scroll->position.x,
                         .y = view.y + padding[Box::Top] + margin[Box::Top] - widget.scroll->position.y,
                         .w = std::max({0.0f, available_width, scrolled_width}),
                         .h = std::max({0.0f, available_height, scrolled_height}),
                     });
    }
}

// --------------------------------------------------------------------------
void Renderer::place(Widget& widget, const Rect& rect)
{
    // Content inside the space of the border and the padding.
    widget.rect = rect;
    const Box& box = widget.box;
    const std::array<float, 4> border_space = space(box);
    const Rect inner{
        .x = rect.x + border_space[Box::Left] + box.padding[Box::Left],
        .y = rect.y + border_space[Box::Top] + box.padding[Box::Top],
        .w = rect.w - horizontal_sum(border_space) - horizontal_sum(box.padding),
        .h = rect.h - vertical_sum(border_space) - vertical_sum(box.padding),
    };

    const std::string& type = widget.type;
    if (type == "Row") {
        place_flow(widget, inner, true, box.align, box.justify);
    }
    else if (type == "Column" || type == "Tooltip") {
        place_flow(widget, inner, false, box.align, box.justify);
    }
    else if (type == "Button" && !widget.children.empty()) {
        // Children of a button: in a row, vertically centered, placed according to content-align.
        const bool left = symbol(widget, Property::content_align, Keyword::center) == Keyword::left;
        const auto justify = left ? Box::Justify::Start : Box::Justify::Center;
        place_flow(widget, inner, true, Box::Align::Center, justify);
    }
    else if (type == "Grid") {
        // Each child fills its cell, its margin deducted; an invisible child takes none.
        const GridCells cells = grid_cells(widget, inner.w);
        int cell = 0;
        for (auto& child : widget.children) {
            if (!child.box.visible) {
                child.rect = {};
                continue;
            }
            const auto& margin = child.box.margin;
            const float x = inner.x + float(cell % cells.columns) * (cells.width + box.gap);
            const float y = inner.y + float(cell / cells.columns) * (cells.height + box.gap);
            place(child, {
                             .x = x + margin[Box::Left],
                             .y = y + margin[Box::Top],
                             .w = std::max(0.0f, cells.width - horizontal_sum(margin)),
                             .h = std::max(0.0f, cells.height - vertical_sum(margin)),
                         });
            ++cell;
        }
    }
    else if (type == "Stack") {
        for (auto& child : widget.children) {
            if (!child.box.visible) {
                child.rect = {};
                continue;
            }

            // Measured again in the size the Stack gets, which flex may have changed: its % refer to it.
            measure(child, inner.w, inner.h);

            // Anchored in the area of the Stack, the margin of the child deducted.
            const auto& margin = child.box.margin;
            const Rect area{
                .x = inner.x + margin[Box::Left],
                .y = inner.y + margin[Box::Top],
                .w = inner.w - horizontal_sum(margin),
                .h = inner.h - vertical_sum(margin),
            };
            const Vec2 size{
                .x = child.measured_w,
                .y = child.measured_h,
            };
            const Vec2 position = anchored(child, area, size);
            place(child, {
                             .x = position.x,
                             .y = position.y,
                             .w = size.x,
                             .h = size.y,
                         });
        }
    }
    else if (type == "Scroll") {
        place_scroll(widget);
    }
    else if (type == "Dialog") {
        place_dialog_content(widget, inner);
    }
    else if (type == "Tabs") {
        place_tabs(widget, inner);
    }
    else if (type == "Tree") {
        place_tree(widget, inner);
    }
    else if (type == "TreeItem") {
        // Children of the row after its own content, vertically centered; its sub-items are placed by the Tree.
        const float own = widget.widget_type().measure(widget, *this).x + widget.box.gap;
        const Rect after{
            .x = inner.x + own,
            .y = inner.y,
            .w = std::max(0.0f, inner.w - own),
            .h = inner.h,
        };
        place_flow(widget, after, true, Box::Align::Center, Box::Justify::Start);
    }
}

// --------------------------------------------------------------------------
Vec2 Renderer::anchored(const Widget& child, const Rect& inner, const Vec2 size) const
{
    const Vec2 point = anchor_point(symbol(child, Property::anchor, Keyword::top_left), inner, size);

    return {
        .x = point.x + px(value(child, Property::x), child.box.k),
        .y = point.y + px(value(child, Property::y), child.box.k),
    };
}

// --------------------------------------------------------------------------
void Renderer::place_floating(Widget& widget, const Rect& area)
{
    if (!widget.box.visible) {
        return;
    }

    // Open Dialog and Overlay nodes, a single ContextMenu, then those they contain.
    int context_menus = 0;
    for (auto& floating : widget.floating) {
        const bool visible = floating.box.visible;
        if (visible && floating.type == "Dialog") {
            place_dialog(floating, area);
        }
        else if (visible && floating.type == "Overlay") {
            place_overlay(floating, area);
        }
        else if (visible && floating.type == "ContextMenu" && ++context_menus == 2) {
            log_.warn(floating.pos, "two ContextMenu in the same node: the first one is used");
        }
        place_floating(floating, area);
    }

    // Those of the children.
    for (auto& child : widget.children) {
        place_floating(child, area);
    }
}

// --------------------------------------------------------------------------
void Renderer::place_dialog(Widget& dialog, const Rect& area)
{
    // At its measured size, at most that of the root.
    measure(dialog, area.w, area.h);
    const Vec2 size{
        .x = std::min(dialog.measured_w, area.w),
        .y = std::min(dialog.measured_h, area.h),
    };

    // At its written place moved by the user, always in the root.
    const Vec2 written = anchored(dialog, area, size);
    const Vec2 min{
        .x = area.x,
        .y = area.y,
    };
    const Vec2 max{
        .x = area.right() - size.x,
        .y = area.bottom() - size.y,
    };
    const Vec2 offset = interaction_ ? interaction_->dialog_offset(dialog) : Vec2{};
    const Vec2 position{
        .x = clamp_between(written.x + offset.x, min.x, max.x),
        .y = clamp_between(written.y + offset.y, min.y, max.y),
    };
    place(dialog, {
                      .x = position.x,
                      .y = position.y,
                      .w = size.x,
                      .h = size.y,
                  });

    // Title bar, and its close button (square) when the Dialog handles `close`.
    const float title_height = std::min(DialogType::title_height(dialog), size.y);
    const float close_size = std::min(title_height, size.x);
    const Rect close = has_handler(dialog, "close") ? Rect{position.x + size.x - close_size, position.y, close_size, title_height} : Rect{};
    dialog.dialog = DialogInfo{
        .title = {position.x, position.y, size.x, title_height},
        .close = close,
        .place = written,
        .min = min,
        .max = max,
    };
}

// --------------------------------------------------------------------------
void Renderer::place_dialog_content(Widget& dialog, const Rect& inner)
{
    const float title = DialogType::title_height(dialog);
    std::size_t count = 0;
    for (auto& child : dialog.children) {
        if (!child.box.visible) {
            child.rect = {};
            continue;
        }
        ++count;
        const auto& margin = child.box.margin;
        place(child, {
                         .x = inner.x + margin[Box::Left],
                         .y = inner.y + title + margin[Box::Top],
                         .w = std::max(0.0f, inner.w - horizontal_sum(margin)),
                         .h = std::max(0.0f, inner.h - title - vertical_sum(margin)),
                     });
    }

    if (count > 1) {
        log_.warn(dialog.pos, "Dialog: only one child expected");
    }
}

// --------------------------------------------------------------------------
void Renderer::place_tabs(Widget& tabs, const Rect& inner)
{
    // Height of the bar: that of the tallest visible tab.
    float bar_height = 0;
    for (const auto& tab : tabs.children) {
        if (tab.type == "Tab" && tab.box.visible) {
            bar_height = std::max(bar_height, tab.measured_h);
        }
    }

    // Tabs from the left, separated by the gap; a hidden one has no place.
    float left = inner.x;
    for (auto& tab : tabs.children) {
        if (tab.type != "Tab") {
            continue;
        }
        if (!tab.box.visible) {
            tab.rect = {};
            continue;
        }
        place(tab, {
                       .x = left,
                       .y = inner.y,
                       .w = tab.measured_w,
                       .h = bar_height,
                   });
        left += tab.measured_w + tabs.box.gap;

        // A single page: the other visible children are ignored.
        const auto pages =
            std::ranges::count_if(tab.children, [](const Widget& child) { return sle::get(child, Property::visible).truthy(); });
        if (pages > 1) {
            log_.warn(tab.pos, "Tab: only one child expected");
        }
    }

    // Page of the chosen tab in all the space under the bar, its margin deducted.
    for (auto& tab : tabs.children) {
        Widget* page = tab.type == "Tab" && tab.checked ? tab_page(tab) : nullptr;
        if (!page || !page->box.visible) {
            continue;
        }
        const auto& margin = page->box.margin;
        place(*page, {
                         .x = inner.x + margin[Box::Left],
                         .y = inner.y + bar_height + margin[Box::Top],
                         .w = std::max(0.0f, inner.w - horizontal_sum(margin)),
                         .h = std::max(0.0f, inner.h - bar_height - vertical_sum(margin)),
                     });
    }
}

// --------------------------------------------------------------------------
void Renderer::place_overlay(Widget& overlay, const Rect& area)
{
    overlay.rect = area;
    const Rect inner = content_rect(overlay);

    // Each child centered at its measured size, at most the space inside the padding.
    std::size_t count = 0;
    for (auto& child : overlay.children) {
        if (!child.box.visible) {
            child.rect = {};
            continue;
        }
        ++count;
        measure(child, inner.w, inner.h);
        const auto& margin = child.box.margin;
        const float available_width = std::max(0.0f, inner.w - horizontal_sum(margin));
        const float available_height = std::max(0.0f, inner.h - vertical_sum(margin));
        const float width = std::min(child.measured_w, available_width);
        const float height = std::min(child.measured_h, available_height);
        place(child, {
                         .x = inner.x + margin[Box::Left] + (available_width - width) * kHalf,
                         .y = inner.y + margin[Box::Top] + (available_height - height) * kHalf,
                         .w = width,
                         .h = height,
                     });
    }

    if (count > 1) {
        log_.warn(overlay.pos, "Overlay: only one child expected");
    }
}

// --------------------------------------------------------------------------
void Renderer::draw_background(const Widget& widget, const Color color)
{
    if (color.visible()) {
        painter_.rect(widget.rect, {color}, {}, Corners::all(widget.box.rounding));
    }
}

// --------------------------------------------------------------------------
void Renderer::draw_background_images(const Widget& widget, const Rect& rect)
{
    if (!widget.box.background_image) {
        return;
    }

    // Lists of the properties that go with the images.
    const auto layers = [&](const std::string& name) { return background_layers(value(widget, name)); };
    const Value::LayerList images = layers(Property::background_image);
    const Value::LayerList positions_x = layers(Property::background_position_x);
    const Value::LayerList positions_y = layers(Property::background_position_y);
    const Value::LayerList sizes = layers(Property::background_size);
    const Value::LayerList repeats = layers(Property::background_repeat);
    const Value::LayerList origins = layers(Property::background_origin);

    // Inside of the padding, for `content-box`.
    const Box& box = widget.box;
    const Rect content{
        .x = rect.x + box.padding[Box::Left],
        .y = rect.y + box.padding[Box::Top],
        .w = std::max(0.0f, rect.w - horizontal_sum(box.padding)),
        .h = std::max(0.0f, rect.h - vertical_sum(box.padding)),
    };

    // From the back, the last one, to the front.
    for (std::size_t index = images.size(); index-- > 0;) {
        const ImagePtr image = this->image(widget, images[index].values.front());
        if (!image) {
            continue;
        }

        // Size and place of one copy in its area.
        const Rect& area = background_layer_of(origins, index).front().text() == Keyword::content_box ? content : rect;
        const Vec2 natural{
            .x = float(image->width()) * box.k,
            .y = float(image->height()) * box.k,
        };
        const Vec2 size = background_size(background_layer_of(sizes, index), natural, {.x = area.w, .y = area.h}, box.k);
        const AxisPosition horizontal = axis_position(background_layer_of(positions_x, index), box.k);
        const AxisPosition vertical = axis_position(background_layer_of(positions_y, index), box.k);

        // Copies up to the edges of the node.
        const std::string& repeat = background_layer_of(repeats, index).front().text();
        painter_.image(*image, {
                                   .copy =
                                       {
                                           .x = horizontal.place(area.x, area.w, size.x),
                                           .y = vertical.place(area.y, area.h, size.y),
                                           .w = size.x,
                                           .h = size.y,
                                       },
                                   .repeat_x = repeat != Keyword::repeat_y && repeat != Keyword::no_repeat,
                                   .repeat_y = repeat != Keyword::repeat_x && repeat != Keyword::no_repeat,
                                   .area = rect,
                                   .corners = Corners::all(box.rounding),
                                   .opacity = 1,
                               });
    }
}

// --------------------------------------------------------------------------
ImagePtr Renderer::image(const Widget& widget, const Value& value) const
{
    if (const auto* file = value.get<ImagePtr>()) {
        return *file;
    }
    if (!value.is<Symbol>() && !value.is<std::string>()) {
        return {};
    }

    // Name of an image of the host.
    ImagePtr image = assets_.find_image(value.text());
    if (!image) {
        log_.warn(widget.pos, unknown_image(value.text()));
    }

    return image;
}

// --------------------------------------------------------------------------
void Renderer::draw_border(const Widget& widget, const std::optional<Color> color)
{
    const Box& box = widget.box;
    FrameBorder border{
        .widths = std::to_array(box.border),
        .colors = std::to_array(box.border_color),
        .rounding = box.rounding,
    };
    if (color) {
        border.colors.fill(*color);
    }

    stroke_border(painter_, widget.rect, border);
}

// --------------------------------------------------------------------------
void Renderer::icon(const std::string& name, const Rect& rect, const Color color, const float stroke)
{
    const IconDef* definition = assets_.find_icon(name);
    if (!definition) {
        return;
    }

    // Shapes of the icon moved from its grid to `rect`, filled or stroked.
    const float k = rect.w / kIconGrid;
    const auto transform = [&](const Vec2 point) {
        return Vec2{
            .x = rect.x + point.x * k,
            .y = rect.y + point.y * k,
        };
    };
    for (const auto& shape : *definition) {
        std::vector<PathCmd> commands = shape.path;
        for (auto& command : commands) {
            command.p = transform(command.p);
            command.c1 = transform(command.c1);
            command.c2 = transform(command.c2);
        }
        if (shape.fill) {
            painter_.path(commands, {color}, {});
        }
        else {
            painter_.path(commands, {},
                          {
                              .color = color,
                              .width = std::max(1.0f, stroke * k),
                          });
        }
    }
}

// --------------------------------------------------------------------------
void Renderer::text_in(const Font& font, const std::string& text, const Rect& rect, const Color color, const Box::TextAlign align,
                       const bool ellipsis)
{
    if (text.empty()) {
        return;
    }

    // Truncated text; an `auto` width is computed again from the rectangle.
    const std::string shown = ellipsis ? metrics_.truncate(font, text, rect.w + kTruncateTolerance) : text;
    const float text_width = metrics_.width(font, shown);
    const float x = rect.x + align_offset(align, rect.w - text_width);
    const float top = rect.y + (rect.h - font.size) * kHalf;

    // Clipped to the rectangle when it is not truncated.
    if (!ellipsis) {
        painter_.push_clip(rect);
    }
    painter_.text({x, top + metrics_.ascent(font)}, font, color, shown);
    if (!ellipsis) {
        painter_.pop_clip();
    }
}

// --------------------------------------------------------------------------
const Interaction& Renderer::interaction() const
{
    if (!interaction_) {
        throw std::logic_error("Renderer::interaction: static output");
    }

    return *interaction_;
}

// --------------------------------------------------------------------------
void Renderer::draw_bars(const Widget& widget, const ScrollLayout& layout)
{
    if (!interaction_) {
        return;
    }

    // Thumb of each visible bar, inset; darker while it is dragged or hovered.
    const float inset = kScrollThumbInset * widget.box.k;
    for (const Axis axis : {Axis::X, Axis::Y}) {
        const ScrollBar& bar = layout.bar(axis);
        if (!bar.visible) {
            continue;
        }
        const Rect thumb{
            .x = bar.thumb.x + inset,
            .y = bar.thumb.y + inset,
            .w = std::max(0.0f, bar.thumb.w - 2 * inset),
            .h = std::max(0.0f, bar.thumb.h - 2 * inset),
        };
        const EngineColor color = interaction_->bar_active(widget.path, axis) ? EngineColor::Muted : EngineColor::Border;
        painter_.rect(thumb, {named(color)}, {}, Corners::all(kScrollThumbRounding * widget.box.k));
    }
}

// --------------------------------------------------------------------------
void Renderer::draw(const Widget& widget, const int depth)
{
    if (!widget.box.visible) {
        return;
    }

    // Its box, and its opacity when it is disabled.
    const LayoutBox& box = boxes_.emplace_back(LayoutBox{
        .path = widget.path,
        .type = widget.type,
        .source = widget.pos.to_string(),
        .rect = widget.rect,
        .scale = widget.box.k,
        .depth = depth,
        .handlers = {widget.handlers.begin(), widget.handlers.end()},
    });
    painter_.begin_node(box);
    const float dimmed = drawn_dimmed(widget) ? kDisabledOpacity : 1.0f;
    const float opacity = std::exchange(painter_.opacity, dimmed);

    // Decor, unless the type draws it, then the type itself.
    const WidgetType& type = widget.widget_type();
    if (!type.draws_decor()) {
        if (has_decor(widget)) {
            draw_background(widget, widget.box.background);
            draw_background_images(widget, widget.rect);
        }
        draw_border(widget);
    }
    type.draw(widget, *this);

    // Children, clipped to the view of a Scroll, then its bars.
    if (widget.scroll) {
        painter_.push_clip(widget.scroll->view);
    }
    for (const auto& child : widget.children) {
        draw(child, depth + 1);
    }
    if (widget.scroll) {
        painter_.pop_clip();
        draw_bars(widget, *widget.scroll);
    }

    painter_.opacity = opacity;
    painter_.end_node();
}

// --------------------------------------------------------------------------
bool drawn_dimmed(const Widget& widget)
{
    if (widget.box.enabled) {
        return false;
    }

    // Outermost disabled node that contains it.
    const Widget* outer = &widget;
    while (outer->parent() && !outer->parent()->box.enabled) {
        outer = outer->parent();
    }

    return std::ranges::none_of(outer->states, [](const StateProp& property) { return property.state == ast::State::Disabled; });
}

// --------------------------------------------------------------------------
bool inherits_from_parent(const Widget& widget, const std::string& name)
{
    if (!widget.widget_type().accepts(name)) {
        return true;
    }
    const Widget* parent = widget.parent();

    return parent && parent->widget_type().accepts(name) && &sle::get(widget, name) == &sle::get(*parent, name);
}

// --------------------------------------------------------------------------
void resolve_flexible_lengths(std::span<FlexItem> items, const float available)
{
    // Free space with the hypothetical sizes: the items grow when there is some, shrink otherwise.
    float used = 0;
    for (const auto& item : items) {
        used += item.target + item.margins();
    }
    const float free = available - used;
    const bool growing = free > 0;

    // Items that do not flex frozen from the start.
    for (auto& item : items) {
        const float factor = growing ? item.grow : item.shrink;
        item.frozen = factor <= 0 || free == 0;
    }

    // Each round freezes at least one item: as many rounds as items are enough.
    const auto scaled_factor = [&](const FlexItem& item) { return growing ? item.grow : item.shrink * item.base; };
    for (std::size_t round = 0; round < items.size(); ++round) {
        if (std::ranges::all_of(items, &FlexItem::frozen)) {
            break;
        }

        // Space left by the frozen items and the bases of the others, and the sum of the factors of the latter.
        float remaining = available;
        float factors = 0;
        for (const auto& item : items) {
            const float size = item.frozen ? item.target : item.base;
            remaining -= item.margins() + size;
            if (!item.frozen) {
                factors += scaled_factor(item);
            }
        }

        // Share of each unfrozen item, bounded; violation: total of the corrections made by the bounds.
        float violation = 0;
        for (auto& item : items) {
            if (item.frozen) {
                continue;
            }
            const float share = factors > 0 ? scaled_factor(item) / factors : 0;
            const float unbounded = item.base + remaining * share;
            item.target = clamp_between(unbounded, item.min, item.max);
            violation += item.target - unbounded;
        }

        // Frozen: all of them without violation, otherwise those held by the bound of its direction.
        for (auto& item : items) {
            const bool at_min = violation > 0 && item.target == item.min;
            const bool at_max = violation < 0 && item.target == item.max;
            if (!item.frozen && (violation == 0 || at_min || at_max)) {
                item.frozen = true;
            }
        }
    }
}

// --------------------------------------------------------------------------
JustifySpacing justify_spacing(const Box::Justify justify, const float rest, const std::size_t count)
{
    switch (justify) {
        case Box::Justify::Center:
            return {.start = rest * kHalf};
        case Box::Justify::End:
            return {.start = rest};
        case Box::Justify::SpaceBetween:
            if (count > 1) {
                return {.between = rest / float(count - 1)};
            }
            break;
        case Box::Justify::Start:
            break;
    }

    return {};
}

// --------------------------------------------------------------------------
Vec2 anchor_point(const std::string& anchor, const Rect& inner, const Vec2 size)
{
    // Horizontally: on the right, centered for top, center and bottom, otherwise on the left.
    Vec2 point{
        .x = inner.x,
        .y = inner.y,
    };
    if (anchor.find(Keyword::right) != std::string::npos) {
        point.x = inner.right() - size.x;
    }
    else if (anchor == Keyword::top || anchor == Keyword::center || anchor == Keyword::bottom) {
        point.x = inner.x + (inner.w - size.x) * kHalf;
    }

    // Vertically: at the bottom, centered for left, center and right, otherwise at the top.
    if (anchor.find(Keyword::bottom) != std::string::npos) {
        point.y = inner.bottom() - size.y;
    }
    else if (anchor == Keyword::left || anchor == Keyword::center || anchor == Keyword::right) {
        point.y = inner.y + (inner.h - size.y) * kHalf;
    }

    return point;
}

// --------------------------------------------------------------------------
void layout_tree(Widget& root, const Rect& area, const FrameContext& frame)
{
    NullPainter painter;
    std::vector<LayoutBox> boxes;
    Renderer(frame, painter, boxes).layout(root, area);
}

// --------------------------------------------------------------------------
void draw_tree(Widget& root, const FrameContext& frame, Painter& painter, std::vector<LayoutBox>& boxes)
{
    Renderer renderer(frame, painter, boxes);
    renderer.paint(root);
}

// --------------------------------------------------------------------------
void layout_and_draw(Widget& root, const Rect& area, const FrameContext& frame, Painter& painter, std::vector<LayoutBox>& boxes)
{
    layout_tree(root, area, frame);
    draw_tree(root, frame, painter, boxes);
}

}   // namespace sle
