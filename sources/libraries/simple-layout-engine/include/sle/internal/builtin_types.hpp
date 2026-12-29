#pragma once

#include <sle/internal/widget_type.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Builtin types that measure and draw themselves, and react to the pointer: for each one, the struct of what it
// needs to draw a node, filled by get(), then the type (src/types/).
namespace sle {

struct EditLayout;   // text_edit.hpp

// --------------------------------------------------------------------------
// Length in output pixels: dpx as they are, px multiplied by `k`; 0 for a value that is not a number.
// --------------------------------------------------------------------------
float output_px(const Value& value, float k);

// --------------------------------------------------------------------------
// Square of side `size` centered in `rect`.
// --------------------------------------------------------------------------
[[nodiscard]] Rect centered_square(const Rect& rect, float size);

// --------------------------------------------------------------------------
// Separator: a line that fills its rectangle.
// --------------------------------------------------------------------------
struct SeparatorLook
{
    Color color;
};

// --------------------------------------------------------------------------
class SeparatorType : public WidgetType
{
  public:
    explicit SeparatorType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] SeparatorLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
};

// --------------------------------------------------------------------------
// Label: a text in its rectangle. The color and the alignment are inherited: those of the Box.
// --------------------------------------------------------------------------
struct LabelLook
{
    std::string text;
    Font font;     // that of the Box, with the letter-spacing in pixels
    Color color;   // with the opacity
    Box::TextAlign align = Box::TextAlign::Left;
    bool ellipsis = true;   // overflow: ellipsis, otherwise clip
};

// --------------------------------------------------------------------------
// Lines of a text, one per line feed (a final line feed gives an empty last line).
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<std::string_view> text_lines(std::string_view text);

// --------------------------------------------------------------------------
class LabelType : public WidgetType
{
  public:
    explicit LabelType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] LabelLook look(const Widget& widget) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
};

// --------------------------------------------------------------------------
// Icon: an icon registered by the host in the square centered in its rectangle.
// --------------------------------------------------------------------------
struct IconLook
{
    std::string icon;
    Color color;   // inherited, with the opacity
    float stroke = 2;
};

// --------------------------------------------------------------------------
class IconType : public WidgetType
{
  public:
    explicit IconType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] IconLook look(const Widget& widget) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
};

// --------------------------------------------------------------------------
// Image: an image of a file or of the host, fitted in its rectangle, cut at it.
// --------------------------------------------------------------------------
struct ImageLook
{
    ImagePtr image;   // null: nothing drawn
    ImageFill fill;
};

// --------------------------------------------------------------------------
class ImageType : public WidgetType
{
  public:
    explicit ImageType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] ImageLook look(const Widget& widget, const DrawContext& context) const;

    // Natural size of the image: the renderer makes the size that is not written follow its proportions.
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
};

// --------------------------------------------------------------------------
// Splitter: a line across its rectangle, wider and of the muted color under the pointer, unless a state writes
// its color.
// --------------------------------------------------------------------------
struct SplitterLook
{
    Color color;
    float thickness = 1;   // of the line, in output pixels
};

// --------------------------------------------------------------------------
// Size of the neighbor of a Splitter dragged by `delta` on its axis from the press, where the size was
// `size_at_press`: moved in the direction of the neighbor, kept within its bounds.
// --------------------------------------------------------------------------
[[nodiscard]] float splitter_dragged_size(const SplitInfo& split, float size_at_press, float delta);

// --------------------------------------------------------------------------
class SplitterType : public WidgetType
{
  public:
    static constexpr float kThickness = 1;         // thickness of the line, in px
    static constexpr float kActiveThickness = 2;   // thickness of the line under the pointer, in px
    static constexpr float kMinChange = 0.01f;     // smallest change of size applied, in output pixels

    explicit SplitterType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] SplitterLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override;
    void drag(const Widget& widget, PointerContext& context) const override;
};

// --------------------------------------------------------------------------
// Toggle: a box, filled with the primary color when checked, then its text.
// --------------------------------------------------------------------------
struct ToggleLook
{
    bool checked = false;
    std::string text;
    Color color;   // inherited: text, and frame of the empty box
    Box::TextAlign align = Box::TextAlign::Left;
    Color mark;        // `box-color`: filled box
    float frame = 1;   // thickness of the frame of the empty box: 1dpx
};

// --------------------------------------------------------------------------
class ToggleType : public WidgetType
{
  public:
    static constexpr float kBox = 13, kGap = 5;    // size of the box and gap before the text, in px
    static constexpr float kRounding = 3;          // radius of the corners of the box, in px
    static constexpr float kFrameOpacity = 0.4f;   // of the frame of the empty box

