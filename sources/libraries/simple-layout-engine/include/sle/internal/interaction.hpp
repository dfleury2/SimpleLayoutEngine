#pragma once

#include <sle/internal/call_action.hpp>
#include <sle/internal/context_menu.hpp>
#include <sle/internal/program.hpp>
#include <sle/internal/runtime_log.hpp>
#include <sle/internal/scroll.hpp>
#include <sle/internal/text_edit.hpp>
#include <sle/internal/widget.hpp>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

// Interaction of an interactive output: hit tests on the laid out tree, state kept
// from frame to frame (press, drag, open list, text editing), events queued then passed to the registered
// actions.
namespace sle {

// --------------------------------------------------------------------------
// Input state of an interactive output at a frame, filled by Engine::frame() from ImGui, in the
// coordinates of `area` (output pixels). The engine deduces the press and release of a button by comparison
// with the previous frame: a press and a release in the same frame are lost. Keys and typed text are only
// used by the focused TextEdit and by the list of a Combo.
// --------------------------------------------------------------------------
struct Input
{
    enum Button { Left, Right, Middle, ButtonCount };
    enum Key {
        KeyBackspace,
        KeyDelete,
        KeyLeft,
        KeyRight,
        KeyUp,
        KeyDown,
        KeyHome,
        KeyEnd,
        KeyEnter,
        KeyEscape,
        // Shortcuts (Ctrl+A, Ctrl+C, Ctrl+X, Ctrl+V…)
        KeySelectAll,
        KeyCopy,
        KeyCut,
        KeyPaste,
        KeyCount
    };

