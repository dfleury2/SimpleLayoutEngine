#include <sle/internal/builtin_types.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/schema.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <utility>

namespace sle {

namespace {

// Caret blinking, in seconds (ImGui durations): period, and visible part of it.
constexpr double kCaretPeriod = 1.2;
constexpr double kCaretShown = 0.8;

// Delay between two scroll steps of a selection dragged outside the text, in seconds.
constexpr double kDragScrollDelay = 0.05;

// Lines scrolled per wheel notch.
constexpr float kWheelLines = 3;

// Beyond: no position (ImGui gives -FLT_MAX when the mouse is lost).
constexpr float kNoPointer = 1e6f;

// Below: the same position or length, up to rounding (the scale is applied then removed).
constexpr float kPixelTolerance = 0.01f;

// Half of a length: to center.
constexpr float kHalf = 0.5f;

// First printable character, and DEL, a control character.
constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDeleteCharacter = 0x7F;

// --------------------------------------------------------------------------
void find_topmost(const Widget& widget, const Vec2 point, const std::function<bool(const Widget&)>& accept, const Widget*& found)
{
    if (!widget.box.visible) {
        return;
    }
    if (widget.rect.contains(point) && accept(widget)) {
        found = &widget;
    }

    // The children of a Scroll only in its visible part; a later one above.
    if (widget.scroll && !widget.scroll->view.contains(point)) {
        return;
    }
    for (const auto& child : widget.children) {
        find_topmost(child, point, accept, found);
    }
}

// --------------------------------------------------------------------------
const Value* written(const Widget& widget, const std::string& name)
{
    return widget.props.find(name);
}

// --------------------------------------------------------------------------
bool same_length(const Length& left, const Length& right)
{
    return left.kind == right.kind && std::abs(left.value - right.value) < kPixelTolerance;
}

// --------------------------------------------------------------------------
// Dialog nodes written in `widget`, without those inside another Dialog or an Overlay.
// --------------------------------------------------------------------------
void collect_dialogs(const Widget& widget, std::vector<const Widget*>& found)
{
    for (const auto& child : widget.children) {
        if (child.box.visible) {
            collect_dialogs(child, found);
        }
    }
    for (const auto& floating : widget.floating) {
        if (floating.box.visible && floating.type == "Dialog") {
            found.push_back(&floating);
        }
    }
}

// --------------------------------------------------------------------------
// Open Dialog nodes of `widget`, in `order` then in writing order, each one followed by those it contains.
// --------------------------------------------------------------------------
void add_dialogs(const Widget& widget, std::span<const std::string> order, std::vector<const Widget*>& out)
{
    std::vector<const Widget*> found;
    collect_dialogs(widget, found);

    // Rank in `order` (-1 if absent: behind), then writing order.
    const auto rank = [&](const Widget* dialog) {
        const auto it = std::ranges::find(order, dialog->path);
        const std::ptrdiff_t position = it == order.end() ? -1 : it - order.begin();
        return std::pair(position, dialog->floating_order);
    };
    std::ranges::stable_sort(found, {}, rank);

    for (const Widget* dialog : found) {
        out.push_back(dialog);
        add_dialogs(*dialog, order, out);
    }
}

// --------------------------------------------------------------------------
// Rectangle against which a context menu opens: the pointer, empty, or otherwise its parent `node`.
// --------------------------------------------------------------------------
Rect menu_anchor(const Widget& node, const std::optional<Vec2>& pointer)
{
    if (!pointer) {
        return node.rect;
    }

    return {
        .x = pointer->x,
        .y = pointer->y,
        .w = 0,
        .h = 0,
    };
}

}   // namespace

// --------------------------------------------------------------------------
// PointerContext of a frame: services of the Interaction for the types of the nodes.
// --------------------------------------------------------------------------
class Interaction::Pointer final : public PointerContext
{
  public:
    Pointer(Interaction& interaction, const Widget& root, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out)
        : interaction_(interaction), root_(root), input_(input), metrics_(metrics), out_(out)
    {
    }

    [[nodiscard]] const Input& input() const override { return input_; }

    void emit(const Widget& widget, const std::string& event, const nlohmann::json& value) override
    {
        queue_event(widget, event, value, out_);
    }

    void capture(const Widget& widget, const bool hovered) override
    {
        interaction_.captured_ = widget.path;
        interaction_.capture_hovered_ = hovered;
        interaction_.capture_state_ = nullptr;
    }

    [[nodiscard]] nlohmann::json& state() override { return interaction_.capture_state_; }

    [[nodiscard]] const Widget* find(const std::string& path) const override { return find_widget(root_, path); }

    void open_list(const Widget& combo) override
    {
        interaction_.close_combo();
        interaction_.combo_ = combo.path;

        // The chosen item in the middle of the visible rows.
        const ComboList list = combo_list(combo, root_.rect);
        const Value* value = written(combo, Property::value);
        const double chosen = value && value->is_quantity() ? value->number() : 0;
        const double last = double(std::max<std::size_t>(list.count, 1) - 1);
        const auto index = std::size_t(std::clamp(chosen, 0.0, last));
        interaction_.combo_scroll_.move_to(list.scroll, {0, list.reveal(index)});
    }

    void focus(const Widget& edit) override { interaction_.press_edit(edit, input_, metrics_); }

    void choose_tab(const Widget& tab) override
    {
        const Widget* tabs = tab.parent();
        if (!tabs) {
            return;
        }

        // Nothing for the tab already shown.
        const auto found = interaction_.tabs_.find(tabs->path);
        const std::size_t kept = found == interaction_.tabs_.end() ? 0 : found->second;
        const std::size_t index = tab_index(tab);
        if (shown_tab(*tabs, kept) == index) {
            return;
        }

        // Kept by the engine without `value`, then signaled to the host.
        if (get(*tabs, Property::value).is_null()) {
            interaction_.tabs_[tabs->path] = index;
            interaction_.layout_changed_ = true;
        }
        emit(*tabs, "change", index);
    }

    void toggle_item(const Widget& item) override
    {
        // Kept by the engine without `open`, then signaled to the host.
        const bool open = !tree_item_open(item, interaction_.tree_items_);
        if (get(item, Property::open).is_null()) {
            interaction_.tree_items_[item.path] = open;
            interaction_.layout_changed_ = true;
        }
        emit(item, "change", open);
    }

    void resize(const Widget& target, const Axis axis, const float size) override
    {
        interaction_.splits_[target.path] = {
            .axis = axis,
            .size = size / target.box.k,
            .declared = declared_size(target, axis),
        };
        interaction_.layout_changed_ = true;
    }

