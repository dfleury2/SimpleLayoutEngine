#pragma once

#include <sle/font_metrics.hpp>
#include <sle/internal/scroll.hpp>
#include <sle/internal/widget.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Context menu: its place in the tree, and the layout of its open menus (context_menu.cpp). Without input
// (interaction.hpp) and without drawing (render.cpp).
namespace sle {

// --------------------------------------------------------------------------
// Spaces of a row, in px: after the column of icons, before the column of shortcuts, before the chevron of a Menu,
// size of that chevron, and space around the line of a Separator.
// --------------------------------------------------------------------------
inline constexpr float kMenuIconGap = 6;
inline constexpr float kMenuShortcutGap = 24;
inline constexpr float kMenuChevronGap = 12;
inline constexpr float kMenuChevron = 8;
inline constexpr float kMenuSeparatorSpace = 8;

// --------------------------------------------------------------------------
// ContextMenu written in `w` that a click opens: the first visible one of its floating nodes; null if none.
// --------------------------------------------------------------------------
const Widget* context_menu_of(const Widget& w);

// --------------------------------------------------------------------------
// True if the left click on its parent opens `menu` (`open-on: click`), false for the right click.
// --------------------------------------------------------------------------
[[nodiscard]] bool opens_on_click(const Widget& menu);

// --------------------------------------------------------------------------
// True if the host keeps the open state of `menu`: its `open` is written.
// --------------------------------------------------------------------------
[[nodiscard]] bool host_keeps_open(const Widget& menu);

// --------------------------------------------------------------------------
// First enabled node of `root`, in the order of the tree (children, then floating nodes), whose ContextMenu the host
// opens (`open: true`); null if none.
// --------------------------------------------------------------------------
const Widget* host_open_menu(const Widget& root);

// --------------------------------------------------------------------------
// Visible children of a ContextMenu or a Menu: the rows of its menu.
// --------------------------------------------------------------------------
std::vector<const Widget*> menu_rows(const Widget& container);

// --------------------------------------------------------------------------
// Value of a text property of a row (`text`, `icon`, `shortcut`), empty if null or not accepted.
// --------------------------------------------------------------------------
std::string menu_text(const Widget& row, const std::string& property);

// --------------------------------------------------------------------------
// True if the row is a MenuItem that can have a check mark: its `checked` is not null. Its mark takes the column of
// the icons.
// --------------------------------------------------------------------------
[[nodiscard]] bool menu_checkable(const Widget& row);

// --------------------------------------------------------------------------
// Row of an open menu: its node (MenuItem, Menu or Separator) and its rectangle, moved by the scroll of the menu.
// --------------------------------------------------------------------------
struct MenuRow
{
    const Widget* node = nullptr;
    Rect rect;
};

// --------------------------------------------------------------------------
// Open menu, the ContextMenu or a submenu: its frame, its visible rows and its bar, its rows, and the width of its
// columns, gaps included, in output pixels (0 for a column that no row uses).
// --------------------------------------------------------------------------
struct MenuPanel
{
    const Widget* container = nullptr;   // ContextMenu or Menu
    Rect rect;
    ScrollLayout scroll;
    std::vector<float> heights;   // of each row, before they are placed
    std::vector<MenuRow> rows;
    float icon = 0, shortcut = 0, chevron = 0;
    float rows_height = 0;   // of all the rows, visible or not

    // Index of the row under `p` in the visible part, or nothing.
    [[nodiscard]] std::optional<std::size_t> at(Vec2 p) const;
};

// --------------------------------------------------------------------------
// Height of a row: `thickness` of a Separator and the space around its line, otherwise the `height` of the item,
// or its line of text and its padding for a height that is not a length.
// --------------------------------------------------------------------------
[[nodiscard]] float menu_row_height(const Widget& row, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Menu of the rows of `container`, with the frame `frame` of the ContextMenu, sized in `area` at its top-left
// corner: its columns, the height of its rows, and its rectangle, as wide as its widest row (within the min-width
// and max-width of the frame, the bar added) and as tall as the whole rows that fit in `area`, one at least.
// Without rows placed yet.
// --------------------------------------------------------------------------
[[nodiscard]] MenuPanel size_menu_panel(const Widget& container, const Box& frame, const Rect& area, const FontMetrics& metrics);

// --------------------------------------------------------------------------
// Sized menu moved to `place`, kept in `area`, with its vertical scroll `scroll` and its rows placed.
// --------------------------------------------------------------------------
void place_menu_panel(MenuPanel& panel, const Box& frame, Vec2 place, const Rect& area, float scroll);

// --------------------------------------------------------------------------
// Open menus, from the ContextMenu to the deepest submenu.
// --------------------------------------------------------------------------
struct MenuLayout
{
    struct Hit
    {
        std::size_t panel = 0;
        std::optional<std::size_t> row;
    };

    std::vector<MenuPanel> panels;

    // Front-most menu under `p` (the deepest one), with its row, or nothing outside the menus.
    [[nodiscard]] std::optional<Hit> at(Vec2 p) const;
};

// --------------------------------------------------------------------------
// Layout of the menus of `menu`, a resolved ContextMenu (Widget::box), in `area`, the rectangle of the root:
// - the ContextMenu opens against `anchor`, the pointer (empty rectangle) or its parent: its top-left corner at the
//   bottom-left corner of `anchor`, its right edge on that of `anchor` if it goes beyond `area` on the right, its
//   bottom edge on the top of `anchor` if it does not fit under it and there is more room above;
// - `open`: paths of the Menu nodes whose submenu is open, each one a row of the previous menu; the submenu of a Menu
//   opens to the right of its row, its first row at the height of that row, or to the left if it goes beyond `area`.
//   The list stops at the first path that is not a Menu with visible rows of the previous menu;
// - each menu has the frame of the ContextMenu (padding, min-width, max-width), the width of its widest row, and
//   stays in `area`; a menu taller than `area` keeps as many whole rows as fit, one at least, and scrolls:
//   `scrolls`, vertical scroll of each menu, 0 for those beyond.
// --------------------------------------------------------------------------
MenuLayout menu_layout(const Widget& menu, std::span<const std::string> open, const Rect& anchor, const Rect& area,
                       const FontMetrics& metrics, std::span<const float> scrolls);

}   // namespace sle