    Vec2 pointer;
    bool hovered = false;                  // pointer over the layout area, not over another window
    bool down[ButtonCount] = {};           // buttons held down
    bool double_click[ButtonCount] = {};   // double-click at this frame (platform delay and distance)
    bool pressed[KeyCount] = {};           // keys pressed at this frame, repeat included
    bool key = false;                      // a key of the keyboard pressed at this frame, whichever: hides the tooltip
    Vec2 wheel;                            // wheel notches, positive upwards and leftwards
    bool escape = false;                   // Escape pressed at this frame, without repeat: `close` of an Overlay
    bool ctrl = false;                     // Ctrl held down: whole word, start and end of the text
    bool shift = false;                    // Shift held down: extends the selection
    std::string text;                      // characters typed at this frame, in UTF-8
    std::string clipboard;                 // clipboard, only filled with KeyPaste
    double time = 0;                       // seconds: caret blinking, scrolling of a dragged selection
    bool caret_blink = true;               // false: steady caret
};

// --------------------------------------------------------------------------
// Event of a frame: action call ready to be passed on, `$value` replaced.
// --------------------------------------------------------------------------
struct QueuedEvent
{
    std::string path;   // source node
    std::string event;
    std::string action;
    std::vector<nlohmann::json> args;
    std::string source;   // "file:line:column" of the handler
};

// --------------------------------------------------------------------------
// True if `widget` has a handler for `event`.
// --------------------------------------------------------------------------
bool has_handler(const Widget& widget, const std::string& event);

// --------------------------------------------------------------------------
// Topmost node under `point` that satisfies `accept`: the last one in drawing order (a child after its parent, a
// later sibling above). An invisible node and its children are ignored, as are the children of a Scroll
// outside its visible part.
// --------------------------------------------------------------------------
const Widget* topmost(const Widget& root, Vec2 point, const std::function<bool(const Widget&)>& accept);

// --------------------------------------------------------------------------
// Visible node of path `path`, in an Overlay or not, or null.
// --------------------------------------------------------------------------
const Widget* find_widget(const Widget& root, const std::string& path);

// --------------------------------------------------------------------------
// Arguments of a handler with `$value` replaced by `value`: the arguments equal to it, and those computed from it.
// --------------------------------------------------------------------------
std::vector<nlohmann::json> event_arguments(const WidgetHandler& handler, const nlohmann::json& value);

// --------------------------------------------------------------------------
// Adds to `out` the calls of the handlers of `event` of `widget`, `$value` replaced by `value`.
// --------------------------------------------------------------------------
void queue_event(const Widget& widget, const std::string& event, const nlohmann::json& value, std::vector<QueuedEvent>& out);

// --------------------------------------------------------------------------
// Arguments of the handlers of `widget` and of its children evaluated once for all, `$value` null: those of a
// ContextMenu kept after the frame.
// --------------------------------------------------------------------------
void freeze_handlers(Widget& widget);

// --------------------------------------------------------------------------
// Text of the `tooltip` of `widget`, empty if it has none or if its type does not accept it.
// --------------------------------------------------------------------------
std::string tooltip_text(const Widget& widget);

// --------------------------------------------------------------------------
// Position "file:line:column" (ast::Pos::to_string) read back for the diagnostics; the file name may contain ":".
// Only the file, line and column 0, if the text does not end with two numbers.
// --------------------------------------------------------------------------
ast::Pos parse_pos(const std::string& source);

// --------------------------------------------------------------------------
// True if the node `path` is `ancestor` or is inside it.
// --------------------------------------------------------------------------
bool is_inside(const std::string& path, const std::string& ancestor);

// --------------------------------------------------------------------------
// Written size of a node on an axis (basis of `flex`, otherwise `width` or `height`), lengths in px.
// --------------------------------------------------------------------------
Length declared_size(const Widget& widget, Axis axis);

// --------------------------------------------------------------------------
// Written place of a Dialog (`anchor`, `x`, `y`), to be compared from frame to frame.
// --------------------------------------------------------------------------
std::string written_place(const Widget& dialog);

// --------------------------------------------------------------------------
// Node that hides what is behind it from the pointer. The others, drawn over a node that does not contain
// them (Stack), let the pointer through. A disabled node takes it, without effect.
// --------------------------------------------------------------------------
bool is_pointer_target(const Widget& widget);

// --------------------------------------------------------------------------
// Adds to `chain` the nodes from `widget` to the one of this path; a Dialog or an Overlay starts a new chain, a Tab is
// left out when the node is in its page, which is not over it, and a TreeItem when the node is in one of its
// sub-items, which are under it. False, with an unchanged chain, if it is not there.
// --------------------------------------------------------------------------
bool chain_to(const Widget& widget, const std::string& path, std::vector<const Widget*>& chain);

// --------------------------------------------------------------------------
// First node of `chain`, from the deepest one, that consumes the clicks of `button`, or null. A Button and a control
// consume all of them, without a handler too; a node that has a ContextMenu, the right click. A disabled node stops
// the search: the click goes nowhere, except the left one on a TextEdit, which takes it for the selection alone.
// --------------------------------------------------------------------------
const Widget* click_consumer(const std::vector<const Widget*>& chain, Input::Button button);

// --------------------------------------------------------------------------
// Text typed without its control characters (below space, and DEL).
// --------------------------------------------------------------------------
std::string printable_text(const std::string& text);

// --------------------------------------------------------------------------
// Tooltip: delay without moving before it appears, delay after it disappears during which that of another node
// appears at once, in seconds; offset under the pointer, in px.
// --------------------------------------------------------------------------
inline constexpr double kTooltipDelay = 0.5;
inline constexpr double kTooltipSwitch = 0.3;
inline constexpr float kTooltipOffset = 16;

// --------------------------------------------------------------------------
// Tooltip shown: node whose `tooltip` is shown, pointer when it appeared.
// --------------------------------------------------------------------------
struct ShownTooltip
{
    std::string path;
    Vec2 pointer;
};

// --------------------------------------------------------------------------
// Items of a Combo (`items` property), as text.
// --------------------------------------------------------------------------
std::vector<std::string> combo_items(const Widget& combo);

// --------------------------------------------------------------------------
// Texts of a value of `items`: an array of the data, or values written in the layout.
// --------------------------------------------------------------------------
std::vector<std::string> item_texts(const Value& items);

// --------------------------------------------------------------------------
// Open list of a Combo: one row per item, as high as the control, at least as wide. Below the control, or above if
// there is not enough room in `area` and there is more above. When all the rows do not fit on that side, the list
// keeps as many whole rows as fit there (one at least) and scrolls vertically, with a bar: `scroll` is its scroll,
// clamped by `combo_list`.
// --------------------------------------------------------------------------
struct ComboList
{
    Rect rect;   // frame of the list
    float item_height = 0;
    std::size_t count = 0;
    ScrollLayout scroll;   // visible rows (`view`), vertical bar, scroll position

    // Row of the item `index`, moved by the scroll; only the part in `scroll.view` is visible.
    [[nodiscard]] Rect item(const std::size_t index) const
    {
        return {
            .x = rect.x,
            .y = rect.y + float(index) * item_height - scroll.position.y,
            .w = scroll.view.w,
            .h = item_height,
        };
    }
    // Item whose visible row is under `point`, or nothing (outside the rows, on the bar).
    [[nodiscard]] std::optional<std::size_t> at(Vec2 point) const;
    // Scroll that shows the item `index` in the middle of the visible rows, clamped.
    [[nodiscard]] float reveal(std::size_t index) const;

