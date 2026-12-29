#include <sle/internal/builtin_types.hpp>
#include <sle/internal/context_menu.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/rich_text.hpp>
#include <sle/internal/widget_type.hpp>

#include <algorithm>

namespace sle {

// --------------------------------------------------------------------------
float menu_row_height(const Widget& row, const FontMetrics& metrics)
{
    const Box& box = row.box;

    // Separator: its line and the space around it.
    if (row.type == "Separator") {
        return output_px(get(row, Property::thickness), box.k) + kMenuSeparatorSpace * box.k;
    }

    // Item: its `height` when it is a length, otherwise its text and its padding.
    if (box.height.kind == Length::Kind::Px) {
        return box.height.value;
    }

    return text_line_size(row, metrics).y + box.padding[Box::Top] + box.padding[Box::Bottom];
}

// --------------------------------------------------------------------------
MenuPanel size_menu_panel(const Widget& container, const Box& frame, const Rect& area, const FontMetrics& metrics)
{
    MenuPanel panel{.container = &container};
    const float k = frame.k;
    const float* padding = frame.padding;

    // Widest text, shortcut, icon or check mark and horizontal padding of the items; a chevron if one of them is a
    // Menu.
    float text_width = 0;
    float shortcut_width = 0;
    float icon_width = 0;
    float row_padding = 0;
    bool has_submenu = false;
    for (const Widget* row : menu_rows(container)) {
        panel.heights.push_back(menu_row_height(*row, metrics));
        if (row->type == "Separator") {
            continue;
        }

        const Box& box = row->box;
        text_width = std::max(text_width, text_line_size(*row, metrics).x);
        if (const std::string shortcut = menu_text(*row, Property::shortcut); !shortcut.empty()) {
            shortcut_width = std::max(shortcut_width, metrics.width(box.font, shortcut));
        }
        if (!menu_text(*row, Property::icon).empty() || menu_checkable(*row)) {
            icon_width = std::max(icon_width, box.font.size);
        }
        has_submenu = has_submenu || row->type == "Menu";
        row_padding = std::max(row_padding, box.padding[Box::Right] + box.padding[Box::Left]);
    }

    // Columns with their gaps; 0 for a column that no row uses.
    panel.icon = icon_width > 0 ? icon_width + kMenuIconGap * k : 0;
    panel.shortcut = shortcut_width > 0 ? kMenuShortcutGap * k + shortcut_width : 0;
    panel.chevron = has_submenu ? (kMenuChevronGap + kMenuChevron) * k : 0;

    // Visible height: the whole rows that fit in the area, one at least.
    const float room = area.h - padding[Box::Top] - padding[Box::Bottom];
    float visible_height = 0;
    for (const float height : panel.heights) {
        panel.rows_height += height;
        if (visible_height == 0 || panel.rows_height <= room) {
            visible_height = panel.rows_height;
        }
    }
    const float bar = visible_height < panel.rows_height ? kScrollBarThickness * k : 0;

    // Width of the widest row, within the min-width and max-width of the frame.
    float width = row_padding + panel.icon + text_width + panel.shortcut + panel.chevron + padding[Box::Right] + padding[Box::Left];
    if (const auto min = frame.min_w.resolve(area.w)) {
        width = std::max(width, *min);
    }
    if (const auto max = frame.max_w.resolve(area.w)) {
        width = std::min(width, *max);
    }

    // Frame at the top-left corner of the area, the bar added, kept in the area.
    panel.rect = {
        .x = area.x,
        .y = area.y,
        .w = std::min(width + bar, area.w),
        .h = std::min(visible_height + padding[Box::Top] + padding[Box::Bottom], area.h),
    };

    return panel;
}

// --------------------------------------------------------------------------
void place_menu_panel(MenuPanel& panel, const Box& frame, const Vec2 place, const Rect& area, const float scroll)
{
    // Frame moved to `place`, kept in the area.
    Rect& rect = panel.rect;
    rect.x = std::clamp(place.x, area.x, std::max(area.x, area.right() - rect.w));
    rect.y = std::clamp(place.y, area.y, std::max(area.y, area.bottom() - rect.h));

    // Rows inside the padding. Width 0 for the content: the rows are as wide as the visible part, never a
    // horizontal bar.
    const float* padding = frame.padding;
    const Rect inner{
        .x = rect.x + padding[Box::Left],
        .y = rect.y + padding[Box::Top],
        .w = std::max(0.0f, rect.w - padding[Box::Right] - padding[Box::Left]),
        .h = std::max(0.0f, rect.h - padding[Box::Top] - padding[Box::Bottom]),
    };
    panel.scroll = scroll_layout(inner, {0, panel.rows_height}, kScrollBarThickness * frame.k, {0, scroll});

    // Rows one under the other, moved by the scroll.
    const Rect& view = panel.scroll.view;
    float top = view.y - panel.scroll.position.y;
    for (const Widget* row : menu_rows(*panel.container)) {
        const float height = panel.heights[panel.rows.size()];
        panel.rows.push_back({
            .node = row,
            .rect = {.x = view.x, .y = top, .w = view.w, .h = height},
        });
        top += height;
    }
}

// --------------------------------------------------------------------------
const Widget* context_menu_of(const Widget& widget)
{
    for (const Widget& floating : widget.floating) {
        if (floating.type == "ContextMenu" && floating.box.visible) {
            return &floating;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
bool opens_on_click(const Widget& menu)
{
    return get(menu, Property::open_on).text() == Keyword::click;
}

// --------------------------------------------------------------------------
bool host_keeps_open(const Widget& menu)
{
    return !get(menu, Property::open).is_null();
}

// --------------------------------------------------------------------------
const Widget* host_open_menu(const Widget& root)
{
    if (!root.box.visible) {
        return nullptr;
    }

    // This node, if its ContextMenu is opened by the host; a disabled one opens no menu.
    const Widget* menu = context_menu_of(root);
    if (menu && root.box.enabled && get(*menu, Property::open).truthy()) {
        return &root;
    }

    // Children, then floating nodes.
    for (const Widget& child : root.children) {
        if (const Widget* found = host_open_menu(child)) {
            return found;
        }
    }
    for (const Widget& floating : root.floating) {
        if (const Widget* found = host_open_menu(floating)) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
std::vector<const Widget*> menu_rows(const Widget& container)
{
    std::vector<const Widget*> rows;
    for (const Widget& child : container.children) {
        if (child.box.visible) {
            rows.push_back(&child);
        }
    }

    return rows;
}

// --------------------------------------------------------------------------
std::string menu_text(const Widget& row, const std::string& property)
{
    if (!row.widget_type().accepts(property)) {
        return {};
    }

    const Value& value = get(row, property);
    if (value.is_null()) {
        return {};
    }

    return value.to_text();
}

// --------------------------------------------------------------------------
bool menu_checkable(const Widget& row)
{
    return row.type == "MenuItem" && !get(row, Property::checked).is_null();
}

// --------------------------------------------------------------------------
std::optional<std::size_t> MenuPanel::at(const Vec2 point) const
{
    if (!scroll.view.contains(point)) {
        return std::nullopt;
    }

    for (std::size_t index = 0; index < rows.size(); ++index) {
        if (rows[index].rect.contains(point)) {
            return index;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::optional<MenuLayout::Hit> MenuLayout::at(const Vec2 point) const
{
    // From the deepest menu, in front of the others.
    for (std::size_t index = panels.size(); index-- > 0;) {
        if (panels[index].rect.contains(point)) {
            return Hit{index, panels[index].at(point)};
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
MenuLayout menu_layout(const Widget& menu, std::span<const std::string> open, const Rect& anchor, const Rect& area,
                       const FontMetrics& metrics, std::span<const float> scrolls)
{
    const Box& frame = menu.box;
    const auto scroll = [&](const std::size_t index) { return index < scrolls.size() ? scrolls[index] : 0.0f; };
    MenuLayout layout;

    // ContextMenu under the anchor, from its left edge: against its right edge when it goes beyond the area on the
    // right, above it when it does not fit under it and there is more room above.
    MenuPanel first = size_menu_panel(menu, frame, area, metrics);
    Vec2 place{
        .x = anchor.x,
        .y = anchor.bottom(),
    };
    if (anchor.x + first.rect.w > area.right()) {
        place.x = anchor.right() - first.rect.w;
    }
    const bool fits_below = anchor.bottom() + first.rect.h <= area.bottom();
    const bool more_room_above = anchor.y - area.y > area.bottom() - anchor.bottom();
    if (!fits_below && more_room_above) {
        place.y = anchor.y - first.rect.h;
    }
    place_menu_panel(first, frame, place, area, scroll(0));
    layout.panels.push_back(std::move(first));

    // Each open submenu, to the right of its row in the previous menu, or to the left when it goes beyond the area.
    for (const std::string& path : open) {
        // The list stops at the first path that is not a Menu with visible rows of the previous menu.
        const MenuPanel& parent = layout.panels.back();
        const auto row = std::ranges::find_if(parent.rows, [&](const MenuRow& candidate) { return candidate.node->path == path; });
        if (row == parent.rows.end() || row->node->type != "Menu" || menu_rows(*row->node).empty()) {
            break;
        }

        MenuPanel submenu = size_menu_panel(*row->node, frame, area, metrics);
        Vec2 corner{
            .x = parent.rect.right(),
            .y = row->rect.y - frame.padding[Box::Top],
        };
        if (corner.x + submenu.rect.w > area.right()) {
            corner.x = parent.rect.x - submenu.rect.w;
        }
        place_menu_panel(submenu, frame, corner, area, scroll(layout.panels.size()));
        layout.panels.push_back(std::move(submenu));
    }

    return layout;
}

}   // namespace sle