    explicit ToggleType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] ToggleLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override { context.capture(widget, false); }
    void release(const Widget& widget, bool over, PointerContext& context) const override;
};

// --------------------------------------------------------------------------
// Slider: its border drawn by the Renderer, a triangle at each end, the value in the middle with the decimals of
// `step` or of `min`.
// --------------------------------------------------------------------------
struct SliderLook
{
    std::string shown;   // value as displayed
    Color color;         // inherited: value
    Box::TextAlign align = Box::TextAlign::Left;
    Color arrows;   // triangles
};

// --------------------------------------------------------------------------
// Fraction of the width of the Slider `rect` under the pointer at `pointer_x`: 0 at the left edge, 1 at the
// right one, kept between them; 0 for a rectangle without width.
// --------------------------------------------------------------------------
[[nodiscard]] double slider_fraction(float pointer_x, const Rect& rect);

// --------------------------------------------------------------------------
class SliderType : public WidgetType
{
  public:
    static constexpr float kWidth = 110, kHeight = 16;   // size of the content, in px
    static constexpr float kArrowWidth = 5;              // width of a triangle, in px
    static constexpr float kArrowHalfHeight = 4;         // half the height of a triangle, at most, in px
    static constexpr float kArrowGap = 5;                // between a triangle and the value, in px

    explicit SliderType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] SliderLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override { context.capture(widget, true); }
    void drag(const Widget& widget, PointerContext& context) const override;
    void release(const Widget& widget, bool over, PointerContext& context) const override;
};

// --------------------------------------------------------------------------
// Combo: a field with the chosen item and a chevron, then its border; its open list, framed by the top border, is
// drawn above all the rest.
// --------------------------------------------------------------------------
struct ComboLook
{
    std::vector<std::string> items;
    std::size_t index = 0;   // chosen item, kept in the list
    Color color;             // inherited: text of the items
    Box::TextAlign align = Box::TextAlign::Left;
    Color background;   // of the field and of the list
    Color border;       // background of the item under the pointer
    Color arrow;        // chevron
};

// --------------------------------------------------------------------------
class ComboType : public WidgetType
{
  public:
    static constexpr float kChevronSpace = 16;           // chevron and its gap after the text, in px
    static constexpr float kChevron = 10;                // size of the chevron, in px
    static constexpr float kChevronGap = 1;              // between the text and the chevron, in px
    static constexpr float kChevronStroke = 2.4f;        // thickness of the stroke of the chevron
    static constexpr float kListRounding = 3;            // radius of the corners of the open list, in px
    static constexpr float kCurrentItemOpacity = 0.5f;   // of the background of the chosen item in the list

    explicit ComboType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] ComboLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override { context.capture(widget, false); }
    void release(const Widget& widget, bool over, PointerContext& context) const override;
    [[nodiscard]] bool draws_decor() const override { return true; }

    // Open list of `combo` in `area`, the rectangle of the root; on an interactive output only.
    void draw_list(const Widget& combo, const Rect& area, DrawContext& context) const;
};

// --------------------------------------------------------------------------
// TextEdit: its background, its border, of the primary color with the focus, the text with its selection and its
// caret when it has the focus, or its `placeholder` when there is no text, the bars of a multiline text that
// overflows.
// --------------------------------------------------------------------------
struct TextEditLook
{
    std::string text;          // being edited when focused, otherwise the value
    std::string placeholder;   // shown in place of an empty text, empty if there is a text
    bool focused = false;
    bool accent_frame = false;   // focused, and its :focus block does not write the border
    bool multiline = false;
    Color color;               // inherited: text and caret
    Color placeholder_color;   // color `muted` of the engine
    Color accent;              // border with the focus, selection at 35%
};

// --------------------------------------------------------------------------
// Part of a line of a TextEdit covered by the selection, from the left of the line, in output pixels.
// --------------------------------------------------------------------------
struct LineSelection
{
    float left = 0;
    float right = 0;

    [[nodiscard]] bool empty() const { return right <= left; }
};

// --------------------------------------------------------------------------
// Selection [`first`, `last`) of the text on its line `line`, which starts at `line_begin` in the text; empty
// when they do not meet. A selection that goes on after the line also covers a small width after its end:
// that of the selected line feed.
// --------------------------------------------------------------------------
[[nodiscard]] LineSelection line_selection(const FontMetrics& metrics, const Font& font, std::string_view line, std::size_t line_begin,
                                           std::size_t first, std::size_t last);