    // Items [`first`, `last`) whose rows are partly or wholly in the visible part.
    struct ItemRange
    {
        std::size_t first = 0;
        std::size_t last = 0;
    };
    [[nodiscard]] ItemRange visible_items() const;
};

// --------------------------------------------------------------------------
ComboList combo_list(const Widget& combo, const Rect& area, float scroll = 0);

// --------------------------------------------------------------------------
// Click that asks for a context menu: the node in which it is written, and the pointer of a right click (nothing for
// a left click: the menu opens under the node).
// --------------------------------------------------------------------------
struct MenuRequest
{
    std::string node;
    std::optional<Vec2> pointer;
};

// --------------------------------------------------------------------------
// Open context menu: its ContextMenu evaluated at the opening, kept until the closing, and its state.
// --------------------------------------------------------------------------
struct OpenMenu
{
    Widget tree;                          // ContextMenu, with the arguments of its handlers evaluated, `$value` null
    std::string parent;                   // node in which it is written
    bool host = false;                    // open state kept by the host (`open` written)
    Rect anchor;                          // against which it opened: the pointer (empty) or its parent
    Rect area;                            // root at the opening: the menus close when its size changes
    std::vector<std::string> open;        // Menu nodes whose submenu is open, from the first level
    std::string highlighted;              // row under the pointer, empty if none
    std::string pressed;                  // MenuItem of the left press
    std::vector<ScrollState> scrolls;     // of each open menu
    std::optional<std::size_t> dragged;   // menu whose bar is dragged
    MenuLayout layout;                    // of the last update(), nodes in `tree`

    // Rows drawn highlighted: the open Menu nodes and the row under the pointer.
    [[nodiscard]] std::vector<std::string> highlighted_rows() const;
};

// --------------------------------------------------------------------------
// Interaction state kept from frame to frame, nodes found again by path:
// - hover: the node under the pointer and all those that contain it, up to the root, the Dialog or the Overlay;
// - the first of these nodes, from the deepest one, that consumes the clicks receives them, alone: a node whose
//   type takes the clicks (WidgetType::takes_clicks: Button, controls), or a node with a handler of this click
//   (left and double together, right apart);
// - the left press is passed to its type (WidgetType::press), which may capture the pointer until the release
//   (drag, release), through a PointerContext;
// - click (left or right), `change` of a Toggle and opening of the list of a Combo on release, if the pointer
//   is still over the node that received the press; double click, reported by the host, on press;
// - Slider: `change` on each new value while the button is held down (integer if the bounds are), then
//   `release` with the last value;
// - list of a Combo: above everything, it takes the pointer and the wheel; `change` with the chosen index. A press
//   outside the list, or Escape, closes it with no other effect. A list taller than the room scrolls: wheel over it,
//   bar; it opens with the chosen item in the middle;
// - TextEdit: the press gives the focus and places the caret (Shift: extends the selection), the drag
//   selects, the double click selects a word; typed text, Backspace, Delete, arrows, Home, End (Shift:
//   selection, Ctrl: word or whole text), select all, copy, cut, paste; `change` on each modification,
//   `submit` on Enter; when `multiline`, Enter inserts a line break, without `submit`, and Ctrl+Enter has no
//   effect. A press elsewhere or Escape removes the focus. The text being edited replaces `value` in the
//   drawing as long as the focus is kept; at the frame after a `submit` that has a handler, a different `value`
//   replaces it, caret at the end;
// - open Dialog: the press brings it to the front, its title bar moves it, its cross emits `close` on release.
//   The front-most one under the pointer takes the pointer and the wheel. A Dialog that opens comes to the
//   front. Its move is kept by path, until its written place (`anchor`, `x`, `y`) changes;
// - context menu: the click (right, or left with `open-on: click`) on a node that has a ContextMenu (context_menu_of)
//   emits its `click` or `right-click`, then asks for the menu. Without `open`, the engine opens it at the next
//   frame, after the actions of the events, and emits `change` (true); with `open`, it only emits `change` (true),
//   and follows `open` at each frame. The ContextMenu is copied with the arguments of its handlers, and does not
//   change until the closing; it opens at the pointer for a right click, under its parent otherwise. Above
//   everything, the menus take the pointer, the wheel and the keyboard. The row under the pointer is highlighted and
//   opens the submenu of a Menu; a left click on a MenuItem emits its `click`, then the closing; a press outside
//   them, Escape (the deepest one) or a new size of the root ask for the closing, with no other effect: `change`
//   (false), and the engine closes them without `open`. cancel() closes them without event;
// - open Overlay: only the topmost one reacts, it replaces the root for everything before and after in this
//   list. Escape (without an open list or focus), or a click started and ended on its backdrop, emits
//   `close`. When the topmost one changes, cancel();
// - scrolling of a Scroll or a `multiline` TextEdit (focused or not): wheel (Shift: horizontal) over the
//   deepest one under the pointer that overflows on that axis, bars. A press on a bar changes neither the
//   focus nor the caret and does not count as a click. The scroll of a TextEdit follows the caret only when a
//   key or a press moved it;
// - Splitter: when dragged, it changes the size of a neighbor (SplitInfo), `change` on each new size, in px.
//   The size is kept by path of that neighbor, until its written size (`flex`, `width`, `height`) changes;
// - disabled node (Box::enabled false): hovered, it takes the pointer, but a click on it goes nowhere, except the left
//   press on a TextEdit, which gets the focus for selecting and copying, without modifying. No move or close of a
//   disabled Dialog, no resize by a disabled Splitter; a disabled MenuItem or Menu is neither highlighted nor chosen;
//   the scroll of a Scroll and the tooltips stay;
// - tooltip: that of the deepest hovered node whose `tooltip` is not empty, after kTooltipDelay without moving,
//   wheel or key; none while a button is held down or a list is open. It disappears when the pointer leaves the
//   node, and on a press, the wheel or a key; after a press, it only comes back once the pointer has left the node.
//   While one is shown, or less than kTooltipSwitch after it disappeared, that of another node appears at once.
// --------------------------------------------------------------------------
class Interaction
{
  public:
    // After the layout of the frame (the root fills the drawing area): reads `input`, updates the state and
    // adds the events to `out`, in the order they occur.
    void update(const Widget& root, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out);

