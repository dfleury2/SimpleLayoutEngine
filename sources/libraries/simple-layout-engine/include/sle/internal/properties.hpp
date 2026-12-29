#pragma once

#include <sle/internal/value.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <unordered_map>

namespace sle {

// --------------------------------------------------------------------------
// Names of the builtin properties, created once: the engine reads a property with one of them rather than
// with a literal, which would build a std::string at each call.
// --------------------------------------------------------------------------
struct Property
{
    static inline const std::string align = "align";
    static inline const std::string anchor = "anchor";
    static inline const std::string background = "background";
    static inline const std::string background_color = "background-color";
    static inline const std::string background_image = "background-image";
    static inline const std::string background_origin = "background-origin";
    static inline const std::string background_position = "background-position";
    static inline const std::string background_position_x = "background-position-x";
    static inline const std::string background_position_y = "background-position-y";
    static inline const std::string background_repeat = "background-repeat";
    static inline const std::string background_size = "background-size";
    static inline const std::string border = "border";
    static inline const std::string border_bottom = "border-bottom";
    static inline const std::string border_left = "border-left";
    static inline const std::string border_right = "border-right";
    static inline const std::string border_top = "border-top";
    static inline const std::string box_color = "box-color";
    static inline const std::string cell_height = "cell-height";
    static inline const std::string color = "color";
    static inline const std::string checked = "checked";
    static inline const std::string columns = "columns";
    static inline const std::string content_align = "content-align";
    static inline const std::string direction = "direction";
    static inline const std::string enabled = "enabled";
    static inline const std::string fit = "fit";
    static inline const std::string flex = "flex";
    static inline const std::string flex_basis = "flex-basis";
    static inline const std::string flex_grow = "flex-grow";
    static inline const std::string flex_shrink = "flex-shrink";
    static inline const std::string font = "font";
    static inline const std::string font_name = "font-name";
    static inline const std::string font_size = "font-size";
    static inline const std::string font_style = "font-style";
    static inline const std::string font_weight = "font-weight";
    static inline const std::string gap = "gap";
    static inline const std::string grow = "grow";
    static inline const std::string height = "height";
    static inline const std::string icon = "icon";
    static inline const std::string icon_size = "icon-size";
    static inline const std::string image = "image";
    static inline const std::string items = "items";
    static inline const std::string justify = "justify";
    static inline const std::string length = "length";
    static inline const std::string letter_spacing = "letter-spacing";
    static inline const std::string margin = "margin";
    static inline const std::string margin_bottom = "margin-bottom";
    static inline const std::string margin_left = "margin-left";
    static inline const std::string margin_right = "margin-right";
    static inline const std::string margin_top = "margin-top";
    static inline const std::string markup = "markup";
    static inline const std::string max = "max";
    static inline const std::string max_height = "max-height";
    static inline const std::string max_width = "max-width";
    static inline const std::string min = "min";
    static inline const std::string min_height = "min-height";
    static inline const std::string min_width = "min-width";
    static inline const std::string multiline = "multiline";
    static inline const std::string opacity = "opacity";
    static inline const std::string open = "open";
    static inline const std::string open_on = "open-on";
    static inline const std::string orientation = "orientation";
    static inline const std::string overflow = "overflow";
    static inline const std::string padding = "padding";
    static inline const std::string padding_bottom = "padding-bottom";
    static inline const std::string padding_left = "padding-left";
    static inline const std::string padding_right = "padding-right";
    static inline const std::string padding_top = "padding-top";
    static inline const std::string placeholder = "placeholder";
    static inline const std::string rounding = "rounding";
    static inline const std::string selected = "selected";
    static inline const std::string shortcut = "shortcut";
    static inline const std::string size = "size";
    static inline const std::string step = "step";
    static inline const std::string stroke = "stroke";
    static inline const std::string text = "text";
    static inline const std::string text_align = "text-align";
    static inline const std::string text_decoration = "text-decoration";
    static inline const std::string thickness = "thickness";
    static inline const std::string title = "title";
    static inline const std::string title_background = "title-background";
    static inline const std::string tooltip = "tooltip";
    static inline const std::string value = "value";
    static inline const std::string visible = "visible";
    static inline const std::string width = "width";
    static inline const std::string x = "x";
    static inline const std::string y = "y";
    static inline const std::string zoom = "zoom";

