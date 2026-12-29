#include <sle/internal/widget_type.hpp>

#include <sle/internal/background.hpp>
#include <sle/internal/builtin_types.hpp>
#include <sle/internal/properties.hpp>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>

namespace sle {

namespace {

using Defs = std::vector<PropertyDef>;
using Names = std::vector<std::string>;

// Opacity of the veil of an Overlay.
constexpr double kVeilOpacity = 0.5;

// --------------------------------------------------------------------------
// Lists put end to end.
// --------------------------------------------------------------------------
template <class T>
std::vector<T> join(std::initializer_list<std::vector<T>> lists)
{
    std::vector<T> joined;
    for (const auto& list : lists) {
        joined.insert(joined.end(), list.begin(), list.end());
    }

    return joined;
}

// --------------------------------------------------------------------------
// Replaces the fallback of the property `name`, which must be in `defs`.
// --------------------------------------------------------------------------
Defs with(Defs defs, const std::string& name, Fallback fallback)
{
    const auto it = std::ranges::find(defs, name, &PropertyDef::name);
    if (it == defs.end()) {
        throw std::logic_error("widget type: no property " + name);
    }
    it->fallback = std::move(fallback);

    return defs;
}

// --------------------------------------------------------------------------
// Properties of `defs` that `keep` accepts.
// --------------------------------------------------------------------------
template <class Keep>
Defs only(const Defs& defs, Keep keep)
{
    Defs kept;
    std::ranges::copy_if(defs, std::back_inserter(kept), [&](const PropertyDef& definition) { return keep(definition.name); });

    return kept;
}

// --------------------------------------------------------------------------
Value px(const double number)
{
    return Value::Px(number);
}

// --------------------------------------------------------------------------
// `0 n`: no vertical padding, `n` on the sides.
// --------------------------------------------------------------------------
Value sides(const double number)
{
    return Value::List({Value::Number(0), Value::Px(number)});
}

// --------------------------------------------------------------------------
// Own fallback `1dpx border`: frame of the controls, of Button and of the floating panels.
// --------------------------------------------------------------------------
Fallback thin_border()
{
    return Fallback::Own(Value::List({Value::Dpx(1), Value::Symbol("border")}));
}

// --------------------------------------------------------------------------
// Common properties, plus those of a child of Stack.
// --------------------------------------------------------------------------
Defs common()
{
    const auto by_default = Fallback::Default();
    const auto inherited = Fallback::Inherited();

    return {
        {Property::width, PropKind::Size, {}, by_default},
        {Property::height, PropKind::Size, {}, by_default},
        {Property::min_width, PropKind::Size, {}, by_default},
        {Property::max_width, PropKind::Size, {}, by_default},
        {Property::min_height, PropKind::Size, {}, by_default},
        {Property::max_height, PropKind::Size, {}, by_default},
        {Property::flex, PropKind::Flex, {}, Fallback::Shorthand()},
        {Property::grow, PropKind::Number, {}, Fallback::Shorthand()},
        {Property::flex_grow, PropKind::Number, {}, by_default},
        {Property::flex_shrink, PropKind::Number, {}, by_default},
        {Property::flex_basis, PropKind::Size, {}, by_default},
        {Property::margin, PropKind::Spacing, {}, by_default},
        {Property::margin_top, PropKind::Length, {}, Fallback::Side()},
        {Property::margin_right, PropKind::Length, {}, Fallback::Side()},
        {Property::margin_bottom, PropKind::Length, {}, Fallback::Side()},
        {Property::margin_left, PropKind::Length, {}, Fallback::Side()},
        {Property::visible, PropKind::Bool, {}, by_default},
        {Property::enabled, PropKind::Bool, {}, by_default},
        {Property::zoom, PropKind::Number, {}, by_default},
        {Property::font, PropKind::Font, {}, Fallback::Shorthand()},
        {Property::font_name, PropKind::FontName, {}, inherited},
        {Property::font_size, PropKind::FontSize, {}, inherited},
        {Property::font_style, PropKind::Enum, {Keyword::normal, Keyword::italic}, inherited},
        {Property::font_weight, PropKind::Enum, {Keyword::regular, Keyword::bold}, inherited},
        {Property::color, PropKind::Color, {}, inherited},
        {Property::text_align, PropKind::Enum, {Keyword::left, Keyword::center, Keyword::right}, inherited},
        {
            Property::anchor,
            PropKind::Enum,
            {Keyword::top_left, Keyword::top, Keyword::top_right, Keyword::left, Keyword::center, Keyword::right, Keyword::bottom_left,
             Keyword::bottom, Keyword::bottom_right},
            by_default,
        },
        {Property::x, PropKind::Length, {}, by_default},
        {Property::y, PropKind::Length, {}, by_default},
        {Property::tooltip, PropKind::Text, {}, by_default},
        {Property::markup, PropKind::Bool, {}, by_default},   // tags of the text, of the items and of the tooltip
    };
}

// --------------------------------------------------------------------------
// `font` and the properties it covers.
// --------------------------------------------------------------------------
bool is_font_property(const std::string& name)
{
    return name == Property::font || name == Property::font_name || name == Property::font_size || name == Property::font_style ||
           name == Property::font_weight;
}

// --------------------------------------------------------------------------
// Common properties of a control (Button, Toggle, Combo, Slider, TextEdit): the color and the font of the virtual
// root, rather than those of the parent, as the controls of CSS.
// --------------------------------------------------------------------------
Defs control_common()
{
    Defs defs = common();
    for (const std::string* name :
         {&Property::color, &Property::font_name, &Property::font_size, &Property::font_style, &Property::font_weight}) {
        defs = with(std::move(defs), *name, Fallback::Default());
    }

    return defs;
}

// --------------------------------------------------------------------------
// Decoration of the containers, of Button and of Dialog; the controls have its padding, Combo, Slider and TextEdit
// its border and rounding, TextEdit its background.
// --------------------------------------------------------------------------
Defs decor()
{
    const auto by_default = Fallback::Default();

    return {
        {Property::padding, PropKind::Spacing, {}, by_default},
        {Property::padding_top, PropKind::Length, {}, Fallback::Side()},
        {Property::padding_right, PropKind::Length, {}, Fallback::Side()},
        {Property::padding_bottom, PropKind::Length, {}, Fallback::Side()},
        {Property::padding_left, PropKind::Length, {}, Fallback::Side()},
        {Property::background, PropKind::Background, {}, Fallback::Shorthand()},
        {Property::background_color, PropKind::Color, {}, by_default},
        {Property::background_image, PropKind::Background, {}, by_default},
        {Property::background_position, PropKind::Background, {}, Fallback::Shorthand()},
        {Property::background_position_x, PropKind::Background, {Keyword::left, Keyword::center, Keyword::right}, by_default},
        {Property::background_position_y, PropKind::Background, {Keyword::top, Keyword::center, Keyword::bottom}, by_default},
        {Property::background_size, PropKind::Background, {Keyword::cover, Keyword::contain}, by_default},
        {
            Property::background_repeat,
            PropKind::Background,
            {Keyword::repeat, Keyword::repeat_x, Keyword::repeat_y, Keyword::no_repeat},
            by_default,
        },
        {Property::background_origin, PropKind::Background, {Keyword::padding_box, Keyword::content_box}, by_default},
        {Property::border, PropKind::Border, {}, by_default},
        {Property::border_top, PropKind::Border, {}, Fallback::Side()},
        {Property::border_right, PropKind::Border, {}, Fallback::Side()},
        {Property::border_bottom, PropKind::Border, {}, Fallback::Side()},
        {Property::border_left, PropKind::Border, {}, Fallback::Side()},
        {Property::rounding, PropKind::Length, {}, by_default},
    };
}

// --------------------------------------------------------------------------
// Lines drawn with a text.
// --------------------------------------------------------------------------
PropertyDef text_decoration()
{
    return {
        .name = Property::text_decoration,
        .kind = PropKind::Enum,
        .keywords = {Keyword::none, Keyword::underline, Keyword::overline, Keyword::line_through},
        .fallback = Fallback::Default(),
    };
}

// --------------------------------------------------------------------------
// Properties of a tag in a text: those of the text around it, then its frame, whose background is a color only.
// --------------------------------------------------------------------------
Defs markup_tag()
{
    return join<PropertyDef>({
        only(common(), [](const std::string& name) { return is_font_property(name) || name == Property::color; }),
        {
            {Property::letter_spacing, PropKind::Number, {}, Fallback::Inherited()},
            {Property::opacity, PropKind::Number, {}, Fallback::Default()},
            text_decoration(),
        },
        only(decor(),
             [](const std::string& name) {
                 return !name.starts_with("background") || name == Property::background || name == Property::background_color;
             }),
    });
}

// --------------------------------------------------------------------------
// Frame of a control (Combo, Slider, TextEdit): `border`, its sides and `rounding`; `1dpx border` by default.
// --------------------------------------------------------------------------
Defs control_frame(const float rounding)
{
    Defs frame = only(decor(), [](const std::string& name) { return name.starts_with("border") || name == Property::rounding; });
    frame = with(std::move(frame), Property::border, thin_border());

    return with(std::move(frame), Property::rounding, Fallback::Own(px(rounding)));
}

// --------------------------------------------------------------------------
// Padding of a control: `0 5px`.
// --------------------------------------------------------------------------
Defs control_padding()
{
    const Defs padding = only(decor(), [](const std::string& name) { return name.starts_with("padding"); });

    return with(padding, Property::padding, Fallback::Own(sides(5)));
}

// --------------------------------------------------------------------------
// Type `T`, WidgetType or one of builtin_types.hpp, from its description.
// --------------------------------------------------------------------------
template <class T = WidgetType>
std::unique_ptr<WidgetType> make_type(std::string name, Defs properties, Names events, const bool floating = false)
{
    return std::make_unique<T>(WidgetType(std::move(name), std::move(properties), std::move(events), floating));
}

// --------------------------------------------------------------------------
// The builtin types, in the order of the language; those that draw themselves with their own class.
// --------------------------------------------------------------------------
std::vector<std::unique_ptr<WidgetType>> make_builtin_types()
{
    const auto by_default = Fallback::Default();

    // Events: those of the pointer, and a change of value.
    const Names pointer = {"click", "right-click", "double-click"};
    const Names change = join<std::string>({pointer, {"change"}});

    // Own properties of each type.
    const Defs box = {
        {Property::gap, PropKind::Length, {}, by_default},
        {Property::align, PropKind::Enum, {Keyword::start, Keyword::center, Keyword::end, Keyword::stretch}, by_default},
        {Property::justify, PropKind::Enum, {Keyword::start, Keyword::center, Keyword::end, Keyword::space_between}, by_default},
    };
    const Defs grid = {
        {Property::columns, PropKind::Number, {}, by_default},
        {Property::cell_height, PropKind::Length, {}, by_default},
        {Property::gap, PropKind::Length, {}, by_default},
    };
    const Defs scroll = {
        {Property::direction, PropKind::Enum, {Keyword::vertical, Keyword::horizontal, Keyword::both}, by_default},
    };
    const Defs label = {
        {Property::text, PropKind::Text, {}, by_default},
        text_decoration(),
        {Property::letter_spacing, PropKind::Number, {}, by_default},
        {Property::overflow, PropKind::Enum, {Keyword::ellipsis, Keyword::clip}, by_default},
        {Property::opacity, PropKind::Number, {}, by_default},
    };
    const Defs icon = {
        {Property::icon, PropKind::Icon, {}, by_default},
        {Property::size, PropKind::Length, {}, by_default},
        {Property::stroke, PropKind::Number, {}, by_default},
        {Property::opacity, PropKind::Number, {}, by_default},
    };
    const Defs image = {
        {Property::image, PropKind::Image, {}, by_default},
        {Property::fit, PropKind::Enum, {Keyword::contain, Keyword::cover, Keyword::fill}, by_default},
        {Property::rounding, PropKind::Length, {}, by_default},
        {Property::opacity, PropKind::Number, {}, by_default},
    };
    const Defs separator = {
        {Property::orientation, PropKind::Enum, {Keyword::horizontal, Keyword::vertical}, by_default},
        {Property::length, PropKind::Length, {}, by_default},
        {Property::thickness, PropKind::Length, {}, by_default},
    };
    const Defs button = {
        {Property::text, PropKind::Text, {}, by_default},
        text_decoration(),
        {Property::icon, PropKind::Icon, {}, by_default},
        {Property::icon_size, PropKind::Length, {}, by_default},
        {Property::gap, PropKind::Length, {}, Fallback::Own(px(5))},
        {Property::content_align, PropKind::Enum, {Keyword::center, Keyword::left}, by_default},
    };
    const Defs toggle = {
        {Property::box_color, PropKind::Color, {}, by_default},
        {Property::text, PropKind::Text, {}, by_default},
        text_decoration(),
        {Property::value, PropKind::Bool, {}, Fallback::Own(Value::Bool(false))},
    };
    const Defs combo = {
        {Property::items, PropKind::Any, {}, by_default},
        {Property::value, PropKind::Number, {}, Fallback::Own(Value::Number(0))},
    };
    const Defs slider = {
        {Property::min, PropKind::Number, {}, by_default},
        {Property::max, PropKind::Number, {}, by_default},
        {Property::step, PropKind::Number, {}, by_default},
        {Property::value, PropKind::Number, {}, by_default},
    };
    const Defs text_edit = {
        {Property::multiline, PropKind::Bool, {}, by_default},
        {Property::placeholder, PropKind::Text, {}, by_default},
        {Property::value, PropKind::Text, {}, Fallback::Own(Value::String(""))},
    };

    // The line of Separator and Splitter has the border color.
    const Defs line = with(common(), Property::color, Fallback::Own(Value::Symbol("border")));

    // Button: a decorated control.
    Defs button_all = join<PropertyDef>({control_common(), decor(), button});
    button_all = with(std::move(button_all), Property::height, Fallback::Own(px(28)));
    button_all = with(std::move(button_all), Property::background_color, Fallback::Own(Value::Symbol("control")));
    button_all = with(std::move(button_all), Property::border, thin_border());
    button_all = with(std::move(button_all), Property::padding, Fallback::Own(sides(8)));
    button_all = with(std::move(button_all), Property::rounding, Fallback::Own(px(6)));

    // Overlay: common properties without those of the layout in a parent, background and padding; a veil.
    bool clamped = false;
    Defs overlay = join<PropertyDef>({
        only(common(),
             [](const std::string& name) {
                 return name == Property::visible || name == Property::enabled || name == Property::zoom || is_font_property(name) ||
                        name == Property::color || name == Property::text_align;
             }),
        only(decor(), [](const std::string& name) { return is_background_property(name) || name.starts_with("padding"); }),
    });
    const Color veil = Color::FromRgb(0, 0, 0, kVeilOpacity, clamped);
    overlay = with(std::move(overlay), Property::background_color, Fallback::Own(Value::Color(veil)));

    // Dialog: own place and size, without the layout in a parent.
    Defs dialog = join<PropertyDef>({
        {
            {Property::title, PropKind::Text, {}, by_default},
            {Property::title_background, PropKind::Color, {}, by_default},
        },
        only(common(),
             [](const std::string& name) {
                 return !name.starts_with("flex") && name != Property::grow && !name.starts_with("margin") && name != Property::tooltip &&
                        name != Property::markup;
             }),
        decor(),
    });
    dialog = with(std::move(dialog), Property::anchor, Fallback::Own(Value::Symbol(Keyword::center)));
    dialog = with(std::move(dialog), Property::background_color, Fallback::Own(Value::Symbol("background")));
    dialog = with(std::move(dialog), Property::border, thin_border());
    dialog = with(std::move(dialog), Property::padding, Fallback::Own(px(14)));
    dialog = with(std::move(dialog), Property::rounding, Fallback::Own(px(8)));

    // Appearance of the tooltips, given by the type style `Tooltip`: text and decoration, minimum and maximum size;
    // the color and the font of the virtual root, as a control.
    Defs tooltip = join<PropertyDef>({
        only(control_common(),
             [](const std::string& name) {
                 return is_font_property(name) || name == Property::color || name == Property::text_align || name.starts_with("min-") ||
                        name.starts_with("max-");
             }),
        {{Property::letter_spacing, PropKind::Number, {}, by_default}},
        decor(),
    });
    tooltip = with(std::move(tooltip), Property::text_align, by_default);
    tooltip = with(std::move(tooltip), Property::background_color, Fallback::Own(Value::Symbol("background")));
    tooltip = with(std::move(tooltip), Property::border, thin_border());
    tooltip = with(std::move(tooltip), Property::padding, Fallback::Own(Value::List({px(4), px(8)})));
    tooltip = with(std::move(tooltip), Property::rounding, Fallback::Own(px(4)));

    // Context menu: click that opens it, open state written by the host, frame of its menus, minimum and maximum
    // width; the color and the font of the virtual root, as a control. Out of the layout of its parent, like an
    // Overlay.
    Defs context_menu = join<PropertyDef>({
        {
            {Property::open_on, PropKind::Enum, {Keyword::right_click, Keyword::click}, by_default},
            {Property::open, PropKind::Bool, {}, by_default},
        },
        only(control_common(),
             [](const std::string& name) {
                 return is_font_property(name) || name == Property::color || name == Property::text_align || name == Property::min_width ||
                        name == Property::max_width;
             }),
        decor(),
    });
    context_menu = with(std::move(context_menu), Property::text_align, by_default);
    context_menu = with(std::move(context_menu), Property::background_color, Fallback::Own(Value::Symbol("control")));
    context_menu = with(std::move(context_menu), Property::border, thin_border());
    context_menu = with(std::move(context_menu), Property::padding, Fallback::Own(px(4)));
    context_menu = with(std::move(context_menu), Property::rounding, Fallback::Own(px(4)));

    // Row of a menu, MenuItem or Menu: text group inherited from the menu, height, visibility, padding, rounding and
    // background of the row.
    const auto menu_row = [&](Defs own) {
        Defs row = join<PropertyDef>({
            std::move(own),
            only(common(),
                 [](const std::string& name) {
                     return is_font_property(name) || name == Property::color || name == Property::text_align || name == Property::height ||
                            name == Property::visible || name == Property::enabled;
                 }),
            only(decor(),
                 [](const std::string& name) {
                     return name.starts_with("padding") || is_background_property(name) || name == Property::rounding;
                 }),
        });
        row = with(std::move(row), Property::height, Fallback::Own(px(24)));
        row = with(std::move(row), Property::padding, Fallback::Own(sides(8)));
        return with(std::move(row), Property::rounding, Fallback::Own(px(3)));
    };
    const Defs menu = menu_row({
        {Property::text, PropKind::Text, {}, by_default},
        {Property::markup, PropKind::Bool, {}, by_default},
        text_decoration(),
        {Property::icon, PropKind::Icon, {}, by_default},
    });
    // MenuItem: `checked` null for an item without a check mark, true or false for one that can have it.
    const Defs menu_item = menu_row({
        {Property::text, PropKind::Text, {}, by_default},
        {Property::markup, PropKind::Bool, {}, by_default},
        text_decoration(),
        {Property::icon, PropKind::Icon, {}, by_default},
        {Property::shortcut, PropKind::Text, {}, by_default},
        {Property::checked, PropKind::Bool, {}, by_default},
    });

    // Controls with their frame (rounding given) and their height or padding.
    const Defs combo_all =
        with(join<PropertyDef>({control_common(), control_padding(), control_frame(6), combo}), Property::height, Fallback::Own(px(22)));
    const Defs slider_all = join<PropertyDef>({control_common(), control_padding(), control_frame(3), slider});

    // Padding of a TextEdit: `3px 5px`, on one line as on several; on one line, the line is centered in the content.
    // It is the only control with a background, transparent by default.
    const Defs background = only(decor(), is_background_property);
    const Defs text_edit_all = with(join<PropertyDef>({control_common(), control_padding(), background, control_frame(3), text_edit}),
                                    Property::padding, Fallback::Own(Value::List({px(3), px(5)})));
    const Defs splitter = join<PropertyDef>({line, {{Property::thickness, PropKind::Length, {}, Fallback::Own(px(8))}}});

    // Tabs: a container with the index of the chosen tab, null when the engine keeps it, and the gap of the bar.
    const Defs tabs = join<PropertyDef>({
        common(),
        decor(),
        {
            {Property::gap, PropKind::Length, {}, by_default},
            {Property::value, PropKind::Number, {}, by_default},
        },
    });

    // Tab: its place in the bar, a title in its decoration; text group inherited by its page.
    Defs tab = join<PropertyDef>({
        {{Property::title, PropKind::Text, {}, by_default}},
        only(common(),
             [](const std::string& name) {
                 return is_font_property(name) || name == Property::color || name == Property::text_align || name == Property::visible ||
                        name == Property::enabled || name == Property::tooltip || name == Property::min_width || name == Property::markup ||
                        name == Property::max_width;
             }),
        decor(),
    });
    tab = with(std::move(tab), Property::padding, Fallback::Own(Value::List({px(4), px(12)})));

    // Tree: a container of TreeItem nodes, one row under the other, separated by the gap.
    const Defs tree = join<PropertyDef>({
        common(),
        decor(),
        {{Property::gap, PropKind::Length, {}, by_default}},
    });

    // TreeItem: its row, a text and an icon after its arrow, opened by the engine when `open` is null, selected by
    // the host; text group inherited by its row and its sub-items.
    Defs tree_item = join<PropertyDef>({
        {
            {Property::text, PropKind::Text, {}, by_default},
            {Property::markup, PropKind::Bool, {}, by_default},
            text_decoration(),
            {Property::icon, PropKind::Icon, {}, by_default},
            {Property::icon_size, PropKind::Length, {}, by_default},
            {Property::gap, PropKind::Length, {}, Fallback::Own(px(4))},
            {Property::open, PropKind::Bool, {}, by_default},
            {Property::selected, PropKind::Bool, {}, by_default},
        },
        only(common(),
             [](const std::string& name) {
                 return is_font_property(name) || name == Property::color || name == Property::text_align || name == Property::visible ||
                        name == Property::enabled || name == Property::tooltip || name == Property::height ||
                        name == Property::min_height || name == Property::max_height;
             }),
        decor(),
    });
    tree_item = with(std::move(tree_item), Property::padding, Fallback::Own(Value::List({px(2), px(4)})));
    tree_item = with(std::move(tree_item), Property::rounding, Fallback::Own(px(3)));

    // The types, in the order of the language.
    std::vector<std::unique_ptr<WidgetType>> types;
    types.push_back(make_type("Row", join<PropertyDef>({common(), decor(), box}), pointer));
    types.push_back(make_type("Column", join<PropertyDef>({common(), decor(), box}), pointer));
    types.push_back(make_type("Stack", join<PropertyDef>({common(), decor()}), pointer));
    types.push_back(make_type("Grid", join<PropertyDef>({common(), decor(), grid}), pointer));
    types.push_back(make_type("Scroll", join<PropertyDef>({common(), decor(), scroll}), pointer));
    types.push_back(make_type("Spacer", common(), pointer));
    types.push_back(make_type<LabelType>("Label", join<PropertyDef>({common(), label}), pointer));
    types.push_back(make_type<IconType>("Icon", join<PropertyDef>({common(), icon}), pointer));
    types.push_back(make_type<ImageType>("Image", join<PropertyDef>({common(), image}), pointer));
    types.push_back(make_type<SeparatorType>("Separator", join<PropertyDef>({line, separator}), pointer));
    types.push_back(make_type<ButtonType>("Button", button_all, pointer));
    types.push_back(make_type<ToggleType>("Toggle", join<PropertyDef>({control_common(), control_padding(), toggle}), change));
    types.push_back(make_type<ComboType>("Combo", combo_all, change));
    types.push_back(make_type<SliderType>("Slider", slider_all, join<std::string>({change, {"release"}})));
    types.push_back(make_type<TextEditType>("TextEdit", text_edit_all, join<std::string>({change, {"submit"}})));
    types.push_back(make_type<SplitterType>("Splitter", splitter, change));
    types.push_back(make_type<TabsType>("Tabs", tabs, change));
    types.push_back(make_type<TabType>("Tab", tab, pointer));
    types.push_back(make_type("Tree", tree, pointer));
    types.push_back(make_type<TreeItemType>("TreeItem", tree_item, change));
    types.push_back(make_type("Overlay", overlay, {"close"}, true));
    types.push_back(make_type<DialogType>("Dialog", dialog, {"close"}, true));
    types.push_back(make_type("ContextMenu", context_menu, {"change"}, true));
    types.push_back(make_type("Menu", menu, {}));
    types.push_back(make_type("MenuItem", menu_item, {"click"}));
    types.push_back(make_type("Tooltip", tooltip, {}));

    return types;
}

}   // namespace

// --------------------------------------------------------------------------
WidgetType::WidgetType(std::string name, std::vector<PropertyDef> properties, std::vector<std::string> events, const bool floating)
    : name_(std::move(name)), properties_(std::move(properties)), events_(std::move(events)), floating_(floating)
{
}

// --------------------------------------------------------------------------
bool WidgetType::accepts(const std::string& property) const
{
    return std::ranges::find(properties_, property, &PropertyDef::name) != properties_.end();
}

// --------------------------------------------------------------------------
bool WidgetType::has_event(const std::string& event) const
{
    return std::ranges::find(events_, event) != events_.end();
}

// --------------------------------------------------------------------------
const PropertyDef& WidgetType::property(const std::string& name) const
{
    const auto it = std::ranges::find(properties_, name, &PropertyDef::name);
    if (it == properties_.end()) {
        throw std::out_of_range("type " + name_ + ": no property " + name);
    }

    return *it;
}

// --------------------------------------------------------------------------
Rect content_rect(const Widget& widget)
{
    const auto& padding = widget.box.padding;
    const Rect& rect = widget.rect;

    return {
        .x = rect.x + padding[Box::Left],
        .y = rect.y + padding[Box::Top],
        .w = std::max(0.0f, rect.w - padding[Box::Right] - padding[Box::Left]),
        .h = std::max(0.0f, rect.h - padding[Box::Top] - padding[Box::Bottom]),
    };
}

// --------------------------------------------------------------------------
const Value& spacing_side(const Value& shorthand, const std::size_t side)
{
    // 1 value: all the sides; 2: vertical, horizontal; 3: top, horizontal, bottom; 4: top, right, bottom, left.
    const auto items = shorthand.items();
    switch (items.size()) {
        case 1:
            return items.front();
        case 2:
            if (side == Box::Top || side == Box::Bottom) {
                return items[0];
            }
            return items[1];
        case 3:
            if (side == Box::Left) {
                return items[Box::Right];
            }
            return items[side];
        case 4:
            return items[side];
        default:
            return shorthand;
    }
}

// --------------------------------------------------------------------------
float output_px(const Value& value, const float k)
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
Rect centered_square(const Rect& rect, const float size)
{
    return {
        .x = rect.x + (rect.w - size) / 2,
        .y = rect.y + (rect.h - size) / 2,
        .w = size,
        .h = size,
    };
}

// --------------------------------------------------------------------------
void stroke_border(Painter& painter, const Rect& rect, const FrameBorder& border)
{
    const auto& [widths, colors, rounding] = border;

    // Same width and color on the four sides: one rectangle stroked inside the frame, rounding included.
    const bool same_width = std::ranges::all_of(widths, [&](const float width) { return width == widths.front(); });
    const bool same_color = std::ranges::all_of(colors, [&](const Color color) { return color == colors.front(); });
    if (same_width && same_color) {
        const float width = widths.front();
        if (width > 0 && colors.front().visible()) {
            const float half = width / 2;
            const Rect stroked{
                .x = rect.x + half,
                .y = rect.y + half,
                .w = rect.w - width,
                .h = rect.h - width,
            };
            painter.rect(stroked, {},
                         {
                             .color = colors.front(),
                             .width = width,
                         },
                         Corners::all(std::max(0.0f, rounding - half)));
        }
        return;
    }

    // Otherwise one filled rectangle per side, without rounding.
    std::array<Rect, 4> sides;
    sides[Box::Top] = {rect.x, rect.y, rect.w, widths[Box::Top]};
    sides[Box::Right] = {rect.right() - widths[Box::Right], rect.y, widths[Box::Right], rect.h};
    sides[Box::Bottom] = {rect.x, rect.bottom() - widths[Box::Bottom], rect.w, widths[Box::Bottom]};
    sides[Box::Left] = {rect.x, rect.y, widths[Box::Left], rect.h};
    for (std::size_t side = 0; side < sides.size(); ++side) {
        if (widths[side] > 0 && colors[side].visible()) {
            painter.rect(sides[side], {colors[side]}, {}, {});
        }
    }
}

// --------------------------------------------------------------------------
void WidgetType::resolve_engine_colors(const ThemeOptions& colors)
{
    // A symbol that names a color of the engine: that color; any other value as it is.
    const auto resolve = [&colors](const Value& value) {
        if (value.is<Symbol>()) {
            if (const auto engine = find_engine_color(value.text())) {
                return Value::Color(colors.get(*engine));
            }
        }
        return value;
    };

    // Own fallbacks, each item of a list.
    for (PropertyDef& definition : properties_) {
        if (definition.fallback.kind != Fallback::Kind::Own) {
            continue;
        }
        Value& value = definition.fallback.value;
        if (value.is<Value::Values>()) {
            Value::Values items;
            for (const Value& item : value.items()) {
                items.push_back(resolve(item));
            }
            value = Value::List(items);
        }
        else {
            value = resolve(value);
        }
    }
}

// --------------------------------------------------------------------------
const std::vector<std::reference_wrapper<const WidgetType>>& builtin_types()
{
    return builtin_registry().types();
}

// --------------------------------------------------------------------------
const WidgetType& builtin_type(const std::string& name)
{
    if (const WidgetType* type = builtin_registry().find(name)) {
        return *type;
    }

    throw std::out_of_range("no builtin type " + name);
}

// --------------------------------------------------------------------------
const std::vector<PropertyDef>& common_properties()
{
    static const Defs defs = common();

    return defs;
}

// --------------------------------------------------------------------------
const WidgetType& markup_tag_type()
{
    static const WidgetType type("markup tag", markup_tag(), {});

    return type;
}

// --------------------------------------------------------------------------
TypeRegistry::TypeRegistry(const ThemeOptions& colors) : colors_(colors)
{
    for (std::unique_ptr<WidgetType>& type : make_builtin_types()) {
        add(std::move(type), Origin::Builtin);
    }
}

// --------------------------------------------------------------------------
void TypeRegistry::add(std::unique_ptr<WidgetType> type)
{
    add(std::move(type), Origin::Host);
}

// --------------------------------------------------------------------------
void TypeRegistry::add(std::unique_ptr<WidgetType> type, const Origin origin)
{
    // The type itself: a name with an uppercase letter, not known yet; only a builtin type may be floating.
    if (!type) {
        throw std::invalid_argument("add_type: null type");
    }
    const std::string& name = type->name();
    if (name.empty() || name.front() < 'A' || name.front() > 'Z') {
        throw std::invalid_argument("add_type: the name of a type starts with an uppercase letter: '" + name + "'");
    }
    if (contains(name)) {
        throw std::invalid_argument("add_type: type " + name + " already known");
    }
    const bool host = origin == Origin::Host;
    if (host && type->floating()) {
        throw std::invalid_argument("add_type: " + name + ": a type of the host cannot be floating");
    }

    // Fallbacks that can be resolved: a value of the virtual root, or a shorthand or a side of the language.
    for (const PropertyDef& definition : type->properties()) {
        const Fallback::Kind kind = definition.fallback.kind;
        if (kind == Fallback::Kind::Default || kind == Fallback::Kind::Inherited) {
            if (!virtual_root().props.contains(definition.name)) {
                throw std::invalid_argument("add_type: " + name + "." + definition.name +
                                            ": a property unknown to the language needs an own fallback");
            }
        }
        else if (host && (kind == Fallback::Kind::Shorthand || kind == Fallback::Kind::Side)) {
            // The builtin types define the shorthands and the sides; a type of the host only reuses them.
            const bool known = std::ranges::any_of(types_, [&](const WidgetType& known_type) {
                return known_type.accepts(definition.name) && known_type.property(definition.name).fallback.kind == kind;
            });
            if (!known) {
                throw std::invalid_argument("add_type: " + name + "." + definition.name + ": not a shorthand or a side of the language");
            }
        }
    }

    // Colors of the engine given to its own fallbacks, then kept.
    type->resolve_engine_colors(colors_);
    owned_.push_back(std::move(type));
    types_.emplace_back(*owned_.back());
}

// --------------------------------------------------------------------------
const WidgetType& TypeRegistry::at(const std::string& name) const
{
    if (const WidgetType* type = find(name)) {
        return *type;
    }

    throw std::out_of_range("no type " + name);
}

// --------------------------------------------------------------------------
const WidgetType* TypeRegistry::find(const std::string& name) const
{
    for (const auto& type : types_) {
        if (type.get().name() == name) {
            return &type.get();
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
const TypeRegistry& builtin_registry()
{
    static const TypeRegistry registry;

    return registry;
}

// --------------------------------------------------------------------------
const WidgetType& Widget::widget_type() const
{
    if (type_) {
        return *type_;
    }

    return builtin_type(type);
}

namespace {

// --------------------------------------------------------------------------
// Value of a side without a value of its own: from its shorthand, the whole value of `border` for a side of it.
// --------------------------------------------------------------------------
const Value& side_value(const Widget& widget, const std::string& property)
{
    for (const auto& [shorthand, sides] :
         {std::pair{&Property::margin, &Property::margin_sides}, std::pair{&Property::padding, &Property::padding_sides}}) {
        const auto it = std::ranges::find(*sides, property);
        if (it != sides->end()) {
            return spacing_side(get(widget, *shorthand), std::size_t(it - sides->begin()));
        }
    }

    return get(widget, Property::border);
}

// --------------------------------------------------------------------------
// Value of an inherited property: that of the nearest node from `node` up that accepts it, of the virtual root if
// none.
// --------------------------------------------------------------------------
const Value& inherited_value(const Widget* node, const std::string& property)
{
    for (; node; node = node->parent()) {
        if (node->widget_type().accepts(property)) {
            return get(*node, property);
        }
    }

    return virtual_root().props.at(property);
}

}   // namespace

// --------------------------------------------------------------------------
const Value& get(const Widget& widget, const std::string& property)
{
    // Value written on the node.
    if (const Value* written = widget.props.find(property)) {
        return *written;
    }

    // Otherwise, the fallback of its type.
    const Fallback& fallback = widget.widget_type().property(property).fallback;
    switch (fallback.kind) {
        case Fallback::Kind::Own:
            return fallback.value;
        case Fallback::Kind::Inherited:
            return inherited_value(widget.parent(), property);
        case Fallback::Kind::Default:
            return virtual_root().props.at(property);
        case Fallback::Kind::Side:
            return side_value(widget, property);
        case Fallback::Kind::Shorthand:
            break;
    }

    throw std::invalid_argument("get: " + property + " is a shorthand, written into the properties it covers");
}

// --------------------------------------------------------------------------
const Widget& default_virtual_root()
{
    static const Widget root = [] {
        Widget widget;
        widget.type = "virtual root";

        // A value for each property that a node keeps.
        Properties& properties = widget.props;
        const Value zero = Value::Number(0);
        properties[Property::align] = Value::Symbol(Keyword::stretch);
        properties[Property::anchor] = Value::Symbol(Keyword::top_left);
        properties[Property::background_color] = Value::Color(Color::rgb(0, 0, 0, 0));
        properties[Property::background_image] = Value::Null();
        properties[Property::background_origin] = Value::Symbol(Keyword::padding_box);
        properties[Property::background_position_x] = Value::Percent(0);
        properties[Property::background_position_y] = Value::Percent(0);
        properties[Property::background_repeat] = Value::Symbol(Keyword::repeat);
        properties[Property::background_size] = Value::Symbol(Keyword::auto_);
        properties[Property::border] = zero;
        properties[Property::box_color] = Value::Symbol("primary");
        properties[Property::cell_height] = zero;
        properties[Property::checked] = Value::Null();
        properties[Property::color] = Value::Symbol("foreground");
        properties[Property::columns] = Value::Number(1);
        properties[Property::content_align] = Value::Symbol(Keyword::center);
        properties[Property::direction] = Value::Symbol(Keyword::vertical);
        properties[Property::fit] = Value::Symbol(Keyword::contain);
        properties[Property::flex_basis] = Value::Symbol(Keyword::auto_);
        properties[Property::flex_grow] = zero;
        properties[Property::flex_shrink] = zero;
        properties[Property::font_name] = Value::Symbol("ui");
        properties[Property::font_size] = px(14);
        properties[Property::font_style] = Value::Symbol(Keyword::normal);
        properties[Property::font_weight] = Value::Symbol(Keyword::regular);
        properties[Property::gap] = zero;
        properties[Property::height] = Value::Symbol(Keyword::auto_);
        properties[Property::icon] = Value::Null();
        properties[Property::icon_size] = px(13);
        properties[Property::image] = Value::Null();
        properties[Property::items] = Value::Null();
        properties[Property::justify] = Value::Symbol(Keyword::start);
        properties[Property::length] = zero;
        properties[Property::letter_spacing] = zero;
        properties[Property::margin] = zero;
        properties[Property::markup] = Value::Bool(false);
        properties[Property::max] = Value::Number(100);
        properties[Property::max_height] = Value::Null();
        properties[Property::max_width] = Value::Null();
        properties[Property::min] = zero;
        properties[Property::min_height] = zero;
        properties[Property::min_width] = zero;
        properties[Property::multiline] = Value::Bool(false);
        properties[Property::opacity] = Value::Number(1);
        properties[Property::open] = Value::Null();
        properties[Property::open_on] = Value::Symbol(Keyword::right_click);
        properties[Property::orientation] = Value::Symbol(Keyword::horizontal);
        properties[Property::overflow] = Value::Symbol(Keyword::ellipsis);
        properties[Property::padding] = zero;
        properties[Property::placeholder] = Value::String("");
        properties[Property::rounding] = zero;
        properties[Property::selected] = Value::Bool(false);
        properties[Property::shortcut] = Value::String("");
        properties[Property::size] = px(16);
        properties[Property::step] = Value::Number(1);
        properties[Property::stroke] = Value::Number(2);
        properties[Property::text] = Value::String("");
        properties[Property::text_align] = Value::Symbol(Keyword::left);
        properties[Property::text_decoration] = Value::Symbol(Keyword::none);
        properties[Property::thickness] = px(1);
        properties[Property::title] = Value::String("");
        properties[Property::title_background] = Value::Symbol("control");
        properties[Property::tooltip] = Value::String("");
        properties[Property::value] = Value::Null();
        properties[Property::visible] = Value::Bool(true);
        properties[Property::enabled] = Value::Bool(true);
        properties[Property::width] = Value::Symbol(Keyword::auto_);
        properties[Property::x] = zero;
        properties[Property::y] = zero;
        properties[Property::zoom] = Value::Number(1);

        return widget;
    }();

    return root;
}

namespace {

thread_local const Widget* current_virtual_root = nullptr;

}   // namespace

// --------------------------------------------------------------------------
const Widget& virtual_root()
{
    if (current_virtual_root) {
        return *current_virtual_root;
    }

    return default_virtual_root();
}

// --------------------------------------------------------------------------
VirtualRootScope::VirtualRootScope(const Widget& root) : previous_(current_virtual_root)
{
    current_virtual_root = &root;
}

// --------------------------------------------------------------------------
VirtualRootScope::~VirtualRootScope()
{
    current_virtual_root = previous_;
}

}   // namespace sle