    // Paths of the hovered nodes, from the root of the surface to the deepest one; empty if a list is open. While
    // the left button is held down, only the pressed node, those that contain it and those it contains may be
    // hovered; a dragged Slider or Splitter stays so.
    [[nodiscard]] std::span<const std::string> hovered_chain() const { return hovered_; }

    // Deepest hovered node, empty if none.
    [[nodiscard]] const std::string& hovered() const;

    // Path of the deepest node drawn at `point` in `tree`, the tree of the last update(), even if it does not react to
    // the pointer: a row of the open context menu, otherwise a node of the topmost surface. Empty if there is none.
    [[nodiscard]] std::string node_at(const Widget& tree, Vec2 point) const;

    // Hovered node whose left release would be a click, or that is being used (control), empty if none.
    [[nodiscard]] const std::string& pressed() const { return pressed_node_; }

    // Tooltip shown, or nothing.
    [[nodiscard]] const std::optional<ShownTooltip>& tooltip() const { return tooltip_; }

    // Combo whose list is open (empty if none), item under the pointer and scroll of the list (combo_list).
    [[nodiscard]] const std::string& combo() const { return combo_; }
    [[nodiscard]] std::optional<std::size_t> combo_item() const { return combo_item_; }
    [[nodiscard]] float combo_scroll() const { return combo_scroll_.position().y; }

    // Open context menu, or nothing.
    [[nodiscard]] const std::optional<OpenMenu>& menu() const { return menu_; }

    // TextEdit that has the focus (empty if none), text being edited, and true if the caret is in the visible
    // part of its blinking.
    [[nodiscard]] const std::string& focused() const { return edit_; }
    [[nodiscard]] const TextEditor& editor() const { return editor_; }
    [[nodiscard]] bool caret_visible() const;

    // Text copied or cut by the last update(), to be put in the clipboard.
    [[nodiscard]] const std::optional<std::string>& copied() const { return copied_; }

    // Layout of a TextEdit with its edited text or its value, its scroll and its bars.
    [[nodiscard]] EditLayout edit_layout(const FontMetrics& metrics, const Widget& edit) const;

    // Scroll kept for this node, not yet clamped to the bounds of its content.
    [[nodiscard]] Vec2 scroll_position(const std::string& path) const;

    // Scroll of this node changed by the engine, clamped to the bounds of its content by the next layout.
    void scroll_to(const std::string& path, const Vec2 position) { scrolls_[path].place(position); }

