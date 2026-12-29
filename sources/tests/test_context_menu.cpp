// Unit tests of internal/context_menu.hpp: ContextMenu of a node, rows of a menu, layout of the open menus, on trees
// loaded, built and laid out.
#include "helpers.hpp"

#include <sle/internal/context_menu.hpp>

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace sle;
using namespace sle::test;

namespace {

// --------------------------------------------------------------------------
// Label "target" (0, 0, 400, 20) with a ContextMenu: MenuItem "Open" with a shortcut, Separator, Menu "More" (two
// items), empty Menu "Empty", invisible MenuItem.
// --------------------------------------------------------------------------
const char* const kLayout = R"(
Column #main {
    Label {
        text: "target";
        height: 20px;
        ContextMenu {
            MenuItem { text: "Open"; shortcut: "Ctrl+O"; on click: play(); }
            Separator { }
            Menu {
                text: "More";
                MenuItem { text: "A"; on click: pick("a"); }
                MenuItem { text: "B"; on click: pick("b"); }
            }
            Menu { text: "Empty"; }
            MenuItem { text: "Hidden"; visible: false; }
        }
    }
    Label { text: "no menu"; }
}
)";

// --------------------------------------------------------------------------
struct Fixture
{
    Host host = make_host();
    Loaded loaded = load(kLayout, host);
    RuntimeLog log;
    Widget root;
    FontMetrics metrics{host.assets.fonts};

    explicit Fixture(const Rect& area = {0, 0, 400, 300})
    {
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        root = laid_out(loaded, host, "main", area, log);
    }

    [[nodiscard]] const Widget& menu() const
    {
        const Widget* m = context_menu_of(root.children.at(0));
        REQUIRE(m);
        return *m;
    }

    [[nodiscard]] const Widget& row(std::size_t i) const { return *menu_rows(menu()).at(i); }

    // Layout at the pointer `pointer`.
    [[nodiscard]] MenuLayout layout(Vec2 pointer, std::vector<std::string> open = {}, std::vector<float> scrolls = {}) const
    {
        const Rect anchor{
            .x = pointer.x,
            .y = pointer.y,
            .w = 0,
            .h = 0,
        };
        return menu_layout(menu(), open, anchor, root.rect, metrics, scrolls);
    }
};

}   // namespace