    // Sides of `margin`, `padding` and `border`, in the order top, right, bottom, left.
    static inline const std::array<std::string, 4> margin_sides = {margin_top, margin_right, margin_bottom, margin_left};
    static inline const std::array<std::string, 4> padding_sides = {padding_top, padding_right, padding_bottom, padding_left};
    static inline const std::array<std::string, 4> border_sides = {border_top, border_right, border_bottom, border_left};
};

// --------------------------------------------------------------------------
// Keywords of the builtin properties, created once: values allowed by a property of kind PropKind::Enum
// (`left`, `center`, `stretch`…), and `auto`. Not to be confused with the keywords of the grammar
// (`import`, `style`, `if`…).
// --------------------------------------------------------------------------
struct Keyword
{
    static inline const std::string auto_ = "auto";
    static inline const std::string bold = "bold";
    static inline const std::string both = "both";
    static inline const std::string bottom = "bottom";
    static inline const std::string bottom_left = "bottom-left";
    static inline const std::string bottom_right = "bottom-right";
    static inline const std::string center = "center";
    static inline const std::string click = "click";
    static inline const std::string clip = "clip";
    static inline const std::string contain = "contain";
    static inline const std::string content_box = "content-box";
    static inline const std::string cover = "cover";
    static inline const std::string ellipsis = "ellipsis";
    static inline const std::string end = "end";
    static inline const std::string fill = "fill";
    static inline const std::string horizontal = "horizontal";
    static inline const std::string italic = "italic";
    static inline const std::string left = "left";
    static inline const std::string line_through = "line-through";
    static inline const std::string no_repeat = "no-repeat";
    static inline const std::string none = "none";
    static inline const std::string normal = "normal";
    static inline const std::string overline = "overline";
    static inline const std::string padding_box = "padding-box";
    static inline const std::string regular = "regular";
    static inline const std::string repeat = "repeat";
    static inline const std::string repeat_x = "repeat-x";
    static inline const std::string repeat_y = "repeat-y";
    static inline const std::string right = "right";
    static inline const std::string right_click = "right-click";
    static inline const std::string space_between = "space-between";
    static inline const std::string start = "start";
    static inline const std::string stretch = "stretch";
    static inline const std::string top = "top";
    static inline const std::string top_left = "top-left";
    static inline const std::string top_right = "top-right";
    static inline const std::string underline = "underline";
    static inline const std::string vertical = "vertical";
};

// --------------------------------------------------------------------------
// Properties of a widget, by name: values after styles, conditions and states.
// --------------------------------------------------------------------------
class Properties
{
  public:
    using Map = std::unordered_map<std::string, Value>;
    using iterator = Map::iterator;
    using const_iterator = Map::const_iterator;

    // Value of the property `name`, or nullptr if it is not written.
    [[nodiscard]] const Value* find(const std::string& name) const
    {
        const auto it = values_.find(name);
        return it != values_.end() ? &it->second : nullptr;
    }

    [[nodiscard]] bool contains(const std::string& name) const { return values_.contains(name); }
    [[nodiscard]] const Value& at(const std::string& name) const { return values_.at(name); }
    Value& operator[](const std::string& name) { return values_[name]; }

    bool erase(const std::string& name) { return values_.erase(name) > 0; }
    iterator erase(const_iterator it) { return values_.erase(it); }
    void clear() { values_.clear(); }

    [[nodiscard]] std::size_t size() const { return values_.size(); }
    [[nodiscard]] bool empty() const { return values_.empty(); }

    [[nodiscard]] iterator begin() { return values_.begin(); }
    [[nodiscard]] iterator end() { return values_.end(); }
    [[nodiscard]] const_iterator begin() const { return values_.begin(); }
    [[nodiscard]] const_iterator end() const { return values_.end(); }

  private:
    Map values_;
};

}   // namespace sle