    // Size chosen by a Splitter for this node on this axis, in output pixels, or nothing.
    [[nodiscard]] std::optional<float> split_size(const Widget& widget, Axis axis) const;

    // Axis of the dragged Splitter or of the one under the pointer, for the mouse cursor, or nothing.
    [[nodiscard]] std::optional<Axis> resize_axis() const { return resize_axis_; }

    // Move of this Dialog by the user, in output pixels.
    [[nodiscard]] Vec2 dialog_offset(const Widget& dialog) const;

    // Paths of the open Dialog nodes, from the back to the front (open_dialogs).
    [[nodiscard]] std::span<const std::string> dialog_order() const { return dialog_order_; }

    // True if the last update() scrolled a Scroll or moved a Splitter or a Dialog: the layout must be redone before
    // drawing.
    [[nodiscard]] bool layout_changed() const { return layout_changed_; }

    // Index of the tab chosen by a click in each Tabs without `value`, by its path (choose_tabs).
    [[nodiscard]] const std::unordered_map<std::string, std::size_t>& kept_tabs() const { return tabs_; }

    // Open state of each TreeItem without `open` opened or closed by the user, by its path (open_tree_items).
    [[nodiscard]] const std::unordered_map<std::string, bool>& kept_tree_items() const { return tree_items_; }

    // True if the thumb of this bar is dragged, or the bar is under the pointer.
    [[nodiscard]] bool bar_active(const std::string& path, Axis axis) const;

    // True if the wheel scrolls the node under the pointer, or if the pointer is over a Dialog: it is not for
    // the host.
    [[nodiscard]] bool captures_wheel() const { return captures_wheel_; }

    // True if the keyboard is taken (text editing, open list, context menu or Overlay): the host does not interpret
    // its keys.
    [[nodiscard]] bool captures_keyboard() const { return captures_text() || menu_.has_value() || !overlay_.empty(); }

    // True if the keyboard is taken by text editing or an open list.
    [[nodiscard]] bool captures_text() const { return !edit_.empty() || !combo_.empty(); }

    // Drops the press, the drag, the open list, the context menu and the text being edited, but keeps the scroll positions, the
    // chosen sizes and the moves of the Dialog nodes. A button still held down does not count as a new press.
    void cancel();

    // cancel(), and also forgets the scroll positions, the chosen sizes and tabs, the open TreeItem nodes, the Dialog
    // nodes and the buttons held down.
    void reset();

  private:
    // `root`: root or topmost Overlay, where the nodes are found by path. `surface`: what is under the pointer,
    // `root` or one of its Dialog nodes, the only one where a node is found by position.
    [[nodiscard]] const Widget& surface_at(const Widget& root, Vec2 point) const;
    bool press_bar(const Widget& surface, const Input& input, const FontMetrics& metrics);
    [[nodiscard]] std::optional<ScrollLayout> scroll_of(const Widget& widget, const FontMetrics& metrics) const;
    void update_scroll(const Widget& root, const Widget& surface, const Input& input, const FontMetrics& metrics);
    void hover(const Widget& surface, const Widget* target, bool held);
    class Pointer;   // PointerContext of a frame
    void press(const Widget* consumer, Pointer& pointer);
    void drag_captured(const Widget& root, const Widget* consumer, Pointer& pointer);
    void drop_capture();
    void release(const Widget* consumer, Input::Button button, std::vector<QueuedEvent>& out);
    void forget_splits(const Widget& root);
    void update_dialogs(const Widget& root);
    void raise_dialog(const std::string& path);
    void press_dialog(const Widget& surface, Vec2 point);
    void drag_dialog(const Widget& root, const Input& input);
    bool update_combo(const Widget& root, const Input& input, std::vector<QueuedEvent>& out);
    void press_edit(const Widget& edit, const Input& input, const FontMetrics& metrics);
    void drag_selection(const Widget& edit, const Input& input, const FontMetrics& metrics);
    void edit(const Widget& root, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out);
    void close_combo();
    void request_menu(const Widget& node, Input::Button button, Vec2 point, std::vector<QueuedEvent>& out);
    void open_pending_menu(const Widget& root, const Widget& tree, const FontMetrics& metrics, std::vector<QueuedEvent>& out);
    void follow_host_menu(const Widget& root, const Widget& tree, const FontMetrics& metrics, std::vector<QueuedEvent>& out);
    void open_menu(const Widget& node, const Widget& menu, const Rect& anchor, bool host, const Widget& tree, const FontMetrics& metrics);
    void close_menu(const Widget& tree, std::vector<QueuedEvent>& out);
    void layout_menu(const FontMetrics& metrics);
    bool update_menu(const Widget& tree, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out);
    void highlight_menu_row(const MenuLayout::Hit& hit);
    void blur();
    void update_tooltip(const Widget& root, const Input& input);
    void hide_tooltip();