TEST_SUITE("context_menu")
{
    // ----------------------------------------------------------------------
    TEST_CASE("context_menu_of, menu_rows, menu_text: visible ContextMenu and visible rows")
    {
        const Fixture f;
        CHECK_EQ(f.menu().type, "ContextMenu");
        CHECK_FALSE(context_menu_of(f.root.children.at(1)));
        CHECK_FALSE(context_menu_of(f.root));

        const auto rows = menu_rows(f.menu());
        REQUIRE_EQ(rows.size(), 4);   // the invisible MenuItem is left out
        CHECK_EQ(rows[0]->type, "MenuItem");
        CHECK_EQ(rows[1]->type, "Separator");
        CHECK_EQ(rows[2]->type, "Menu");
        CHECK_EQ(menu_rows(*rows[2]).size(), 2);
        CHECK(menu_rows(*rows[3]).empty());

        CHECK_EQ(menu_text(*rows[0], Property::text), "Open");
        CHECK_EQ(menu_text(*rows[0], Property::shortcut), "Ctrl+O");
        CHECK_EQ(menu_text(*rows[0], Property::icon), "");
        CHECK_EQ(menu_text(*rows[2], Property::shortcut), "");   // not accepted by a Menu
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_row_height: text and padding of an item, line and its space for a Separator")
    {
        const Fixture f;
        const float item = menu_row_height(f.row(0), f.metrics);
        CHECK_EQ(item, doctest::Approx(24));   // text and padding of the item
        CHECK_EQ(menu_row_height(f.row(2), f.metrics), doctest::Approx(item));

        const float separator = menu_row_height(f.row(1), f.metrics);
        CHECK_GT(separator, kMenuSeparatorSpace);
        CHECK_LT(separator, item);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("size_menu_panel: at the corner of the area, height of all the rows, whole rows that fit")
    {
        const Fixture f;
        const float pad = 4;   // padding of the ContextMenu
        float rows_height = 0;
        for (const Widget* row : menu_rows(f.menu())) {
            rows_height += menu_row_height(*row, f.metrics);
        }

        // All the rows fit: as tall as them and the padding, without rows placed yet.
        const MenuPanel panel = size_menu_panel(f.menu(), f.menu().box, {10, 20, 400, 300}, f.metrics);
        CHECK_EQ(panel.rect.x, 10);
        CHECK_EQ(panel.rect.y, 20);
        CHECK_EQ(panel.rows_height, doctest::Approx(rows_height));
        CHECK_EQ(panel.rect.h, doctest::Approx(rows_height + 2 * pad));
        CHECK(panel.rows.empty());

        // Short area: the item and the separator only, the bar added to the width.
        const MenuPanel short_panel = size_menu_panel(f.menu(), f.menu().box, {0, 0, 400, 60}, f.metrics);
        const float visible = menu_row_height(f.row(0), f.metrics) + menu_row_height(f.row(1), f.metrics);
        CHECK_EQ(short_panel.rect.h, doctest::Approx(visible + 2 * pad));
        CHECK_EQ(short_panel.rows_height, doctest::Approx(rows_height));
        CHECK_GT(short_panel.rect.w, panel.rect.w);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("place_menu_panel: moved and kept in the area, rows placed under each other with the scroll")
    {
        const Fixture f;
        const Rect area{0, 0, 400, 300};
        MenuPanel panel = size_menu_panel(f.menu(), f.menu().box, area, f.metrics);
        place_menu_panel(panel, f.menu().box, {390, 290}, area, 0);
        CHECK_EQ(panel.rect.right(), doctest::Approx(400));
        CHECK_EQ(panel.rect.bottom(), doctest::Approx(300));
        REQUIRE_EQ(panel.rows.size(), 4);
        for (std::size_t index = 1; index < panel.rows.size(); ++index) {
            CHECK_EQ(panel.rows[index].rect.y, doctest::Approx(panel.rows[index - 1].rect.bottom()));
        }

        // Scrolled menu in a short area: rows moved up by the scroll.
        const Rect short_area{0, 0, 400, 60};
        MenuPanel scrolled = size_menu_panel(f.menu(), f.menu().box, short_area, f.metrics);
        place_menu_panel(scrolled, f.menu().box, {10, 0}, short_area, 10);
        CHECK_EQ(scrolled.scroll.position.y, doctest::Approx(10));
        CHECK_EQ(scrolled.rows.at(0).rect.y, doctest::Approx(scrolled.scroll.view.y - 10));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_layout: at the pointer, rows one under the other, columns of the shortcuts and of the chevrons")
    {
        const Fixture f;
        const MenuLayout layout = f.layout({50, 40});
        REQUIRE_EQ(layout.panels.size(), 1);
        const MenuPanel& p = layout.panels[0];
        CHECK_EQ(p.container, &f.menu());
        CHECK_EQ(p.rect.x, doctest::Approx(50));
        CHECK_EQ(p.rect.y, doctest::Approx(40));
        CHECK_FALSE(p.scroll.bar(Axis::Y).visible);
        CHECK_EQ(p.icon, 0);   // no row has an icon
        CHECK_GT(p.shortcut, 0);
        CHECK_GT(p.chevron, 0);

        REQUIRE_EQ(p.rows.size(), 4);
        const float pad = 4;   // padding of the ContextMenu
        CHECK_EQ(p.rows[0].rect.x, doctest::Approx(50 + pad));
        CHECK_EQ(p.rows[0].rect.y, doctest::Approx(40 + pad));
        CHECK_EQ(p.rows[0].rect.w, doctest::Approx(p.rect.w - 2 * pad));
        CHECK_EQ(p.rows[0].rect.h, doctest::Approx(24));
        CHECK_GT(p.rows[1].rect.h, 8);
        CHECK_LT(p.rows[1].rect.h, 24);
        for (std::size_t i = 1; i < p.rows.size(); ++i) {
            CHECK_EQ(p.rows[i].rect.y, doctest::Approx(p.rows[i - 1].rect.bottom()));
        }
        CHECK_EQ(p.rect.h, doctest::Approx(p.rows.back().rect.bottom() + pad - 40));

        // Hit tests: a row, the padding of the menu, outside.
        const Vec2 in_row{60, p.rows[2].rect.y + 5};
        REQUIRE(layout.at(in_row));
        CHECK_EQ(layout.at(in_row)->panel, 0);
        CHECK_EQ(layout.at(in_row)->row, 2);
        REQUIRE(layout.at({51, 41}));
        CHECK_FALSE(layout.at({51, 41})->row);
        CHECK_FALSE(layout.at({10, 10}));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_layout: to the left and above the pointer at the edges of the root, always in it")
    {
        const Fixture f;
        const MenuPanel p = f.layout({390, 290}).panels.at(0);
        CHECK_EQ(p.rect.right(), doctest::Approx(390));
        CHECK_EQ(p.rect.bottom(), doctest::Approx(290));

        // Not enough room below, but less above: stays below, moved up into the root.
        const Fixture g({0, 0, 400, 120});
        const MenuPanel q = g.layout({10, 40}).panels.at(0);
        CHECK_GT(40 + q.rect.h, 120);
        CHECK_EQ(q.rect.x, doctest::Approx(10));
        CHECK_EQ(q.rect.bottom(), doctest::Approx(120));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_layout: under its parent from its left edge, against its right edge, above it at the bottom")
    {
        const Fixture f;
        const Widget& menu = f.menu();

        // Under the parent, from its left edge.
        const Rect parent{100, 40, 80, 20};
        const MenuPanel under = menu_layout(menu, {}, parent, f.root.rect, f.metrics, {}).panels.at(0);
        CHECK_EQ(under.rect.x, doctest::Approx(100));
        CHECK_EQ(under.rect.y, doctest::Approx(60));

        // Beyond the root on the right: its right edge on that of the parent.
        const Rect right{360, 40, 30, 20};
        const MenuPanel left = menu_layout(menu, {}, right, f.root.rect, f.metrics, {}).panels.at(0);
        CHECK_EQ(left.rect.right(), doctest::Approx(390));

        // Not enough room under it, more above: its bottom on the top of the parent.
        const Rect bottom{100, 270, 80, 20};
        const MenuPanel above = menu_layout(menu, {}, bottom, f.root.rect, f.metrics, {}).panels.at(0);
        CHECK_EQ(above.rect.bottom(), doctest::Approx(270));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("opens_on_click, host_keeps_open, host_open_menu: open-on and open of the ContextMenu")
    {
        test::Host host = make_host();
        const Loaded loaded = load(R"(
Column #main {
    Label #right { text: "right"; ContextMenu { MenuItem { text: "A"; } } }
    Label #left { text: "left"; ContextMenu { open-on: click; open: false; MenuItem { text: "B"; } } }
    Label #off { text: "off"; enabled: false; ContextMenu { open: true; MenuItem { text: "C"; } } }
    Row {
        Label #held { text: "held"; ContextMenu { open: true; MenuItem { text: "D"; } } }
    }
}
)",
                                   host);
        REQUIRE_MESSAGE(loaded.ok, loaded.errors());
        RuntimeLog log;
        const Widget root = laid_out(loaded, host, "main", {0, 0, 400, 300}, log);
        const Widget& right = *context_menu_of(root.children.at(0));
        const Widget& left = *context_menu_of(root.children.at(1));
        CHECK_FALSE(opens_on_click(right));
        CHECK(opens_on_click(left));
        CHECK_FALSE(host_keeps_open(right));
        CHECK(host_keeps_open(left));

        // The first enabled node whose menu is open, at any depth; a disabled one is skipped.
        CHECK_EQ(host_open_menu(root), &root.children.at(3).children.at(0));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_layout: submenu to the right of its row, or to the left; a Menu without rows opens nothing")
    {
        const Fixture f;
        const std::string more = f.row(2).path;
        const MenuLayout layout = f.layout({50, 40}, {more});
        REQUIRE_EQ(layout.panels.size(), 2);
        const MenuPanel& a = layout.panels[0];
        const MenuPanel& b = layout.panels[1];
        CHECK_EQ(b.container, &f.row(2));
        CHECK_EQ(b.rect.x, doctest::Approx(a.rect.right()));
        CHECK_EQ(b.rows.at(0).rect.y, doctest::Approx(a.rows.at(2).rect.y));   // first row at the height of the row
        CHECK_EQ(b.rows.size(), 2);

        // The front-most menu wins.
        const Vec2 in_sub{b.rect.x + 10, b.rows[1].rect.y + 5};
        REQUIRE(layout.at(in_sub));
        CHECK_EQ(layout.at(in_sub)->panel, 1);
        CHECK_EQ(layout.at(in_sub)->row, 1);

        // The first menu fits on the right of the pointer, its submenu does not.
        const MenuLayout left = f.layout({400 - a.rect.w - 1, 40}, {more});
        CHECK_EQ(left.panels.at(0).rect.x, doctest::Approx(400 - a.rect.w - 1));
        REQUIRE_EQ(left.panels.size(), 2);
        CHECK_EQ(left.panels[1].rect.right(), doctest::Approx(left.panels[0].rect.x));

        CHECK_EQ(f.layout({50, 40}, {f.row(3).path}).panels.size(), 1);   // empty Menu
        CHECK_EQ(f.layout({50, 40}, {f.row(0).path}).panels.size(), 1);   // MenuItem
        CHECK_EQ(f.layout({50, 40}, {"unknown"}).panels.size(), 1);
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_layout: a menu taller than the root keeps whole rows and scrolls")
    {
        const Fixture f({0, 0, 400, 60});
        const MenuPanel p = f.layout({10, 0}).panels.at(0);
        CHECK_LE(p.rect.h, 60);
        CHECK(p.scroll.bar(Axis::Y).visible);
        // Whole rows in 60 - 8 of padding: the item and the separator.
        CHECK_EQ(p.scroll.view.h, doctest::Approx(p.rows.at(0).rect.h + p.rows.at(1).rect.h));

        const MenuPanel s = f.layout({10, 0}, {}, {10}).panels.at(0);
        CHECK_EQ(s.scroll.position.y, doctest::Approx(10));
        CHECK_EQ(s.rows.at(0).rect.y, doctest::Approx(s.scroll.view.y - 10));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_layout: min-width and max-width of the ContextMenu")
    {
        const auto host = make_host();
        const auto l = load(R"(
Column #main {
    Label { text: "a"; ContextMenu { min-width: 200px; MenuItem { text: "x"; } } }
    Label { text: "b"; ContextMenu { max-width: 80px; MenuItem { text: "A very long text, wider than 80 px"; } } }
}
)",
                            host);
        REQUIRE_MESSAGE(l.ok, l.errors());
        RuntimeLog log;
        const Widget root = laid_out(l, host, "main", {0, 0, 400, 300}, log);
        const FontMetrics metrics{host.assets.fonts};
        const auto width = [&](std::size_t i) {
            return menu_layout(*context_menu_of(root.children.at(i)), {}, Rect{}, root.rect, metrics, {}).panels.at(0).rect.w;
        };
        CHECK_EQ(width(0), doctest::Approx(200));
        CHECK_EQ(width(1), doctest::Approx(80));
    }

    // ----------------------------------------------------------------------
    TEST_CASE("menu_checkable, size_menu_panel: an item that writes `checked` keeps the column of the icons")
    {
        const Host host = make_host();
        const FontMetrics metrics{host.assets.fonts};
        const Rect area{0, 0, 400, 300};
        const auto open = [&](const std::string& items) {
            const Loaded loaded = load("Column #main { Label { text: \"t\"; ContextMenu { " + items + " } } }", host);
            REQUIRE_MESSAGE(loaded.ok, loaded.errors());
            RuntimeLog log;
            return laid_out(loaded, host, "main", area, log);
        };

        // Without `checked`: no column.
        const Widget plain = open("MenuItem { text: \"a\"; }");
        const Widget* plain_menu = context_menu_of(plain.children.at(0));
        REQUIRE(plain_menu);
        CHECK_FALSE(menu_checkable(*menu_rows(*plain_menu).at(0)));
        CHECK_EQ(size_menu_panel(*plain_menu, plain_menu->box, area, metrics).icon, 0);

        // `checked` written, true or false: the column of the icons, for all the rows.
        const Widget checkable = open("MenuItem { text: \"a\"; checked: false; } MenuItem { text: \"b\"; } Separator { }");
        const Widget* checkable_menu = context_menu_of(checkable.children.at(0));
        REQUIRE(checkable_menu);
        const auto rows = menu_rows(*checkable_menu);
        CHECK(menu_checkable(*rows.at(0)));
        CHECK_FALSE(menu_checkable(*rows.at(1)));
        CHECK_FALSE(menu_checkable(*rows.at(2)));
        CHECK_GT(size_menu_panel(*checkable_menu, checkable_menu->box, area, metrics).icon, 0);
    }
}
