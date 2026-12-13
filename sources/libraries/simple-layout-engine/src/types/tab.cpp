#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>
#include <cmath>

namespace sle {

// --------------------------------------------------------------------------
std::size_t tab_index(const Widget& tab)
{
    const Widget* tabs = tab.parent();
    if (!tabs) {
        return 0;
    }

    // Tab children written before it.
    std::size_t index = 0;
    for (const Widget& child : tabs->children) {
        if (&child == &tab) {
            break;
        }
        if (child.type == "Tab") {
            ++index;
        }
    }

    return index;
}

// --------------------------------------------------------------------------
std::optional<std::size_t> shown_tab(const Widget& tabs, const std::size_t kept)
{
    // Visibility of each tab, in writing order.
    std::vector<bool> visible;
    for (const Widget& child : tabs.children) {
        if (child.type == "Tab") {
            visible.push_back(get(child, Property::visible).truthy());
        }
    }
    if (visible.empty()) {
        return std::nullopt;
    }

    // Chosen: `value` of the host, otherwise the index kept by the engine, within the bounds.
    const Value& value = get(tabs, Property::value);
    const double chosen = value.is_null() ? double(kept) : value.number();
    const double last = double(visible.size() - 1);
    const auto index = std::isnan(chosen) ? std::size_t{0} : std::size_t(std::clamp(chosen, 0.0, last));
    if (visible[index]) {
        return index;
    }

    // A hidden tab: the first visible one.
    const auto first = std::ranges::find(visible, true);
    if (first == visible.end()) {
        return std::nullopt;
    }

    return std::size_t(first - visible.begin());
}

// --------------------------------------------------------------------------
Widget* tab_page(Widget& tab)
{
    const auto page = std::ranges::find_if(tab.children, [](const Widget& child) { return get(child, Property::visible).truthy(); });

    return page == tab.children.end() ? nullptr : &*page;
}

// --------------------------------------------------------------------------
Vec2 TabType::measure(const Widget& widget, const MeasureContext& context) const
{
    // The title on one line.
    const Font& font = widget.box.font;
    const std::string title = get(widget, Property::title).to_text();

    return {
        .x = context.metrics().width(font, title),
        .y = font.size,
    };
}

// --------------------------------------------------------------------------
TabLook TabType::look(const Widget& widget, const DrawContext& context) const
{
    const Box& box = widget.box;

    // Alignment: `text-align` when written on the tab itself, otherwise centered.
    const Box::TextAlign align = widget.props.contains(Property::text_align) ? box.text_align : Box::TextAlign::Center;

    // Mark: the chosen tab, unless its :checked block writes the border.
    const bool writes_border = std::ranges::any_of(widget.states, [](const StateProp& property) {
        return property.state == ast::State::Checked && property.name.starts_with(Property::border);
    });

    return {
        .title = get(widget, Property::title).to_text(),
        .color = box.color,
        .align = align,
        .marked = widget.checked && !writes_border,
        .mark = context.named(EngineColor::Primary),
        .mark_height = kMarkHeight * box.k,
    };
}

// --------------------------------------------------------------------------
void TabType::draw(const Widget& widget, DrawContext& context) const
{
    const TabLook appearance = look(widget, context);
    const Rect& rect = widget.rect;

    // Title in the content, cut with an ellipsis.
    context.text(widget.box.font, appearance.title, content_rect(widget), appearance.color, appearance.align, true);

    // Mark of the chosen tab, at the bottom of its place.
    if (appearance.marked) {
        const float height = std::min(appearance.mark_height, rect.h);
        const Rect mark{
            .x = rect.x,
            .y = rect.bottom() - height,
            .w = rect.w,
            .h = height,
        };
        context.painter().rect(mark, {appearance.mark}, {}, {});
    }
}

// --------------------------------------------------------------------------
// Pointer: chosen by a release over it.
// --------------------------------------------------------------------------
void TabType::release(const Widget& widget, const bool over, PointerContext& context) const
{
    if (over) {
        context.choose_tab(widget);
    }
}

// --------------------------------------------------------------------------
TabsLook TabsType::look(const Widget& widget, const DrawContext& context) const
{
    // Bottom of the bar: that of the tallest visible tab.
    float bottom = 0;
    bool any = false;
    for (const Widget& child : widget.children) {
        if (child.type == "Tab" && child.box.visible) {
            bottom = any ? std::max(bottom, child.rect.bottom()) : child.rect.bottom();
            any = true;
        }
    }
    if (!any) {
        return {
            .line = {},
            .color = context.named(EngineColor::Border),
        };
    }

    // Line across the content, at the bottom of the bar.
    const Rect content = content_rect(widget);

    return {
        .line =
            {
                .x = content.x,
                .y = bottom - kLineThickness,
                .w = content.w,
                .h = kLineThickness,
            },
        .color = context.named(EngineColor::Border),
    };
}

// --------------------------------------------------------------------------
void TabsType::draw(const Widget& widget, DrawContext& context) const
{
    const TabsLook appearance = look(widget, context);
    if (appearance.line.w > 0 && appearance.line.h > 0) {
        context.painter().rect(appearance.line, {appearance.color}, {}, {});
    }
}

}   // namespace sle