    // Button pressed or released at this frame, by comparison with the previous one.
    [[nodiscard]] bool button_pressed(const Input& input, const Input::Button button) const { return input.down[button] && !down_[button]; }
    [[nodiscard]] bool button_released(const Input& input, const Input::Button button) const
    {
        return !input.down[button] && down_[button];
    }

    // Buttons of this frame kept for the next one.
    void remember_buttons(const Input& input);

    bool down_[Input::ButtonCount] = {};
    std::string overlay_;                        // topmost open Overlay
    bool backdrop_ = false;                      // left press on its backdrop
    std::string pressed_[Input::ButtonCount];    // node that received the press, target of the click on release
    std::string captured_;                       // node that captured the pointer at the press
    bool capture_hovered_ = false;               // it stays hovered while dragged
    nlohmann::json capture_state_;               // its state, until the release
    std::string combo_;                          // Combo whose list is open
    std::optional<std::size_t> combo_item_;      // item under the pointer
    std::optional<std::size_t> combo_pressed_;   // item of the left press
    ScrollState combo_scroll_;                   // scroll of its list and dragged bar
    std::optional<OpenMenu> menu_;
    std::optional<MenuRequest> menu_pending_;   // menu kept by the engine, opens at the next frame
    std::optional<MenuRequest> menu_request_;   // menu kept by the host, asked for at the last frame
    std::string edit_;                          // TextEdit that has the focus
    TextEditor editor_;
    bool selecting_ = false;   // selection dragged with the mouse
    bool submitted_ = false;   // `submit` emitted at the last frame: `value` to be read again
    Vec2 drag_pointer_;        // last pointer and last time taken into account
    double drag_time_ = 0;
    double caret_time_ = 0;   // last change of the caret, start of its blinking
    double time_ = 0;
    bool blink_ = true;
    std::optional<std::string> copied_;
    bool reveal_ = false;   // caret to be made visible at this frame
    std::unordered_map<std::string, ScrollState> scrolls_;
    std::string scrolled_;   // node with a dragged bar
    std::string hovered_bar_;
    Axis hovered_bar_axis_ = Axis::Y;
    bool captures_wheel_ = false;
    bool layout_changed_ = false;

    // Chosen size, in px, and size written in the file at that time.
    struct SplitSize
    {
        Axis axis = Axis::X;
        float size = 0;
        Length declared;
    };
    std::unordered_map<std::string, SplitSize> splits_;
    std::unordered_map<std::string, std::size_t> tabs_;   // chosen tab of a Tabs without `value`
    std::unordered_map<std::string, bool> tree_items_;    // open state of a TreeItem without `open`
    std::optional<Axis> resize_axis_;

    // Move of a Dialog, in px, and place written in the file at that time.
    struct DialogMove
    {
        Vec2 offset;
        std::string written;
    };
    std::unordered_map<std::string, DialogMove> dialog_moves_;
    std::vector<std::string> dialog_order_;
    std::string dialog_;         // dragged Dialog
    Vec2 dialog_grab_;           // pointer at the press, from its top-left corner
    std::string dialog_close_;   // Dialog whose cross is pressed
    std::vector<std::string> hovered_;
    std::string press_origin_;   // node of the left press: the one that consumes it, otherwise the deepest one
    std::string pressed_node_;
    bool pressable_ = false;   // the node of pressed_[Left] has a pressed state

    std::optional<ShownTooltip> tooltip_;
    std::string tooltip_pending_;   // node whose tooltip waits for the delay
    double tooltip_since_ = 0;      // start of that wait: last move, wheel or key
    Vec2 tooltip_pointer_;          // pointer of the previous frame
    std::string tooltip_blocked_;   // node pressed: no tooltip until the pointer leaves it
    std::string tooltip_hidden_;    // last tooltip shown, and when it disappeared
    double tooltip_hidden_at_ = -1;
};

// --------------------------------------------------------------------------
// Passes `events` to the registered actions with call_action: an action that is unknown or declared without a
// lambda is ignored (warning). Returns the number of actions called.
// --------------------------------------------------------------------------
std::size_t dispatch_events(std::span<const QueuedEvent> events, const Actions& actions, RuntimeLog& log);

}   // namespace sle
