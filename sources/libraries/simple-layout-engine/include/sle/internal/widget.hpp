#pragma once

#include <sle/engine.hpp>
#include <sle/internal/ast.hpp>
#include <sle/internal/markup.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/scroll.hpp>
#include <sle/internal/value.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Widget tree of a frame: properties evaluated by the Builder, boxes and rectangles computed by the Renderer.
namespace sle {

class WidgetType;
class TypeRegistry;
struct Widget;

// --------------------------------------------------------------------------
// Resolved length: automatic, output pixels or percentage of the inner size of the parent.
// --------------------------------------------------------------------------
struct Length
{
    enum class Kind { Auto, Px, Percent };
    Kind kind = Kind::Auto;
    float value = 0;

    std::optional<float> resolve(float parent) const
    {
        if (kind == Kind::Px)
            return value;
        if (kind == Kind::Percent && std::isfinite(parent))
            return value * parent / 100.0f;
        return std::nullopt;
    }
};

// --------------------------------------------------------------------------
// Layout and appearance properties of a widget, in output pixels (scale and zoom applied), inherited values
// included.
// --------------------------------------------------------------------------
struct Box
{
    enum class Align { Start, Center, End, Stretch };
    enum class Justify { Start, Center, End, SpaceBetween };
    enum class TextAlign { Left, Center, Right };

    // Index of a side in `margin`, `padding`, `border` and `border_color`.
    enum Side { Top = 0, Right = 1, Bottom = 2, Left = 3 };

    float k = 1;      // output pixels per px
    float zoom = 1;   // cumulative zoom
    bool visible = true;
    bool enabled = true;   // `enabled`, and those of all the nodes that contain it
    Length width, height, min_w, max_w, min_h, max_h;
    float grow = 0, shrink = 0;
    Length basis;
    float margin[4] = {};    // top, right, bottom, left
    float padding[4] = {};   //
    float border[4] = {};    //
    Color border_color[4];
    Color background{0, 0, 0, 0};
    bool background_image = false;   // one background image at least
    float rounding = 0;
    float gap = 0;
    Align align = Align::Stretch;
    Justify justify = Justify::Start;

    // Inherited
    std::string family;
    FontWeight weight = FontWeight::Regular;
    FontStyle style = FontStyle::Normal;
    float font_size = 12;    // size written in the file (before scale)
    bool font_dpx = false;   // size in output pixels, without scale or zoom
    Font font;
    Color color;
    TextAlign text_align = TextAlign::Left;
};

// --------------------------------------------------------------------------
// Offset of an aligned text, from the left, when `room` is the remaining width.
// --------------------------------------------------------------------------
[[nodiscard]] constexpr float align_offset(Box::TextAlign align, float room)
{
    return align == Box::TextAlign::Center ? room * 0.5f : align == Box::TextAlign::Right ? room : 0.0f;
}

// --------------------------------------------------------------------------
// Splitter between two children of a Row or a Column: resized node, its size on the axis of the parent and
// its bounds, in output pixels. `direction`: 1 if the node is before the Splitter, -1 if it is after.
// --------------------------------------------------------------------------
struct SplitInfo
{
    Axis axis = Axis::X;
    std::string target;
    float size = 0, min = 0, max = 0;
    float direction = 1;
};

// --------------------------------------------------------------------------
// Placed Dialog, in output pixels: title bar, cross (empty without a handler of `close`), top-left corner
// before any move, and bounds of its top-left corner that keep it in the root.
// --------------------------------------------------------------------------
struct DialogInfo
{
    Rect title, close;
    Vec2 place, min, max;
};

// --------------------------------------------------------------------------
// Handler of a widget. `computed`: computation of each argument of `computed_args` from the value of the
// event; valid as long as the program, the data and the log given to build_tree live.
// --------------------------------------------------------------------------
struct WidgetHandler : EventHandler
{
    WidgetHandler() = default;
    WidgetHandler(EventHandler h) : EventHandler(std::move(h)) {}