// --------------------------------------------------------------------------
class TextEditType : public WidgetType
{
  public:
    static constexpr float kWidth = 150, kHeight = 16;   // size of the content, in px, multiline or not
    static constexpr float kSelectionOpacity = 0.35f;    // of the accent color under the selection
    static constexpr float kLineFeedWidth = 0.3f;        // width of a selected line feed, in font sizes

    explicit TextEditType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] TextEditLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override { context.focus(widget); }
    [[nodiscard]] bool draws_decor() const override { return true; }

  private:
    // Lines of the placeholder at the place of those of the text, cut with an ellipsis.
    static void draw_placeholder(const Widget& widget, const TextEditLook& appearance, const EditLayout& layout, DrawContext& context);
};

// --------------------------------------------------------------------------
// Button: its background and its border are drawn by the Renderer, from the Box; without children, its icon
// then its text, together centered or aligned.
// --------------------------------------------------------------------------
struct ButtonLook
{
    std::string text;
    std::string icon;
    float icon_size = 0;                             // in output pixels, 0 without icon
    float gap = 0;                                   // between the icon and the text, in output pixels
    Box::TextAlign align = Box::TextAlign::Center;   // `text-align` written on the Button, otherwise `content-align`
    Color color;                                     // inherited: icon and text

    // Width of the content: the icon, the gap if there are both an icon and a text, then the text, `text_width` wide.
    [[nodiscard]] float content_width(float text_width) const;

    // Left edge of the content in the button `rect`, from `align`: against the left or right padding
    // (inside the border when it takes space), or centered in the whole button.
    [[nodiscard]] float content_left(const Rect& rect, const Box& box, bool border_takes_space, float width) const;
};

// --------------------------------------------------------------------------
class ButtonType : public WidgetType
{
  public:
    static constexpr float kIconStroke = 2;   // thickness of the stroke of the icon

    explicit ButtonType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] ButtonLook look(const Widget& widget) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
};

// --------------------------------------------------------------------------
// Dialog: its background, its title bar (background, title, cross if it closes, line), then its border.
// --------------------------------------------------------------------------
struct DialogLook
{
    std::string title;
    Color background;   // from the Box
    Color title_background;
    Color color;   // inherited: title
    Color cross;
    Color line;   // under the title bar: color and width of the top border
    float line_width = 1;
};

// --------------------------------------------------------------------------
class DialogType : public WidgetType
{
  public:
    static constexpr float kTitleIndent = 14, kCloseIcon = 14;    // space before the title, size of the cross, in px
    static constexpr float kTitleHeight = 28, kTitleMargin = 4;   // minimum height of the title bar, space above and
                                                                  // below the title, in px
    static constexpr float kCrossStroke = 2.4f;                   // thickness of the stroke of the icon `close`
    static constexpr float kCrossLineWidth = 1.4f;                // thickness of the diagonals, in px
    static constexpr float kCrossMargin = 0.25f;                  // space around the diagonals, in widths of the cross

    // Height of the title bar, in output pixels; also the width of the cross that closes it.
    [[nodiscard]] static float title_height(const Widget& dialog);

    // Cross that closes a Dialog, in `rect`: the icon `close` registered by the host, otherwise two diagonals.
    static void draw_cross(DrawContext& context, const Rect& rect, Color color, float k);

    explicit DialogType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] DialogLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool draws_decor() const override { return true; }
};

// --------------------------------------------------------------------------
// Tab: its title in its place in the bar, then the mark of the chosen tab at its bottom.
// --------------------------------------------------------------------------
struct TabLook
{
    std::string title;
    Color color;                                     // inherited: title
    Box::TextAlign align = Box::TextAlign::Center;   // `text-align` written on the Tab, otherwise centered
    bool marked = false;                             // chosen, without a :checked block that writes the border
    Color mark;
    float mark_height = 2;   // in output pixels
};

// --------------------------------------------------------------------------
// Index of `tab` among the Tab children of its parent, in writing order; 0 without parent.
// --------------------------------------------------------------------------
[[nodiscard]] std::size_t tab_index(const Widget& tab);

// --------------------------------------------------------------------------
// Index of the tab shown by `tabs`, among its Tab children: its `value` when it is not null, otherwise `kept`, the
// index kept by the engine; brought back within the bounds, then the first visible tab if that one is not visible.
// Nothing without a visible tab. The tree must be linked (link_parents).
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::size_t> shown_tab(const Widget& tabs, std::size_t kept);

