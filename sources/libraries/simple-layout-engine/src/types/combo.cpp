#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>

namespace sle {

// --------------------------------------------------------------------------
Vec2 ComboType::measure(const Widget& widget, const MeasureContext& context) const
{
    const Box& box = widget.box;

    // The widest item, then the chevron and its gap.
    float widest = 0;
    for (const std::string& item : combo_items(widget)) {
        widest = std::max(widest, context.metrics().width(box.font, item));
    }

    return {
        .x = widest + kChevronSpace * box.k,
        .y = box.font.size,
    };
}

// --------------------------------------------------------------------------
ComboLook ComboType::look(const Widget& widget, const DrawContext& context) const
{
    ComboLook appearance{
        .items = combo_items(widget),
        .color = widget.box.color,
        .align = widget.box.text_align,
        .background = context.named(EngineColor::Control),
        .border = context.named(EngineColor::Border),
        .arrow = context.named(EngineColor::Muted),
    };

    // Chosen item: the value, kept in the list.
    if (!appearance.items.empty()) {
        const int last = int(appearance.items.size()) - 1;
        const int value = int(get(widget, Property::value).number());
        appearance.index = std::size_t(std::clamp(value, 0, last));
    }

    return appearance;
}

// --------------------------------------------------------------------------
void ComboType::draw(const Widget& widget, DrawContext& context) const
{
    const ComboLook appearance = look(widget, context);
    const float k = widget.box.k;
    const Rect content = content_rect(widget);
    const float chevron = kChevron * k;

    // Field: background of the control color and border.
    context.background(widget, appearance.background);
    context.border(widget);

    // Chosen item, cut with an ellipsis before the chevron.
    if (!appearance.items.empty()) {
        const Rect text_rect{
            .x = content.x,
            .y = content.y,
            .w = std::max(0.0f, content.w - chevron - kChevronGap * k),
            .h = content.h,
        };
        context.text(widget.box.font, appearance.items[appearance.index], text_rect, appearance.color, appearance.align, true);
    }

    // Chevron at the right of the content, centered vertically.
    const Rect chevron_rect{
        .x = content.right() - chevron,
        .y = content.y + (content.h - chevron) / 2,
        .w = chevron,
        .h = chevron,
    };
    context.icon("chevron", chevron_rect, appearance.arrow, kChevronStroke);
}

// --------------------------------------------------------------------------
void ComboType::draw_list(const Widget& combo, const Rect& area, DrawContext& context) const
{
    const ComboLook appearance = look(combo, context);
    const Box& box = combo.box;
    const ComboList list = combo_list(combo, area, context.interaction().combo_scroll());
    const auto current = std::size_t(std::max(0.0, get(combo, Property::value).number()));
    const auto under_pointer = context.interaction().combo_item();
    Painter& painter = context.painter();

    // Frame of the list: background of the field, framed by the top border of the Combo.
    painter.begin_node({combo.path + "/list", "ComboList", combo.pos.to_string(), list.rect});
    const Stroke frame{box.border_color[Box::Top], box.border[Box::Top]};
    painter.rect(list.rect, {appearance.background}, frame, Corners::all(kListRounding * box.k));

    // Rows partly or wholly in the visible part, cut to it.
    const auto [first, last] = list.visible_items();
    painter.push_clip(list.scroll.view);
    for (std::size_t index = first; index < last; ++index) {
        const Rect row = list.item(index);

        // Background of the item under the pointer, lighter for the chosen one.
        if (under_pointer == index) {
            painter.rect(row, {appearance.border}, {}, {});
        }
        else if (index == current) {
            painter.rect(row, {appearance.border.with_opacity(kCurrentItemOpacity)}, {}, {});
        }

        // Text of the item, inside the padding of the Combo.
        const Rect text_rect{
            .x = row.x + box.padding[Box::Left],
            .y = row.y,
            .w = std::max(0.0f, row.w - box.padding[Box::Right] - box.padding[Box::Left]),
            .h = row.h,
        };
        context.text(box.font, appearance.items[index], text_rect, appearance.color, appearance.align, true);
    }
    painter.pop_clip();

    context.scroll_bars(combo, list.scroll);
    painter.end_node();
}

// --------------------------------------------------------------------------
void ComboType::release(const Widget& widget, const bool over, PointerContext& context) const
{
    if (over && !combo_items(widget).empty()) {
        context.open_list(widget);
    }
}

}   // namespace sle