    std::vector<std::function<nlohmann::json(const nlohmann::json& value)>> computed;
};

// --------------------------------------------------------------------------
// Property of a state block.
// --------------------------------------------------------------------------
struct StateProp
{
    ast::State state = ast::State::None;
    std::string name;
    Value value;
};

// --------------------------------------------------------------------------
// Text of a node with its tags (`markup`), read by the Builder. Each tag is a Widget of type markup_tag_type() that has
// no place in the tree: its properties are those of its style, its Box the font, the color and the frame of its runs.
// --------------------------------------------------------------------------
struct MarkupText
{
    std::string source;                                // value of `text`, of `tooltip`, or one of the `items`
    std::vector<Widget> tags;                          // in the order of their opening
    std::vector<std::optional<std::size_t>> parents;   // of each tag: the tag that contains it, before it; none: the node
    std::vector<MarkupRun> runs;                       // MarkupRun::tag: index in `tags`
};

// --------------------------------------------------------------------------
// Widget evaluated for a frame: properties after styles and conditions, concrete children.
// The parent is linked by link_parents(), after build_tree(): from then on, the vectors `children` and `floating`
// no longer change during the frame, since a reallocation would leave the parents of the children dangling. A copy
// or a move of a linked tree must be linked again.
// --------------------------------------------------------------------------
struct Widget
{
    std::string type;
    std::string path;
    ast::Pos pos;
    Properties props;
    std::vector<Widget> children;
    std::vector<Widget> floating;     // Overlay, Dialog and ContextMenu nodes written in this node, out of its layout
    std::size_t floating_order = 0;   // Overlay, Dialog, ContextMenu: rank in the reading order of the file
    std::vector<WidgetHandler> handlers;

    // Properties of the state blocks, in writing order; state applied to `props`, and `props` without it.
    // `checked`: the Tab is the chosen one of its Tabs (choose_tabs), the TreeItem is selected (open_tree_items), the
    // value of the Toggle or the `checked` of the MenuItem is true (apply_states); applied with the state as
    // `checked_applied`. `focused`: the TextEdit has the focus and is enabled, applied as `focused_applied`.
    std::vector<StateProp> states;
    ast::State state = ast::State::None;
    bool checked = false;
    bool checked_applied = false;
    bool focused = false;
    bool focused_applied = false;
    std::optional<Properties> base_props;

    // Texts read with their tags, `text`, `tooltip` and `items`: those of `props` and of the state blocks; empty without
    // `markup`.
    std::vector<MarkupText> markups;

    // TreeItem: its sub-items are shown (open_tree_items).
    bool open = false;

    // Layout
    Box box;
    Rect rect;
    float measured_w = 0, measured_h = 0;
    std::optional<ScrollLayout> scroll;   // Scroll: visible part and bars
    std::optional<SplitInfo> split;       // Splitter, empty if it has no neighbor to resize
    std::optional<DialogInfo> dialog;     // Dialog

    // Node in which this one is written (Overlay and Dialog included); nullptr for the root, or before link_parents().
    [[nodiscard]] const Widget* parent() const { return parent_; }
    [[nodiscard]] bool is_root() const { return parent_ == nullptr; }

    // Type of the node, linked by link_parents(); before, or for a node built by hand, found by its name `type`,
    // which must then be that of a builtin type (std::out_of_range otherwise).
    [[nodiscard]] const WidgetType& widget_type() const;

  private:
    // Links the tags of its texts to one another and to it.
    void link_markups();

    const Widget* parent_ = nullptr;
    const WidgetType* type_ = nullptr;

    friend void link_parents(Widget& root, const TypeRegistry& types);
    friend void relink_parents(Widget& root);
};

// --------------------------------------------------------------------------
// Links each node of the tree to its parent, `root` having none, and to its type in `types` (none for a type that is
// not there); to be called once the tree is built. The tree must not outlive `types`.
// --------------------------------------------------------------------------
void link_parents(Widget& root, const TypeRegistry& types);
void link_parents(Widget& root);   // builtin types

// --------------------------------------------------------------------------
// Links again each node of a copy of a linked tree to its parent, `root` having none, keeping its type.
// --------------------------------------------------------------------------
void relink_parents(Widget& root);

// --------------------------------------------------------------------------
// Open Overlay nodes of the tree, from the lowest to the topmost: visible, like all the nodes that contain
// them, in the reading order of the file.
// --------------------------------------------------------------------------
std::vector<const Widget*> open_overlays(const Widget& root);

// --------------------------------------------------------------------------
// Open Dialog nodes of the layer of `base` (the root or an Overlay), from the back to the front, without those
// of the Overlay nodes it contains. `order`: paths from the back to the front; those that are not in it come
// first, in the reading order of the file. A nested Dialog directly follows the one that contains it.
// --------------------------------------------------------------------------
std::vector<const Widget*> open_dialogs(const Widget& base, std::span<const std::string> order);

}   // namespace sle