// --------------------------------------------------------------------------
// Page of `tab`: its first child whose `visible` is true, written or not; null if none.
// --------------------------------------------------------------------------
[[nodiscard]] Widget* tab_page(Widget& tab);

// --------------------------------------------------------------------------
class TabType : public WidgetType
{
  public:
    static constexpr float kMarkHeight = 2;   // of the mark of the chosen tab, in px

    explicit TabType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] TabLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override { context.capture(widget, false); }
    void release(const Widget& widget, bool over, PointerContext& context) const override;
};

// --------------------------------------------------------------------------
// Tabs: the line of the bar, across its bottom, under the tabs; the tabs and the page are its children.
// --------------------------------------------------------------------------
struct TabsLook
{
    Rect line;   // empty without a visible tab
    Color color;
};

// --------------------------------------------------------------------------
class TabsType : public WidgetType
{
  public:
    static constexpr float kLineThickness = 1;   // of the line of the bar, in output pixels (1dpx)

    explicit TabsType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] TabsLook look(const Widget& widget, const DrawContext& context) const;
    void draw(const Widget& widget, DrawContext& context) const override;
};

// --------------------------------------------------------------------------
// Number of TreeItem nodes that contain `item`: 0 for an item of the Tree itself. The tree must be linked.
// --------------------------------------------------------------------------
[[nodiscard]] std::size_t tree_item_depth(const Widget& item);

// --------------------------------------------------------------------------
// True if `item` has a TreeItem child whose `visible` is true, open or not: it then has an arrow.
// --------------------------------------------------------------------------
[[nodiscard]] bool has_sub_items(const Widget& item);

// --------------------------------------------------------------------------
// Rows of `tree`, a Tree: its visible TreeItem nodes in reading order, the sub-items of an open item after it.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<Widget*> tree_rows(Widget& tree);

// --------------------------------------------------------------------------
// Open state of `item`: its `open` when it is not null, otherwise `kept`, the state kept by the engine for its path,
// closed if it is not there.
// --------------------------------------------------------------------------
[[nodiscard]] bool tree_item_open(const Widget& item, const std::unordered_map<std::string, bool>& kept);

// --------------------------------------------------------------------------
// Row of a TreeItem, inside its padding, from the left: one step per level, the place of the arrow, then the icon
// and the text, each after the gap; the children of the row that are not TreeItem nodes follow, after the gap.
// --------------------------------------------------------------------------
struct TreeItemRow
{
    std::size_t depth = 0;
    float arrow = 0;   // side of the place of the arrow: the font size
    float gap = 0;
    float icon_size = 0;   // 0 without an icon
    std::string icon;
    std::string text;
    bool has_arrow = false;   // it has sub-items

    // Indentation of its level: one place of an arrow and a gap per level.
    [[nodiscard]] float indent() const { return float(depth) * (arrow + gap); }

    // Width of the indentation, the arrow, the icon and the text, `text_width` wide, with their gaps.
    [[nodiscard]] float width(float text_width) const;

    // Place of the arrow in `content`, the content of the row: all its height.
    [[nodiscard]] Rect arrow_rect(const Rect& content) const;
};

// --------------------------------------------------------------------------
// TreeItem: its row, the background of the selection, the arrow, the icon and the text; its sub-items are placed by
// the Tree, under it.
// --------------------------------------------------------------------------
struct TreeItemLook
{
    TreeItemRow row;
    bool open = false;
    Color color;   // inherited: text and icon
    Color arrow;
    bool highlighted = false;   // selected, without a :checked block that writes the background
    Color highlight;
};

// --------------------------------------------------------------------------
class TreeItemType : public WidgetType
{
  public:
    static constexpr float kArrowScale = 0.5f;         // side of the triangle of the arrow, in its place
    static constexpr float kSelectionOpacity = 0.3f;   // of the `primary` background of a selected item
    static constexpr float kIconStroke = 2;            // stroke of the icon, in px

    explicit TreeItemType(WidgetType description) : WidgetType(std::move(description)) {}

    [[nodiscard]] TreeItemRow row(const Widget& widget) const;
    [[nodiscard]] TreeItemLook look(const Widget& widget, const DrawContext& context) const;
    [[nodiscard]] Vec2 measure(const Widget& widget, const MeasureContext& context) const override;
    void draw(const Widget& widget, DrawContext& context) const override;
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& widget, PointerContext& context) const override;
    void release(const Widget& widget, bool over, PointerContext& context) const override;
};

}   // namespace sle