  private:
    Interaction& interaction_;
    const Widget& root_;
    const Input& input_;
    const FontMetrics& metrics_;
    std::vector<QueuedEvent>& out_;
};

// --------------------------------------------------------------------------
bool has_handler(const Widget& widget, const std::string& event)
{
    return std::ranges::any_of(widget.handlers, [&](const auto& handler) { return handler.event == event; });
}

// --------------------------------------------------------------------------
const Widget* topmost(const Widget& root, const Vec2 point, const std::function<bool(const Widget&)>& accept)
{
    const Widget* found = nullptr;
    find_topmost(root, point, accept, found);

    return found;
}

// --------------------------------------------------------------------------
const Widget* find_widget(const Widget& root, const std::string& path)
{
    if (!root.box.visible) {
        return nullptr;
    }
    if (root.path == path) {
        return &root;
    }

    // Children, then floating nodes.
    for (const auto& child : root.children) {
        if (const auto* found = find_widget(child, path)) {
            return found;
        }
    }
    for (const auto& floating : root.floating) {
        if (const auto* found = find_widget(floating, path)) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
std::vector<const Widget*> open_overlays(const Widget& root)
{
    // Visible Overlay nodes of the tree, in their opening order.
    std::vector<const Widget*> found;
    const auto visit = [&](const Widget& widget, const auto& self) -> void {
        if (!widget.box.visible) {
            return;
        }
        if (widget.type == "Overlay") {
            found.push_back(&widget);
        }
        for (const auto& child : widget.children) {
            self(child, self);
        }
        for (const auto& floating : widget.floating) {
            self(floating, self);
        }
    };
    visit(root, visit);
    std::ranges::stable_sort(found, {}, &Widget::floating_order);

    return found;
}

// --------------------------------------------------------------------------
std::vector<const Widget*> open_dialogs(const Widget& base, std::span<const std::string> order)
{
    std::vector<const Widget*> found;
    add_dialogs(base, order, found);

    return found;
}

// --------------------------------------------------------------------------
std::vector<nlohmann::json> event_arguments(const WidgetHandler& handler, const nlohmann::json& value)
{
    std::vector<nlohmann::json> arguments = handler.args;
    for (const std::size_t index : handler.value_args) {
        if (index < arguments.size()) {
            arguments[index] = value;
        }
    }
    for (std::size_t index = 0; index < handler.computed.size(); ++index) {
        arguments[handler.computed_args[index]] = handler.computed[index](value);
    }

    return arguments;
}

// --------------------------------------------------------------------------
void queue_event(const Widget& widget, const std::string& event, const nlohmann::json& value, std::vector<QueuedEvent>& out)
{
    for (const auto& handler : widget.handlers) {
        if (handler.event != event) {
            continue;
        }
        out.push_back({
            .path = widget.path,
            .event = handler.event,
            .action = handler.action,
            .args = event_arguments(handler, value),
            .source = handler.source,
        });
    }
}

// --------------------------------------------------------------------------
void freeze_handlers(Widget& widget)
{
    for (WidgetHandler& handler : widget.handlers) {
        handler.args = event_arguments(handler, nullptr);
        handler.value_args.clear();
        handler.computed_args.clear();
        handler.computed.clear();
    }
    for (Widget& child : widget.children) {
        freeze_handlers(child);
    }
}

// --------------------------------------------------------------------------
std::string tooltip_text(const Widget& widget)
{
    if (!widget.widget_type().accepts(Property::tooltip)) {
        return {};
    }
    const Value& tooltip = get(widget, Property::tooltip);
    if (tooltip.is_null()) {
        return {};
    }

    return tooltip.to_text();
}

// --------------------------------------------------------------------------
ast::Pos parse_pos(const std::string& source)
{
    // The last two ':', the file name may contain others.
    const ast::Pos file_only{source, 0, 0};
    const auto column_colon = source.rfind(':');
    if (column_colon == std::string::npos || column_colon == 0) {
        return file_only;
    }
    const auto line_colon = source.rfind(':', column_colon - 1);
    if (line_colon == std::string::npos) {
        return file_only;
    }

    // Two numbers after them.
    int line = 0;
    int column = 0;
    const auto line_text = source.substr(line_colon + 1, column_colon - line_colon - 1);
    const auto column_text = source.substr(column_colon + 1);
    const bool line_read = std::from_chars(line_text.data(), line_text.data() + line_text.size(), line).ec == std::errc{};
    const bool column_read = std::from_chars(column_text.data(), column_text.data() + column_text.size(), column).ec == std::errc{};
    if (!line_read || !column_read) {
        return file_only;
    }

    return {source.substr(0, line_colon), line, column};
}

// --------------------------------------------------------------------------
bool is_inside(const std::string& path, const std::string& ancestor)
{
    return path.starts_with(ancestor) && (path.size() == ancestor.size() || path[ancestor.size()] == '/');
}

// --------------------------------------------------------------------------
Length declared_size(const Widget& widget, const Axis axis)
{
    const Box& box = widget.box;
    const Length& side = axis == Axis::X ? box.width : box.height;
    Length length = box.basis.kind != Length::Kind::Auto ? box.basis : side;
    if (length.kind == Length::Kind::Px) {
        length.value /= box.k;
    }

    return length;
}

// --------------------------------------------------------------------------
std::string written_place(const Widget& dialog)
{
    std::string place;
    for (const std::string* name : {&Property::anchor, &Property::x, &Property::y}) {
        if (const Value* value = written(dialog, *name)) {
            place += value->to_text();
        }
        place += '|';
    }

    return place;
}

// --------------------------------------------------------------------------
bool is_pointer_target(const Widget& widget)
{
    const bool clickable = widget.widget_type().takes_clicks() || !widget.handlers.empty() || context_menu_of(widget) != nullptr;
    const bool has_background = widget.box.background.a > 0 || widget.box.background_image;
    const bool visible = !widget.states.empty() || has_background || !tooltip_text(widget).empty();

    return !widget.box.enabled || clickable || visible;
}

// --------------------------------------------------------------------------
bool chain_to(const Widget& widget, const std::string& path, std::vector<const Widget*>& chain)
{
    chain.push_back(&widget);
    if (widget.path == path) {
        return true;
    }

    // In a child, or in a floating node, which starts its own chain.
    for (const auto& child : widget.children) {
        if (chain_to(child, path, chain)) {
            // The page of a Tab is not over it, nor a sub-item over its TreeItem.
            if (widget.type == "Tab" || (widget.type == "TreeItem" && child.type == "TreeItem")) {
                std::erase(chain, &widget);
            }
            return true;
        }
    }
    for (const auto& floating : widget.floating) {
        std::vector<const Widget*> own;
        if (chain_to(floating, path, own)) {
            chain = std::move(own);
            return true;
        }
    }
    chain.pop_back();

    return false;
}

// --------------------------------------------------------------------------
const Widget* click_consumer(const std::vector<const Widget*>& chain, const Input::Button button)
{
    // From the deepest one: disabled, a type that takes the clicks, or a handler of this click.
    const auto consumes = [&](const Widget* widget) {
        if (!widget->box.enabled || widget->widget_type().takes_clicks()) {
            return true;
        }
        const Widget* menu = context_menu_of(*widget);
        if (button == Input::Left) {
            return has_handler(*widget, "click") || has_handler(*widget, "double-click") || (menu && opens_on_click(*menu));
        }
        return has_handler(*widget, "right-click") || (menu && !opens_on_click(*menu));
    };
    const auto it = std::find_if(chain.rbegin(), chain.rend(), consumes);
    if (it == chain.rend()) {
        return nullptr;
    }

    // A disabled one: nowhere, except the left click on a TextEdit.
    const Widget* consumer = *it;
    if (!consumer->box.enabled && !(button == Input::Left && consumer->type == "TextEdit")) {
        return nullptr;
    }

    return consumer;
}

// --------------------------------------------------------------------------
std::string printable_text(const std::string& text)
{
    std::string printable;
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte >= kFirstPrintable && byte != kDeleteCharacter) {
            printable += character;
        }
    }

    return printable;
}

// --------------------------------------------------------------------------
std::vector<std::string> combo_items(const Widget& combo)
{
    const Value* items = written(combo, Property::items);

    return items ? item_texts(*items) : std::vector<std::string>();
}

// --------------------------------------------------------------------------
std::vector<std::string> item_texts(const Value& items)
{
    std::vector<std::string> texts;

    // An array of the data: strings as they are, the other values in JSON.
    if (const auto* list = items.data()) {
        if (list->is_array()) {
            for (const auto& item : *list) {
                texts.push_back(item.is_string() ? item.get<std::string>() : item.dump());
            }
        }
        return texts;
    }

    // Values written in the layout.
    for (const auto& item : items.items()) {
        texts.push_back(item.to_text());
    }

    return texts;
}

// --------------------------------------------------------------------------
std::optional<std::size_t> ComboList::at(const Vec2 point) const
{
    if (count == 0 || item_height <= 0 || !scroll.view.contains(point)) {
        return std::nullopt;
    }

    return std::min(count - 1, std::size_t((point.y - rect.y + scroll.position.y) / item_height));
}

// --------------------------------------------------------------------------
float ComboList::reveal(const std::size_t index) const
{
    const float middle = float(index) * item_height - (scroll.view.h - item_height) * kHalf;

    return scroll.clamp({0, middle}).y;
}

// --------------------------------------------------------------------------
ComboList::ItemRange ComboList::visible_items() const
{
    if (item_height <= 0) {
        return {};
    }

    // From the row at the top of the visible part to the one cut by its bottom, included.
    const float top = scroll.position.y;
    const float bottom = top + scroll.view.h;
    const auto first = std::size_t(top / item_height);
    const auto last = std::size_t(std::ceil(bottom / item_height));

    return {
        .first = first,
        .last = std::min(count, last),
    };
}

// --------------------------------------------------------------------------
ComboList combo_list(const Widget& combo, const Rect& area, const float scroll)
{
    // Above if the rows do not fit below and there is more room above.
    const Rect& control = combo.rect;
    const std::size_t count = combo_items(combo).size();
    const auto total = static_cast<float>(count) * control.h;
    const float below = area.bottom() - control.bottom();
    const float above = control.y - area.y;
    const bool up = total > below && above > below;

    // Whole rows that fit on the chosen side, one at least.
    const float room = up ? above : below;
    const float rows = control.h > 0 ? std::clamp(std::floor(room / control.h), 1.0f, static_cast<float>(count)) : 0;
    const float height = std::min(total, rows * control.h);
    ComboList list{
        .rect =
            {
                .x = control.x,
                .y = up ? control.y - height : control.bottom(),
                .w = control.w,
                .h = height,
            },
        .item_height = control.h,
        .count = count,
    };

    // Width 0 for the content: the rows are as wide as the visible part, never a horizontal bar.
    list.scroll = scroll_layout(list.rect, {0, total}, kScrollBarThickness * combo.box.k, {0, scroll});

    return list;
}

// --------------------------------------------------------------------------
void Interaction::cancel()
{
    // Overlay, menus, presses, capture, list, focus.
    overlay_.clear();
    menu_.reset();
    menu_pending_.reset();
    menu_request_.reset();
    backdrop_ = false;
    for (auto& pressed : pressed_) {
        pressed.clear();
    }
    drop_capture();
    close_combo();
    blur();

    // Dragged bar, hover, Dialog move, tooltips.
    if (const auto it = scrolls_.find(scrolled_); it != scrolls_.end()) {
        it->second.release();
    }
    scrolled_.clear();
    hovered_bar_.clear();
    captures_wheel_ = false;
    resize_axis_.reset();
    dialog_.clear();
    dialog_close_.clear();
    hovered_.clear();
    press_origin_.clear();
    pressed_node_.clear();
    pressable_ = false;
    tooltip_.reset();
    tooltip_pending_.clear();
    tooltip_blocked_.clear();
    tooltip_hidden_.clear();
}

// --------------------------------------------------------------------------
void Interaction::reset()
{
    cancel();
    std::fill(std::begin(down_), std::end(down_), false);
    scrolls_.clear();
    splits_.clear();
    tabs_.clear();
    tree_items_.clear();
    dialog_moves_.clear();
    dialog_order_.clear();
}

// --------------------------------------------------------------------------
void Interaction::close_combo()
{
    combo_.clear();
    combo_item_.reset();
    combo_pressed_.reset();
    combo_scroll_ = {};
}

// --------------------------------------------------------------------------
void Interaction::blur()
{
    edit_.clear();
    editor_.start({});
    selecting_ = false;
    submitted_ = false;
}

// --------------------------------------------------------------------------
void Interaction::remember_buttons(const Input& input)
{
    std::copy(std::begin(input.down), std::end(input.down), std::begin(down_));
}

// --------------------------------------------------------------------------
void Interaction::update(const Widget& tree, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out)
{
    // Modality: the topmost open Overlay replaces the root, the rest of the tree is inert.
    const auto overlays = open_overlays(tree);
    const bool modal = !overlays.empty();
    const Widget& root = modal ? *overlays.back() : tree;
    const std::string overlay = modal ? root.path : std::string();
    if (overlay != overlay_) {
        cancel();
        overlay_ = overlay;
    }

    // State of the previous frame dropped; sizes and Dialog nodes followed.
    hovered_.clear();
    pressed_node_.clear();
    hovered_bar_.clear();
    captures_wheel_ = false;
    layout_changed_ = false;
    resize_axis_.reset();
    reveal_ = false;
    copied_.reset();
    time_ = input.time;
    blink_ = input.caret_blink;
    forget_splits(tree);
    update_dialogs(tree);

    // Context menu: opened after the actions of the click that asked for it, or by the host, then it takes the
    // pointer, the wheel and the keyboard for the whole frame.
    if (menu_pending_) {
        open_pending_menu(root, tree, metrics, out);
    }
    follow_host_menu(root, tree, metrics, out);
    if (menu_ && update_menu(tree, input, metrics, out)) {
        update_tooltip(root, input);
        remember_buttons(input);
        return;
    }

    // Open list: it takes the pointer and Escape for the whole frame.
    if (!combo_.empty() && update_combo(root, input, out)) {
        update_tooltip(root, input);
        remember_buttons(input);
        return;
    }

    // Surface and node under the pointer, hovered chain, consumers of the clicks.
    Pointer pointer(*this, root, input, metrics, out);
    const Vec2 point = input.pointer;
    const Widget& surface = surface_at(root, point);
    const Widget* target = input.hovered ? topmost(surface, point, is_pointer_target) : nullptr;
    const bool held = input.down[Input::Left] && down_[Input::Left];
    hover(surface, target, held);
    std::vector<const Widget*> chain;
    if (target) {
        chain_to(surface, target->path, chain);
    }
    const Widget* left = click_consumer(chain, Input::Left);
    const Widget* right = click_consumer(chain, Input::Right);

    // Presses: the Dialog under the pointer in front; a bar takes the left press, otherwise its consumer.
    const bool left_press = input.hovered && button_pressed(input, Input::Left);
    const bool right_press = input.hovered && button_pressed(input, Input::Right);
    const auto on_backdrop = [&] { return modal && input.hovered && topmost(surface, point, [](const Widget&) { return true; }) == &root; };
    if (left_press) {
        backdrop_ = on_backdrop();
    }
    const bool editing = !edit_.empty();   // Escape first removes the focus
    if ((left_press || right_press) && &surface != &root) {
        raise_dialog(surface.path);
    }
    const bool on_bar = left_press && press_bar(surface, input, metrics);
    if (on_bar) {
        hovered_.clear();
        press_origin_.clear();
    }
    if (left_press && !on_bar) {
        press_origin_.clear();
        if (left) {
            press_origin_ = left->path;
        }
        else if (target) {
            press_origin_ = target->path;
        }
        press(left, pointer);
        press_dialog(surface, point);
    }
    if (right_press) {
        pressed_[Input::Right] = right ? right->path : std::string();
    }
    if (left && left->box.enabled && input.double_click[Input::Left] && !on_bar) {
        queue_event(*left, "double-click", nullptr, out);
    }

    // Axis of the dragged Splitter or of the one under the pointer, for the mouse cursor.
    const std::string& resized = captured_.empty() ? hovered() : captured_;
    if (const Widget* splitter = find_widget(root, resized); splitter && splitter->split && splitter->box.enabled) {
        resize_axis_ = splitter->split->axis;
    }

    // Drags, scroll, text editing.
    drag_captured(root, left, pointer);
    drag_dialog(root, input);
    update_scroll(root, surface, input, metrics);
    edit(root, input, metrics, out);

    // Releases: clicks, then the context menu they ask for.
    const bool left_click = button_released(input, Input::Left) && left && left->path == pressed_[Input::Left];
    const bool right_click = button_released(input, Input::Right) && right && right->path == pressed_[Input::Right];
    if (button_released(input, Input::Left)) {
        release(left, Input::Left, out);
    }
    if (button_released(input, Input::Right)) {
        release(right, Input::Right, out);
    }
    if (left_click) {
        request_menu(*left, Input::Left, point, out);
    }
    if (right_click) {
        request_menu(*right, Input::Right, point, out);
    }

    // Cross of a Dialog released over it: `close`.
    const bool left_release = button_released(input, Input::Left);
    if (left_release && !dialog_close_.empty()) {
        if (input.hovered && surface.path == dialog_close_ && surface.dialog && surface.dialog->close.contains(point)) {
            queue_event(surface, "close", nullptr, out);
        }
        dialog_close_.clear();
    }

    // Overlay: `close` on a click on its backdrop, or Escape without focus.
    const bool closed_by_click = left_release && backdrop_ && on_backdrop();
    if (modal && (closed_by_click || (input.escape && !editing))) {
        queue_event(root, "close", nullptr, out);
    }
    if (left_release) {
        backdrop_ = false;
    }

    // A captured node stays hovered; the pressed node while it is hovered.
    if (!captured_.empty() && capture_hovered_) {
        hover(root, find_widget(root, captured_), false);
    }
    if (!input.down[Input::Left]) {
        press_origin_.clear();
    }
    else if (pressable_ && std::ranges::find(hovered_, pressed_[Input::Left]) != hovered_.end()) {
        pressed_node_ = pressed_[Input::Left];
    }

    update_tooltip(root, input);
    remember_buttons(input);
}

// --------------------------------------------------------------------------
void Interaction::update_tooltip(const Widget& root, const Input& input)
{
    // A press, a button held down, a move, the wheel or a key at this frame.
    bool press = false;
    bool held = false;
    for (const auto button : {Input::Left, Input::Right, Input::Middle}) {
        press = press || button_pressed(input, button);
        held = held || input.down[button];
    }
    const bool moved = input.pointer.x != tooltip_pointer_.x || input.pointer.y != tooltip_pointer_.y;
    const bool any_key = std::ranges::any_of(input.pressed, [](const bool pressed) { return pressed; });
    const bool wheel_or_key = input.wheel.x != 0 || input.wheel.y != 0 || input.key || input.escape || !input.text.empty() || any_key;
    tooltip_pointer_ = input.pointer;

    // Deepest hovered node that has a tooltip; hovered_ is empty while a list is open.
    std::string candidate;
    for (auto it = hovered_.rbegin(); it != hovered_.rend(); ++it) {
        if (const Widget* widget = find_widget(root, *it); widget && !tooltip_text(*widget).empty()) {
            candidate = *it;
            break;
        }
    }

    // A pressed node has no tooltip until the pointer leaves it.
    if (press) {
        tooltip_blocked_ = candidate;
    }
    else if (tooltip_blocked_ != candidate) {
        tooltip_blocked_.clear();
    }

    // None: hidden, the wait starts again.
    if (candidate.empty() || held || candidate == tooltip_blocked_) {
        hide_tooltip();
        tooltip_pending_ = candidate;
        tooltip_since_ = time_;
        return;
    }

    // The one shown: hidden by the wheel or a key.
    if (tooltip_ && tooltip_->path == candidate) {
        if (wheel_or_key) {
            hide_tooltip();
            tooltip_pending_ = candidate;
            tooltip_since_ = time_;
        }
        return;
    }

    // Another node while one is shown: at once.
    if (tooltip_) {
        tooltip_ = ShownTooltip{candidate, input.pointer};
        return;
    }

    // Otherwise after the delay without moving, or at once just after another one disappeared.
    if (candidate != tooltip_pending_ || moved || wheel_or_key) {
        tooltip_pending_ = candidate;
        tooltip_since_ = time_;
    }
    const bool switching = !tooltip_hidden_.empty() && tooltip_hidden_ != candidate && time_ - tooltip_hidden_at_ < kTooltipSwitch;
    if (switching || time_ - tooltip_since_ >= kTooltipDelay) {
        tooltip_ = ShownTooltip{candidate, input.pointer};
    }
}

// --------------------------------------------------------------------------
void Interaction::hide_tooltip()
{
    if (tooltip_) {
        tooltip_hidden_ = tooltip_->path;
        tooltip_hidden_at_ = time_;
        tooltip_.reset();
    }
}

// --------------------------------------------------------------------------
EditLayout Interaction::edit_layout(const FontMetrics& metrics, const Widget& edit) const
{
    // On a single line, without focus, the value is read from the start.
    const bool focused = edit.path == edit_;
    const Vec2 position = focused || is_multiline(edit) ? scroll_position(edit.path) : Vec2{};
    const std::string& text = focused ? editor_.text() : edit_value(edit);

    return sle::edit_layout(metrics, edit, text, position, true);
}

// --------------------------------------------------------------------------
const std::string& Interaction::hovered() const
{
    static const std::string none;
    if (hovered_.empty()) {
        return none;
    }

    return hovered_.back();
}

// --------------------------------------------------------------------------
Vec2 Interaction::scroll_position(const std::string& path) const
{
    const auto it = scrolls_.find(path);
    if (it == scrolls_.end()) {
        return {};
    }

    return it->second.position();
}

// --------------------------------------------------------------------------
// Scroll of a node that has bars, otherwise nothing.
// --------------------------------------------------------------------------
std::optional<ScrollLayout> Interaction::scroll_of(const Widget& widget, const FontMetrics& metrics) const
{
    if (widget.type == "TextEdit" && is_multiline(widget)) {
        return edit_layout(metrics, widget).scroll;
    }

    return widget.scroll;
}

// --------------------------------------------------------------------------
std::optional<float> Interaction::split_size(const Widget& widget, const Axis axis) const
{
    // Kept for this axis, while the written size has not changed.
    const auto it = splits_.find(widget.path);
    if (it == splits_.end() || it->second.axis != axis || !same_length(it->second.declared, declared_size(widget, axis))) {
        return std::nullopt;
    }

    return it->second.size * widget.box.k;
}

// --------------------------------------------------------------------------
// Forgets the sizes of the nodes whose written size has changed (the host has set it); that of an absent node
// is kept for its return.
// --------------------------------------------------------------------------
void Interaction::forget_splits(const Widget& root)
{
    std::erase_if(splits_, [&](const auto& entry) {
        const auto& [path, split] = entry;
        const Widget* widget = find_widget(root, path);
        return widget && !same_length(split.declared, declared_size(*widget, split.axis));
    });
}

// --------------------------------------------------------------------------
Vec2 Interaction::dialog_offset(const Widget& dialog) const
{
    // Kept while the written place has not changed.
    const auto it = dialog_moves_.find(dialog.path);
    if (it == dialog_moves_.end() || it->second.written != written_place(dialog)) {
        return {};
    }

    return {
        .x = it->second.offset.x * dialog.box.k,
        .y = it->second.offset.y * dialog.box.k,
    };
}

// --------------------------------------------------------------------------
std::string Interaction::node_at(const Widget& tree, const Vec2 point) const
{
    // The open context menu above everything.
    if (const auto hit = menu_ ? menu_->layout.at(point) : std::nullopt) {
        const MenuPanel& panel = menu_->layout.panels[hit->panel];
        return hit->row ? panel.rows[*hit->row].node->path : panel.container->path;
    }

    // The topmost Overlay, or the tree, with its Dialog nodes.
    const auto overlays = open_overlays(tree);
    const Widget& root = overlays.empty() ? tree : *overlays.back();
    const Widget* node = topmost(surface_at(root, point), point, [](const Widget&) { return true; });

    return node ? node->path : std::string();
}

// --------------------------------------------------------------------------
const Widget& Interaction::surface_at(const Widget& root, const Vec2 point) const
{
    // The front-most open Dialog under the point, otherwise the root.
    const auto dialogs = open_dialogs(root, dialog_order_);
    const auto it = std::find_if(dialogs.rbegin(), dialogs.rend(), [&](const Widget* dialog) { return dialog->rect.contains(point); });
    if (it == dialogs.rend()) {
        return root;
    }

    return **it;
}

// --------------------------------------------------------------------------
// Closed Dialog nodes removed from the order, those that open put in front; moves forgotten when the written
// place has changed, kept when the Dialog is absent. The nodes of the other roots are left as they are.
// --------------------------------------------------------------------------
void Interaction::update_dialogs(const Widget& root)
{
    // Open Dialog nodes, those of the Overlay nodes included.
    std::vector<const Widget*> open = open_dialogs(root, {});
    for (const Widget* overlay : open_overlays(root)) {
        std::ranges::copy(open_dialogs(*overlay, {}), std::back_inserter(open));
    }

    // Closed ones out of the order; new ones in front; moves of a changed place forgotten.
    std::erase_if(dialog_order_, [&](const std::string& path) {
        return is_inside(path, root.path) && std::ranges::find(open, path, &Widget::path) == open.end();
    });
    for (const Widget* dialog : open) {
        if (std::ranges::find(dialog_order_, dialog->path) == dialog_order_.end()) {
            dialog_order_.push_back(dialog->path);
            raise_dialog(dialog->path);
        }
        const auto it = dialog_moves_.find(dialog->path);
        if (it != dialog_moves_.end() && it->second.written != written_place(*dialog)) {
            dialog_moves_.erase(it);
        }
    }
}

// --------------------------------------------------------------------------
// In front, with the Dialog nodes that contain it.
// --------------------------------------------------------------------------
void Interaction::raise_dialog(const std::string& path)
{
    std::ranges::stable_partition(dialog_order_, [&](const std::string& other) { return !is_inside(path, other); });
}

// --------------------------------------------------------------------------
// Left press on the cross or on the rest of the title bar.
// --------------------------------------------------------------------------
void Interaction::press_dialog(const Widget& surface, const Vec2 point)
{
    if (!surface.dialog || !surface.box.enabled || !surface.dialog->title.contains(point)) {
        return;
    }
    if (surface.dialog->close.contains(point)) {
        dialog_close_ = surface.path;
        return;
    }

    dialog_ = surface.path;
    dialog_grab_ = {
        .x = point.x - surface.rect.x,
        .y = point.y - surface.rect.y,
    };
}

// --------------------------------------------------------------------------
// Dragged Dialog: the grabbed point follows the pointer, within the bounds.
// --------------------------------------------------------------------------
void Interaction::drag_dialog(const Widget& root, const Input& input)
{
    if (dialog_.empty()) {
        return;
    }

    // Still there and held, with a known pointer.
    const Widget* dialog = find_widget(root, dialog_);
    if (!dialog || !dialog->dialog || !input.down[Input::Left]) {
        dialog_.clear();
        return;
    }
    if (std::abs(input.pointer.x) > kNoPointer || std::abs(input.pointer.y) > kNoPointer) {
        return;
    }

    // New place, kept as a move from the written one if it changed.
    const DialogInfo& info = *dialog->dialog;
    const Vec2 position{
        .x = std::clamp(input.pointer.x - dialog_grab_.x, info.min.x, info.max.x),
        .y = std::clamp(input.pointer.y - dialog_grab_.y, info.min.y, info.max.y),
    };
    const bool still = std::abs(position.x - dialog->rect.x) < kPixelTolerance && std::abs(position.y - dialog->rect.y) < kPixelTolerance;
    if (still) {
        return;
    }
    dialog_moves_[dialog_] = {
        .offset =
            {
                .x = (position.x - info.place.x) / dialog->box.k,
                .y = (position.y - info.place.y) / dialog->box.k,
            },
        .written = written_place(*dialog),
    };
    layout_changed_ = true;
}

// --------------------------------------------------------------------------
bool Interaction::bar_active(const std::string& path, const Axis axis) const
{
    if (!scrolled_.empty()) {
        const auto it = scrolls_.find(scrolled_);
        return scrolled_ == path && it != scrolls_.end() && it->second.dragged() == axis;
    }

    return hovered_bar_ == path && hovered_bar_axis_ == axis;
}

// --------------------------------------------------------------------------
// Left press on a scroll bar, which takes it; false if there is none under the pointer.
// --------------------------------------------------------------------------
bool Interaction::press_bar(const Widget& surface, const Input& input, const FontMetrics& metrics)
{
    // A node placed above a bar hides it.
    const Vec2 point = input.pointer;
    const auto on_bar = [&](const Widget& widget) {
        const auto layout = scroll_of(widget, metrics);
        return layout && layout->bar_at(point).has_value();
    };
    const Widget* widget = topmost(surface, point, [&](const Widget& node) { return is_pointer_target(node) || on_bar(node); });
    if (!widget || !on_bar(*widget)) {
        return false;
    }

    // The bar takes the press: no click.
    ScrollState& state = scrolls_[widget->path];
    const Vec2 before = state.position();
    state.press(*scroll_of(*widget, metrics), point);
    layout_changed_ = layout_changed_ || (widget->scroll && state.position() != before);
    scrolled_ = widget->path;
    pressed_[Input::Left].clear();

    return true;
}

// --------------------------------------------------------------------------
// Dragged bar, bar under the pointer, wheel.
// --------------------------------------------------------------------------
void Interaction::update_scroll(const Widget& root, const Widget& surface, const Input& input, const FontMetrics& metrics)
{
    // Dragged bar: released with the button, or when its node is gone.
    if (!scrolled_.empty()) {
        ScrollState& state = scrolls_[scrolled_];
        const Widget* widget = find_widget(root, scrolled_);
        const auto layout = widget ? scroll_of(*widget, metrics) : std::nullopt;
        if (!layout || !input.down[Input::Left]) {
            state.release();
            scrolled_.clear();
        }
        else {
            const Vec2 before = state.position();
            state.drag(*layout, input.pointer);
            layout_changed_ = layout_changed_ || (widget->scroll && state.position() != before);
        }
    }
    if (!input.hovered) {
        return;
    }

    // Wheel: not for what is below a Dialog; Shift for horizontal (some platforms already swap the axes).
    captures_wheel_ = &surface != &root;
    const Vec2 point = input.pointer;
    Vec2 wheel = input.wheel;
    if (input.shift && wheel.x == 0) {
        std::swap(wheel.x, wheel.y);
    }

    // The deepest one that overflows, on an axis of the wheel if it turns.
    const bool turned = wheel.x != 0 || wheel.y != 0;
    const Widget* widget = topmost(surface, point, [&](const Widget& node) {
        const auto layout = scroll_of(node, metrics);
        if (!layout) {
            return false;
        }
        const Vec2 max = layout->max_position();
        const bool horizontal = max.x > 0 && (!turned || wheel.x != 0);
        const bool vertical = max.y > 0 && (!turned || wheel.y != 0);
        return horizontal || vertical;
    });
    if (!widget) {
        return;
    }

    // Its bar under the pointer, and its scroll by the wheel.
    captures_wheel_ = true;
    const ScrollLayout layout = *scroll_of(*widget, metrics);
    if (const auto axis = layout.bar_at(point)) {
        hovered_bar_ = widget->path;
        hovered_bar_axis_ = *axis;
    }
    if (turned) {
        const float step = kWheelLines * metrics.line_height(widget->box.font);
        ScrollState& state = scrolls_[widget->path];
        state.move_by(layout, {-wheel.x * step, -wheel.y * step});
        layout_changed_ = layout_changed_ || (widget->scroll && state.position() != layout.position);
    }
}

// --------------------------------------------------------------------------
// Hovered nodes, `target` (null if none) being the deepest one. When `held`, only those that contain the node of the
// press, up to the pointer, and all of them if the pointer is over it.
// --------------------------------------------------------------------------
void Interaction::hover(const Widget& surface, const Widget* target, const bool held)
{
    hovered_.clear();
    std::vector<const Widget*> chain;
    if (!target || !chain_to(surface, target->path, chain)) {
        return;
    }

    // Held: the part shared with the chain of the press.
    if (held) {
        std::vector<const Widget*> origin;
        if (press_origin_.empty() || !chain_to(surface, press_origin_, origin)) {
            return;
        }
        const auto [end, other] = std::ranges::mismatch(chain, origin);
        if (other != origin.end()) {
            chain.erase(end, chain.end());
        }
    }

    for (const Widget* widget : chain) {
        hovered_.push_back(widget->path);
    }
}

// --------------------------------------------------------------------------
// Left press consumed by `consumer` (null if none): click target kept until the release, focus removed, then
// behavior of its type.
// --------------------------------------------------------------------------
void Interaction::press(const Widget* consumer, Pointer& pointer)
{
    pressed_[Input::Left] = consumer ? consumer->path : std::string();
    const Widget* menu = consumer ? context_menu_of(*consumer) : nullptr;
    pressable_ = consumer && (consumer->widget_type().takes_clicks() || has_handler(*consumer, "click") || (menu && opens_on_click(*menu)));
    if (!edit_.empty() && (!consumer || consumer->path != edit_)) {
        blur();
    }
    drop_capture();
    if (consumer) {
        consumer->widget_type().press(*consumer, pointer);
    }
}

// --------------------------------------------------------------------------
// Node that captured the pointer: drag while the left button is held down, otherwise release over `consumer`
// (null if none). Dropped without release if it is gone (reload, hidden).
// --------------------------------------------------------------------------
void Interaction::drag_captured(const Widget& root, const Widget* consumer, Pointer& pointer)
{
    if (captured_.empty()) {
        return;
    }
    const Widget* captured = find_widget(root, captured_);
    if (!captured) {
        drop_capture();
        return;
    }
    if (pointer.input().down[Input::Left]) {
        captured->widget_type().drag(*captured, pointer);
        return;
    }

    captured->widget_type().release(*captured, consumer && consumer->path == captured_, pointer);
    drop_capture();
}

// --------------------------------------------------------------------------
void Interaction::drop_capture()
{
    captured_.clear();
    capture_hovered_ = false;
    capture_state_ = nullptr;
}

// --------------------------------------------------------------------------
// Press on a TextEdit: focus, caret or selected word, start of a dragged selection.
// --------------------------------------------------------------------------
void Interaction::press_edit(const Widget& edit, const Input& input, const FontMetrics& metrics)
{
    // A new focus starts from the value; a single line from the start.
    const bool same = edit_ == edit.path;
    if (!same) {
        edit_ = edit.path;
        editor_.start(edit_value(edit));
        submitted_ = false;
        if (!is_multiline(edit)) {
            scrolls_.erase(edit.path);
        }
    }

    // Caret under the pointer; Shift extends the selection of the same TextEdit.
    const Font& font = edit.box.font;
    const EditLayout layout = edit_layout(metrics, edit);
    const Vec2 origin = layout.origin();
    const Vec2 point{
        .x = input.pointer.x - origin.x,
        .y = input.pointer.y - origin.y,
    };
    const std::size_t caret = caret_at(metrics, font, editor_.text(), point, layout.lines);
    const bool word = input.double_click[Input::Left];
    editor_.move_to(caret, same && input.shift && !word);

    // Double click: the word under the pointer, which is before the caret if the pointer is to its left.
    if (word) {
        if (point.x < caret_point(metrics, font, editor_.text(), caret, layout.lines).x) {
            editor_.left(false, false);
        }
        editor_.select_word(editor_.caret());
    }

    selecting_ = !word;
    reveal_ = true;
    drag_pointer_ = input.pointer;
    drag_time_ = input.time;
    caret_time_ = input.time;
}

// --------------------------------------------------------------------------
// Dragged selection: follows the pointer moves; outside the text, also advances without a move, at the rate
// of kDragScrollDelay. A still pointer inside the text has no effect, even if the text scrolls.
// --------------------------------------------------------------------------
void Interaction::drag_selection(const Widget& edit, const Input& input, const FontMetrics& metrics)
{
    if (!selecting_) {
        return;
    }
    if (!input.down[Input::Left]) {
        selecting_ = false;
        return;
    }

    const EditLayout layout = edit_layout(metrics, edit);
    const Vec2 point = input.pointer;
    const Vec2 origin = layout.origin();
    const bool moved = point.x != drag_pointer_.x || point.y != drag_pointer_.y;
    if (!moved && (layout.text.contains(point) || input.time - drag_time_ < kDragScrollDelay)) {
        return;
    }

    const Vec2 in_text{
        .x = point.x - origin.x,
        .y = point.y - origin.y,
    };
    editor_.move_to(caret_at(metrics, edit.box.font, editor_.text(), in_text, layout.lines), true);
    reveal_ = true;
    drag_pointer_ = point;
    drag_time_ = input.time;
}

// --------------------------------------------------------------------------
bool Interaction::caret_visible() const
{
    return !blink_ || std::fmod(time_ - caret_time_, kCaretPeriod) <= kCaretShown;
}

// --------------------------------------------------------------------------
// Release over `consumer` (null if none): click, if it is the pressed node.
// --------------------------------------------------------------------------
void Interaction::release(const Widget* consumer, const Input::Button button, std::vector<QueuedEvent>& out)
{
    std::string& pressed = pressed_[button];
    if (consumer && consumer->box.enabled && consumer->path == pressed) {
        const char* event = button == Input::Left ? "click" : "right-click";
        queue_event(*consumer, event, nullptr, out);
    }
    pressed.clear();
}

// --------------------------------------------------------------------------
// Open list of a Combo; false if the Combo is gone (the frame then follows its normal course).
// --------------------------------------------------------------------------
bool Interaction::update_combo(const Widget& root, const Input& input, std::vector<QueuedEvent>& out)
{
    const Widget* combo = find_widget(root, combo_);
    if (!combo) {
        close_combo();
        return false;
    }

    // The wheel scrolls the list, or nothing; Escape or a press outside the list closes it.
    captures_wheel_ = true;
    ComboList list = combo_list(*combo, root.rect, combo_scroll_.position().y);
    const Vec2 point = input.pointer;
    const bool left_press = input.hovered && button_pressed(input, Input::Left);
    const bool right_press = input.hovered && button_pressed(input, Input::Right);
    if (input.pressed[Input::KeyEscape] || ((left_press || right_press) && !list.rect.contains(point))) {
        close_combo();
        return true;
    }

    // Bar: dragged thumb, press on the bar, wheel over the list.
    if (combo_scroll_.dragged()) {
        if (input.down[Input::Left]) {
            combo_scroll_.drag(list.scroll, point);
        }
        else {
            combo_scroll_.release();
        }
    }
    const bool on_bar = left_press && combo_scroll_.press(list.scroll, point);
    if (input.hovered && input.wheel.y != 0 && list.rect.contains(point)) {
        combo_scroll_.move_by(list.scroll, {0, -input.wheel.y * kWheelLines * list.item_height});
    }
    list = combo_list(*combo, root.rect, combo_scroll_.position().y);
    if (combo_scroll_.dragged() || (input.hovered && list.scroll.bar_at(point))) {
        hovered_bar_ = combo_;
        hovered_bar_axis_ = Axis::Y;
    }

    // Item under the pointer, none while the bar is used.
    const bool dragging = combo_scroll_.dragged().has_value();
    combo_item_ = std::nullopt;
    if (input.hovered && !dragging) {
        combo_item_ = list.at(point);
    }
    if (on_bar || dragging) {
        combo_pressed_.reset();
        return true;
    }

    // Item pressed then released: `change` with its index, and the list closes.
    if (left_press) {
        combo_pressed_ = combo_item_;
    }
    if (button_released(input, Input::Left) && combo_pressed_) {
        if (combo_item_ == combo_pressed_) {
            queue_event(*combo, "change", static_cast<int>(*combo_item_), out);
            close_combo();
        }
        else {
            combo_pressed_.reset();
        }
    }

    return true;
}

// --------------------------------------------------------------------------
std::vector<std::string> OpenMenu::highlighted_rows() const
{
    std::vector<std::string> rows = open;
    if (!highlighted.empty()) {
        rows.push_back(highlighted);
    }

    return rows;
}

// --------------------------------------------------------------------------
// Click on `node` that asks for its ContextMenu, if this click opens it: at the next frame without `open`, by the host
// with it; `change` (true) for the host.
// --------------------------------------------------------------------------
void Interaction::request_menu(const Widget& node, const Input::Button button, const Vec2 point, std::vector<QueuedEvent>& out)
{
    const Widget* menu = context_menu_of(node);
    const bool left = button == Input::Left;
    if (!menu || !node.box.enabled || opens_on_click(*menu) != left) {
        return;
    }

    // At the pointer for a right click, under the node for a left one.
    const std::optional<Vec2> pointer = left ? std::nullopt : std::optional<Vec2>(point);
    const MenuRequest request{
        .node = node.path,
        .pointer = pointer,
    };

    // Kept by the host: asked for, opened when its `open` becomes true.
    if (host_keeps_open(*menu)) {
        menu_request_ = request;
        queue_event(*menu, "change", true, out);
        return;
    }

    menu_pending_ = request;
}

// --------------------------------------------------------------------------
// Context menu of the node clicked at the previous frame, if it is still there and kept by the engine: opened, then
// signaled to the host.
// --------------------------------------------------------------------------
void Interaction::open_pending_menu(const Widget& root, const Widget& tree, const FontMetrics& metrics, std::vector<QueuedEvent>& out)
{
    const MenuRequest request = *std::exchange(menu_pending_, std::nullopt);
    const Widget* node = find_widget(root, request.node);
    const Widget* menu = node ? context_menu_of(*node) : nullptr;
    if (!menu || host_keeps_open(*menu)) {
        return;
    }

    open_menu(*node, *menu, menu_anchor(*node, request.pointer), false, tree, metrics);
    queue_event(*menu, "change", true, out);
}

// --------------------------------------------------------------------------
// Context menu kept by the host: closed when its `open` is no longer true, opened when one becomes true.
// --------------------------------------------------------------------------
void Interaction::follow_host_menu(const Widget& root, const Widget& tree, const FontMetrics& metrics, std::vector<QueuedEvent>& out)
{
    const std::optional<MenuRequest> request = std::exchange(menu_request_, std::nullopt);

    // The open one stays while its parent is there and enabled, and its `open` true.
    if (menu_ && menu_->host) {
        const Widget* node = find_widget(root, menu_->parent);
        const Widget* menu = node ? context_menu_of(*node) : nullptr;
        if (menu && node->box.enabled && menu->path == menu_->tree.path && get(*menu, Property::open).truthy()) {
            return;
        }
        menu_.reset();
    }

    // A menu that the host opens, in front of that of the engine, which closes.
    const Widget* node = host_open_menu(root);
    if (!node) {
        return;
    }
    if (menu_) {
        close_menu(tree, out);
    }

    // At the pointer of the right click that asked for it at the last frame, otherwise under its parent.
    const std::optional<Vec2> pointer = request && request->node == node->path ? request->pointer : std::nullopt;
    open_menu(*node, *context_menu_of(*node), menu_anchor(*node, pointer), true, tree, metrics);
}

// --------------------------------------------------------------------------
// ContextMenu `menu` of `node`, copied and opened against `anchor`.
// --------------------------------------------------------------------------
void Interaction::open_menu(const Widget& node, const Widget& menu, const Rect& anchor, const bool host, const Widget& tree,
                            const FontMetrics& metrics)
{
    // The rest of the interaction dropped.
    close_combo();
    blur();
    drop_capture();
    for (auto& pressed : pressed_) {
        pressed.clear();
    }
    press_origin_.clear();

    // The ContextMenu copied, its handlers evaluated once for all; one menu open, not scrolled.
    menu_.emplace();
    menu_->tree = menu;
    relink_parents(menu_->tree);
    freeze_handlers(menu_->tree);
    menu_->parent = node.path;
    menu_->host = host;
    menu_->anchor = anchor;
    menu_->area = tree.rect;
    menu_->scrolls.resize(1);
    layout_menu(metrics);
}

// --------------------------------------------------------------------------
void Interaction::layout_menu(const FontMetrics& metrics)
{
    OpenMenu& menu = *menu_;
    std::vector<float> scrolls;
    for (const ScrollState& scroll : menu.scrolls) {
        scrolls.push_back(scroll.position().y);
    }
    menu.layout = menu_layout(menu.tree, menu.open, menu.anchor, menu.area, metrics, scrolls);
}

// --------------------------------------------------------------------------
// Closing of the open menu: signaled by `change` (false); without `open`, the engine closes it, otherwise it stays
// open until the host changes `open`.
// --------------------------------------------------------------------------
void Interaction::close_menu(const Widget& tree, std::vector<QueuedEvent>& out)
{
    if (const Widget* menu = find_widget(tree, menu_->tree.path)) {
        queue_event(*menu, "change", false, out);
    }
    if (!menu_->host) {
        menu_.reset();
    }
}

// --------------------------------------------------------------------------
// Row under the pointer: highlighted, it opens the submenu of a Menu and closes those of the other rows of its menu.
// --------------------------------------------------------------------------
void Interaction::highlight_menu_row(const MenuLayout::Hit& hit)
{
    OpenMenu& menu = *menu_;
    const Widget& row = *menu.layout.panels[hit.panel].rows[*hit.row].node;
    const std::size_t level = hit.panel;

    // Disabled: shown, without effect: neither highlighted nor opened.
    if (!row.box.enabled) {
        menu.open.resize(std::min(menu.open.size(), level));
        menu.scrolls.resize(menu.open.size() + 1);
        return;
    }

    if (row.type != "Separator") {
        menu.highlighted = row.path;
    }

    // Its submenu kept if it is already open, otherwise those of this level closed and its own opened.
    const bool submenu = row.type == "Menu" && !menu_rows(row).empty();
    if (submenu && menu.open.size() > level && menu.open[level] == row.path) {
        menu.open.resize(level + 1);
    }
    else {
        menu.open.resize(std::min(menu.open.size(), level));
        if (submenu) {
            menu.scrolls.resize(level + 1);
            menu.open.push_back(row.path);
        }
    }
    menu.scrolls.resize(menu.open.size() + 1);
}

// --------------------------------------------------------------------------
// Open context menu; false if it closes because the root changed size (the frame then follows its normal course).
// --------------------------------------------------------------------------
bool Interaction::update_menu(const Widget& tree, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out)
{
    // New size of the root: closed; that of the host opens again at the next frame, against its new place.
    OpenMenu& menu = *menu_;
    if (tree.rect.w != menu.area.w || tree.rect.h != menu.area.h) {
        if (!menu.host) {
            close_menu(tree, out);
        }
        menu_.reset();
        return false;
    }

    // The wheel scrolls a menu, or nothing.
    captures_wheel_ = true;
    layout_menu(metrics);
    const Vec2 point = input.pointer;

    // Escape: the deepest submenu closes, or the menu.
    if (input.escape) {
        if (menu.open.empty()) {
            close_menu(tree, out);
            return true;
        }
        menu.open.pop_back();
        menu.scrolls.resize(menu.open.size() + 1);
        menu.dragged.reset();
        menu.highlighted.clear();
        layout_menu(metrics);
        return true;
    }

    // A press outside the menus closes them.
    bool any_press = false;
    for (const auto button : {Input::Left, Input::Right, Input::Middle}) {
        any_press = any_press || (input.hovered && button_pressed(input, button));
    }
    if (any_press && !menu.layout.at(point)) {
        close_menu(tree, out);
        return true;
    }

    // Bars: dragged thumb, press on a bar, wheel over a menu.
    if (menu.dragged) {
        ScrollState& scroll = menu.scrolls[*menu.dragged];
        if (input.down[Input::Left] && *menu.dragged < menu.layout.panels.size()) {
            scroll.drag(menu.layout.panels[*menu.dragged].scroll, point);
        }
        else {
            scroll.release();
            menu.dragged.reset();
        }
        layout_menu(metrics);
    }
    const bool left_press = input.hovered && button_pressed(input, Input::Left);
    bool on_bar = false;
    const auto hit = input.hovered ? menu.layout.at(point) : std::nullopt;
    if (hit && left_press) {
        ScrollState& scroll = menu.scrolls[hit->panel];
        on_bar = scroll.press(menu.layout.panels[hit->panel].scroll, point);
        if (scroll.dragged()) {
            menu.dragged = hit->panel;
        }
        layout_menu(metrics);
    }
    if (hit && input.wheel.y != 0) {
        const MenuPanel& panel = menu.layout.panels[hit->panel];
        const float line = panel.rows.empty() ? 0 : panel.rows.front().rect.h;
        menu.scrolls[hit->panel].move_by(panel.scroll, {0, -input.wheel.y * kWheelLines * line});
        layout_menu(metrics);
    }

    // Bar dragged or under the pointer.
    const auto over = input.hovered ? menu.layout.at(point) : std::nullopt;
    if (menu.dragged && *menu.dragged < menu.layout.panels.size()) {
        hovered_bar_ = menu.layout.panels[*menu.dragged].container->path;
        hovered_bar_axis_ = Axis::Y;
    }
    else if (over && menu.layout.panels[over->panel].scroll.bar_at(point)) {
        hovered_bar_ = menu.layout.panels[over->panel].container->path;
        hovered_bar_axis_ = Axis::Y;
    }

    // Row under the pointer.
    menu.highlighted.clear();
    if (over && over->row && !menu.dragged && !on_bar) {
        highlight_menu_row(*over);
        layout_menu(metrics);
    }

    // Left click on a MenuItem: its `click`, and the menus close.
    if (left_press && !on_bar) {
        const Widget* row = find_widget(menu.tree, menu.highlighted);
        menu.pressed = row && row->type == "MenuItem" ? menu.highlighted : std::string();
    }
    if (button_released(input, Input::Left)) {
        if (!menu.pressed.empty() && menu.pressed == menu.highlighted) {
            if (const Widget* item = find_widget(menu.tree, menu.pressed)) {
                queue_event(*item, "click", nullptr, out);
            }
            menu.pressed.clear();
            close_menu(tree, out);
            return true;
        }
        menu.pressed.clear();
    }

    return true;
}

// --------------------------------------------------------------------------
// Editing in the focused TextEdit.
// --------------------------------------------------------------------------
void Interaction::edit(const Widget& root, const Input& input, const FontMetrics& metrics, std::vector<QueuedEvent>& out)
{
    if (edit_.empty()) {
        return;
    }
    const Widget* edit = find_widget(root, edit_);
    if (!edit) {
        blur();
        return;
    }

    // Frame after a `submit`, whose action has run: the value of the host replaces the edited text.
    if (std::exchange(submitted_, false)) {
        const std::string value = edit_value(*edit);
        if (value != editor_.text()) {
            editor_.start(value);
            editor_.end(false, true);
            selecting_ = false;
            reveal_ = true;
            caret_time_ = input.time;
        }
    }

    // Disabled: selection and copy only.
    const bool multiline = is_multiline(*edit);
    const bool writable = edit->box.enabled;
    const Font& font = edit->box.font;
    const auto& pressed = input.pressed;
    const std::size_t old_caret = editor_.caret();
    const auto old_selection = editor_.selection();
    bool changed = false;
    bool submit = false;

    drag_selection(*edit, input, metrics);

    // Clipboard.
    if (pressed[Input::KeySelectAll]) {
        editor_.select_all();
    }
    if ((pressed[Input::KeyCopy] || pressed[Input::KeyCut]) && !editor_.selected_text().empty()) {
        copied_ = std::string(editor_.selected_text());
        if (pressed[Input::KeyCut] && writable) {
            changed |= editor_.erase();
        }
    }
    if (pressed[Input::KeyPaste] && writable) {
        changed |= editor_.insert(clean_text(input.clipboard, multiline));
    }

    // Typed text, control characters discarded.
    if (writable) {
        changed |= editor_.insert(printable_text(input.text));
    }

    // Erasing and moving keys.
    if (pressed[Input::KeyBackspace] && writable) {
        changed |= editor_.backspace();
    }
    if (pressed[Input::KeyDelete] && writable) {
        changed |= editor_.erase();
    }
    if (pressed[Input::KeyLeft]) {
        editor_.left(input.shift, input.ctrl);
    }
    if (pressed[Input::KeyRight]) {
        editor_.right(input.shift, input.ctrl);
    }
    if (pressed[Input::KeyUp] && multiline) {
        editor_.vertical(-1, input.shift, metrics, font, edit_layout(metrics, *edit).lines);
    }
    if (pressed[Input::KeyDown] && multiline) {
        editor_.vertical(1, input.shift, metrics, font, edit_layout(metrics, *edit).lines);
    }
    if (pressed[Input::KeyHome]) {
        editor_.home(input.shift, input.ctrl);
    }
    if (pressed[Input::KeyEnd]) {
        editor_.end(input.shift, input.ctrl);
    }

    // Enter: `submit` on a single line, a line break otherwise (Ctrl+Enter: nothing).
    if (pressed[Input::KeyEnter] && writable) {
        if (!multiline) {
            submit = true;
        }
        else if (!input.ctrl) {
            changed |= editor_.insert("\n");
        }
    }

    // Caret visible while typing and moving.
    if (changed || editor_.caret() != old_caret || editor_.selection() != old_selection) {
        caret_time_ = input.time;
    }

    // A move key without effect (Home at the start) also scrolls back to the caret.
    static_assert(Input::KeyBackspace == 0 && Input::KeyEnter + 1 == Input::KeyEscape);
    const bool moved = std::any_of(pressed, pressed + Input::KeyEscape, [](const bool key) { return key; });
    if (changed || moved || reveal_) {
        const EditLayout layout = edit_layout(metrics, *edit);
        scrolls_[edit_].move_to(layout.scroll, reveal_caret(metrics, *edit, editor_.text(), editor_.caret(), layout));
    }

    // Events, then Escape removes the focus.
    if (changed) {
        queue_event(*edit, "change", editor_.text(), out);
    }
    if (submit) {
        const std::size_t queued = out.size();
        queue_event(*edit, "submit", editor_.text(), out);
        submitted_ = out.size() > queued;
    }
    if (pressed[Input::KeyEscape]) {
        blur();
    }
}

// --------------------------------------------------------------------------
std::size_t dispatch_events(std::span<const QueuedEvent> events, const Actions& actions, RuntimeLog& log)
{
    std::size_t called = 0;
    for (const auto& event : events) {
        // A registered action.
        const auto pos = parse_pos(event.source);
        const auto action = actions.find(event.action);
        if (action == actions.end()) {
            log.warn(pos, fmt::format("action {}: not registered, call ignored", event.action));
            continue;
        }

        // Its arguments as values: an array or an object referenced in `events`.
        std::vector<Value> arguments;
        arguments.reserve(event.args.size());
        for (const auto& argument : event.args) {
            arguments.push_back(Value::from_json(argument));
        }
        if (call_action(action->second, event.action, arguments, pos, log)) {
            ++called;
        }
    }

    return called;
}

}   // namespace sle
