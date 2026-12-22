#include <sle/internal/background.hpp>
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>

namespace sle {

namespace {

// Half of a length: to center.
constexpr float kHalf = 0.5f;

}   // namespace

// --------------------------------------------------------------------------
std::size_t tree_item_depth(const Widget& item)
{
    std::size_t depth = 0;
    for (const Widget* parent = item.parent(); parent && parent->type == "TreeItem"; parent = parent->parent()) {
        ++depth;
    }

    return depth;
}

// --------------------------------------------------------------------------
bool has_sub_items(const Widget& item)
{
    return std::ranges::any_of(item.children,
                               [](const Widget& child) { return child.type == "TreeItem" && get(child, Property::visible).truthy(); });
}

// --------------------------------------------------------------------------
std::vector<Widget*> tree_rows(Widget& tree)
{
    std::vector<Widget*> rows;

    // Depth first: an item, then its sub-items when it is open.
    const auto visit = [&rows](Widget& parent, const auto& self) -> void {
        for (Widget& child : parent.children) {
            if (child.type != "TreeItem" || !child.box.visible) {
                continue;
            }
            rows.push_back(&child);
            if (child.open) {
                self(child, self);
            }
        }
    };
    visit(tree, visit);

    return rows;
}

// --------------------------------------------------------------------------
bool tree_item_open(const Widget& item, const std::unordered_map<std::string, bool>& kept)
{
    // Written by the host.
    const Value& open = get(item, Property::open);
    if (!open.is_null()) {
        return open.truthy();
    }

    // Otherwise kept by the engine, closed at first.
    const auto found = kept.find(item.path);

    return found != kept.end() && found->second;
}

// --------------------------------------------------------------------------
float TreeItemRow::width(const Font& font, const FontMetrics& metrics) const
{
    float width = indent() + arrow;

    // Icon and text, each after the gap.
    if (icon_size > 0) {
        width += gap + icon_size;
    }
    if (!text.empty()) {
        width += gap + metrics.width(font, text);
    }

    return width;
}

// --------------------------------------------------------------------------
Rect TreeItemRow::arrow_rect(const Rect& content) const
{
    return {
        .x = content.x + indent(),
        .y = content.y,
        .w = arrow,
        .h = content.h,
    };
}

// --------------------------------------------------------------------------
TreeItemRow TreeItemType::row(const Widget& widget) const
{
    const Box& box = widget.box;
    TreeItemRow row{
        .depth = tree_item_depth(widget),
        .arrow = box.font.size,
        .gap = box.gap,
        .icon = get(widget, Property::icon).text(),
        .text = get(widget, Property::text).to_text(),
        .has_arrow = has_sub_items(widget),
    };

    // Size of the icon, in output pixels; no room for it without an icon.
    if (!row.icon.empty()) {
        row.icon_size = output_px(get(widget, Property::icon_size), box.k);
    }

    return row;
}

// --------------------------------------------------------------------------
Vec2 TreeItemType::measure(const Widget& widget, const MeasureContext& context) const
{
    const TreeItemRow own = row(widget);
    const Font& font = widget.box.font;

    return {
        .x = own.width(font, context.metrics()),
        .y = std::max(font.size, own.icon_size),
    };
}

// --------------------------------------------------------------------------
TreeItemLook TreeItemType::look(const Widget& widget, const DrawContext& context) const
{
    // Background of the selection: a selected item, unless its :checked block writes the background.
    const bool writes_background = std::ranges::any_of(widget.states, [](const StateProp& property) {
        return property.state == ast::State::Checked && is_background_property(property.name);
    });
    const Color primary = context.named(EngineColor::Primary);

    return {
        .row = row(widget),
        .open = widget.open,
        .color = widget.box.color,
        .arrow = context.named(EngineColor::Muted),
        .highlighted = widget.checked && !writes_background,
        .highlight = primary.with_opacity(kSelectionOpacity),
    };
}

// --------------------------------------------------------------------------
void TreeItemType::draw(const Widget& widget, DrawContext& context) const
{
    const TreeItemLook appearance = look(widget, context);
    const TreeItemRow& own = appearance.row;
    const Box& box = widget.box;
    const Rect content = content_rect(widget);

    // Selection: over the background of the row, with its rounding.
    if (appearance.highlighted) {
        context.background(widget, appearance.highlight);
    }

    // Arrow of an item with sub-items: a triangle pointing right, down when the item is open.
    const Rect arrow_place = own.arrow_rect(content);
    if (own.has_arrow) {
        const float side = own.arrow * kArrowScale;
        const float middle_x = arrow_place.x + arrow_place.w * kHalf;
        const float middle_y = arrow_place.y + arrow_place.h * kHalf;
        const float half = side * kHalf;
        const PathCmd closed[] = {
            {.kind = PathCmd::Kind::Move, .p = {.x = middle_x - half * kHalf, .y = middle_y - half}},
            {.kind = PathCmd::Kind::Line, .p = {.x = middle_x + half, .y = middle_y}},
            {.kind = PathCmd::Kind::Line, .p = {.x = middle_x - half * kHalf, .y = middle_y + half}},
            {.kind = PathCmd::Kind::Close},
        };
        const PathCmd opened[] = {
            {.kind = PathCmd::Kind::Move, .p = {.x = middle_x - half, .y = middle_y - half * kHalf}},
            {.kind = PathCmd::Kind::Line, .p = {.x = middle_x + half, .y = middle_y - half * kHalf}},
            {.kind = PathCmd::Kind::Line, .p = {.x = middle_x, .y = middle_y + half}},
            {.kind = PathCmd::Kind::Close},
        };
        context.painter().path(appearance.open ? opened : closed, {appearance.arrow}, {});
    }

    // Icon, centered vertically, after the arrow.
    float x = arrow_place.right();
    if (own.icon_size > 0) {
        x += own.gap;
        const Rect icon_rect{
            .x = x,
            .y = content.y + (content.h - own.icon_size) * kHalf,
            .w = own.icon_size,
            .h = own.icon_size,
        };
        context.icon(own.icon, icon_rect, appearance.color, kIconStroke);
        x += own.icon_size;
    }

    // Text, up to the children of the row, or to the end of the content without them; cut with an ellipsis.
    if (!own.text.empty()) {
        x += own.gap;
        const float text_width = context.metrics().width(box.font, own.text);
        const bool has_row_children =
            std::ranges::any_of(widget.children, [](const Widget& child) { return child.type != "TreeItem" && child.box.visible; });
        const float right = has_row_children ? std::min(content.right(), x + text_width) : content.right();
        const Rect text_rect{
            .x = x,
            .y = content.y,
            .w = std::max(0.0f, right - x),
            .h = content.h,
        };
        context.text(box.font, own.text, text_rect, appearance.color, Box::TextAlign::Left, true);
    }
}

// --------------------------------------------------------------------------
// Pointer: a press on the arrow opens or closes the item at the release over it; a double click elsewhere on the
// row opens or closes it at once.
// --------------------------------------------------------------------------
void TreeItemType::press(const Widget& widget, PointerContext& context) const
{
    const TreeItemRow own = row(widget);
    if (!own.has_arrow) {
        return;
    }

    if (own.arrow_rect(content_rect(widget)).contains(context.input().pointer)) {
        context.capture(widget, false);
        return;
    }

    if (context.input().double_click[Input::Left]) {
        context.toggle_item(widget);
    }
}

// --------------------------------------------------------------------------
void TreeItemType::release(const Widget& widget, const bool over, PointerContext& context) const
{
    if (over) {
        context.toggle_item(widget);
    }
}

}   // namespace sle
