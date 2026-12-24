#include "editor.hpp"

#include <sle/internal/path_text.hpp>

#include "text_field.hpp"

#include <sle/internal/utf8.hpp>

#include <fmt/format.h>
#include <imgui.h>

#include <algorithm>
#include <ranges>
#include <string_view>

namespace editor {

namespace {

// Seconds between two looks at the files.
constexpr double kCheckPeriod = 0.25;

// Sizes in px, at density 1.
constexpr float kFontSize = 14.0f;
constexpr float kTreeWidth = 320.0f;
constexpr float kDiagnosticsHeight = 110.0f;
constexpr float kMinimumPanel = 80.0f;
constexpr float kOutline = 2.0f;
constexpr float kHandleSize = 7.0f;
constexpr float kHandleReach = 5.0f;     // of the pointer around the center of a handle
constexpr float kContainerEdge = 4.0f;   // where a node is dropped beside a container, not in it

// Parts of the window at the first frame.
constexpr float kCanvasPart = 0.55f;   // of the width left by the tree
constexpr float kTreePart = 0.4f;      // of the height of the left column

// Part of a line of the tree, at its top and at its bottom, where a node is dropped beside and not inside.
constexpr float kDropEdge = 0.25f;

constexpr float kMinimumZoom = 0.25f;
constexpr float kMaximumZoom = 4.0f;
constexpr int kMaximumSize = 8192;

// Selection, other nodes written at the same place, node under the pointer.
constexpr ImU32 kSelectedColor = IM_COL32(255, 140, 0, 255);
constexpr ImU32 kSamePlaceColor = IM_COL32(255, 140, 0, 110);
constexpr ImU32 kHoveredColor = IM_COL32(80, 160, 255, 255);
constexpr ImU32 kSelectedTextColor = IM_COL32(255, 140, 0, 60);

const ImVec4 kErrorColor{0.95f, 0.35f, 0.35f, 1.0f};
const ImVec4 kWarningColor{0.95f, 0.75f, 0.30f, 1.0f};

// --------------------------------------------------------------------------
// Text that is not a format.
// --------------------------------------------------------------------------
void text_of(const std::string_view text)
{
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
}

// --------------------------------------------------------------------------
float text_width(const std::string_view text)
{
    return ImGui::CalcTextSize(text.data(), text.data() + text.size()).x;
}

// --------------------------------------------------------------------------
void outline(ImDrawList& draw_list, const sle::Rect& rect, const ImU32 color)
{
    const float thickness = kOutline * ImGui::GetStyle().FontScaleDpi;
    draw_list.AddRect({rect.x, rect.y}, {rect.right(), rect.bottom()}, color, 0.0f, thickness);
}

}   // namespace

// --------------------------------------------------------------------------
Editor::Editor(demo::Host& host, const demo::HostOptions& options, const bool untitled)
    : host_(host), document_(host, options), untitled_(untitled)
{
}

// --------------------------------------------------------------------------
void Editor::frame(const float scale)
{
    ensure_fonts();
    handle_keys();

    // An edit goes on while its field, its drag… is active.
    if (!ImGui::IsAnyItemActive() && !drag_.active()) {
        document_.seal_history();
    }
    apply_selection();
    if (action_) {
        commit();
    }

    // Files changed on disk.
    if (ImGui::GetTime() >= next_check_) {
        document_.reload_if_changed();
        next_check_ = ImGui::GetTime() + kCheckPeriod;
    }

    // Window over the whole display.
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("##editor", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    draw_toolbar();

    // Panels above the diagnostics, whose height is changed by the lower edge of the panels.
    const float minimum = kMinimumPanel * scale;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float maximum_height = std::max(room.y - minimum, minimum);
    ImGui::SetNextWindowSizeConstraints({0, minimum}, {room.x, maximum_height});
    ImGui::BeginChild("panels", {0, room.y - kDiagnosticsHeight * scale}, ImGuiChildFlags_ResizeY);

    // Tree above the properties of the selected node.
    const float tree_width = kTreeWidth * scale;
    ImGui::SetNextWindowSizeConstraints({minimum, 0}, {std::max(room.x - 2 * minimum, minimum), room.y});
    ImGui::BeginChild("left", {tree_width, 0}, ImGuiChildFlags_ResizeX);
    ImGui::BeginChild("tree", {0, ImGui::GetContentRegionAvail().y * kTreePart}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY,
                      ImGuiWindowFlags_HorizontalScrollbar);
    draw_tree();
    ImGui::EndChild();
    ImGui::BeginChild("details", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    draw_details();
    ImGui::EndChild();
    ImGui::EndChild();

    // Layout, then the source in the rest of the width.
    run_action();
    ImGui::SameLine();
    const float available = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextWindowSizeConstraints({minimum, 0}, {std::max(available - minimum, minimum), room.y});
    ImGui::BeginChild("canvas", {(room.x - tree_width) * kCanvasPart, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX,
                      ImGuiWindowFlags_HorizontalScrollbar);
    draw_canvas(scale);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("sources");
    draw_sources();
    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::BeginChild("diagnostics", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    draw_diagnostics();
    ImGui::EndChild();
    draw_node_menu();
    draw_name_prompt();
    draw_save_question();
    ImGui::End();
}

// --------------------------------------------------------------------------
// Fonts of the panels, added before those of the layout: the first one is the font of the ImGui windows.
// --------------------------------------------------------------------------
void Editor::ensure_fonts()
{
    if (fonts_) {
        return;
    }

    // Regular faces only.
    std::vector<sle::ImGuiFontFace> faces;
    for (const auto& font : host_.fonts()) {
        const bool regular = font.face.weight == sle::FontWeight::Regular && font.face.style == sle::FontStyle::Normal;
        if (regular && !font.face.fallback) {
            faces.push_back({
                .family = font.face.family,
                .file = font.file,
            });
        }
    }
    fonts_ = std::make_unique<sle::ImGuiFonts>(faces, true);
    ImGui::GetStyle().FontSizeBase = kFontSize;
}

// --------------------------------------------------------------------------
void Editor::handle_keys()
{
    // During a drag on the drawing, only its cancellation.
    if (drag_.active()) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            drag_.cancel(document_);
        }
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
        document_.reload();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
        inspect_ = !inspect_;
    }

    handle_file_keys();

    // Undo and redo: those of the text being typed first, if any.
    constexpr ImGuiInputFlags kGlobal = ImGuiInputFlags_RouteGlobal;
    // Not under a question or the file dialog, whose text fields have the same keys.
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        return;
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, kGlobal | ImGuiInputFlags_Repeat)) {
        undo();
    }
    const bool redo_pressed = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, kGlobal | ImGuiInputFlags_Repeat) ||
                              ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, kGlobal | ImGuiInputFlags_Repeat);
    if (redo_pressed) {
        redo();
    }
    handle_structure_keys();
}

// --------------------------------------------------------------------------
// Not while a question is asked.
// --------------------------------------------------------------------------
void Editor::handle_file_keys()
{
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        return;
    }

    constexpr ImGuiInputFlags kFlags = ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_RouteOverActive;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, kFlags)) {
        save();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, kFlags)) {
        ask_file(FileRequest::SaveAs);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N, kFlags)) {
        ask_file(FileRequest::New);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, kFlags)) {
        ask_file(FileRequest::Open);
    }
}

// --------------------------------------------------------------------------
// Keys of the selected node, unless they are for a text, a menu or the layout.
// --------------------------------------------------------------------------
void Editor::handle_structure_keys()
{
    const LayoutNode* selected = document_.selected();
    const bool in_layout = !inspect_ && host_.engine().captures_keyboard();
    const bool in_popup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (!selected || in_layout || in_popup || ImGui::GetIO().WantTextInput) {
        return;
    }

    const std::string path = selected->box.path;
    const auto pressed = [](const ImGuiKeyChord keys, const ImGuiInputFlags flags = ImGuiInputFlags_None) {
        return ImGui::Shortcut(keys, ImGuiInputFlags_RouteGlobal | flags);
    };
    if (pressed(ImGuiKey_Delete)) {
        request([this, path] { document_.remove(path); });
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_D)) {
        request([this, path] { document_.duplicate(path); });
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_C)) {
        request([this, path] { copy(path); });
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_X)) {
        request([this, path] {
            copy(path);
            document_.remove(path);
        });
    }
    if (pressed(ImGuiMod_Ctrl | ImGuiKey_V)) {
        request([this, path] { paste(path); });
    }
    if (pressed(ImGuiMod_Alt | ImGuiKey_UpArrow, ImGuiInputFlags_Repeat)) {
        request([this, path] { document_.shift(path, Direction::Up); });
    }
    if (pressed(ImGuiMod_Alt | ImGuiKey_DownArrow, ImGuiInputFlags_Repeat)) {
        request([this, path] { document_.shift(path, Direction::Down); });
    }
}

// --------------------------------------------------------------------------
void Editor::run_action()
{
    if (!action_ || !document_.nodes_current()) {
        return;
    }
    const auto action = std::exchange(action_, nullptr);
    action();
    reveal_in_tree_ = true;
    reveal_in_source_ = true;
}

// --------------------------------------------------------------------------
void Editor::copy(const std::string& path)
{
    const std::string text = document_.copy(path);
    if (!text.empty()) {
        ImGui::SetClipboardText(text.c_str());
    }
}

// --------------------------------------------------------------------------
// In the node if it can have others, otherwise after it.
// --------------------------------------------------------------------------
void Editor::paste(const std::string& path)
{
    const auto index = document_.nodes().find(path);
    const char* text = ImGui::GetClipboardText();
    if (!index || !text) {
        return;
    }
    const LayoutNode& node = document_.nodes().all()[*index];
    const bool inside = takes_children(node.box.type) && !document_.is_instance(node);
    document_.add(text, path, inside ? Place::Inside : Place::After);
}

// --------------------------------------------------------------------------
// The click that selects a node leaves the field being typed, which belongs to the previous one.
// --------------------------------------------------------------------------
void Editor::apply_selection()
{
    if (!selection_) {
        return;
    }
    commit();
    document_.select(selection_->path);
    reveal_in_tree_ = true;
    reveal_in_source_ = selection_->in_source;
    selection_.reset();
}

// --------------------------------------------------------------------------
void Editor::commit()
{
    properties_.commit(document_);
    data_.commit(document_);
}

// --------------------------------------------------------------------------
void Editor::save(const FileRequest then)
{
    commit();
    if (untitled_) {
        file_action_ = {
            .request = FileRequest::SaveAs,
            .then = then,
        };
    }
    else if (document_.save()) {
        file_action_ = {
            .request = then,
        };
    }
}

// --------------------------------------------------------------------------
void Editor::ask_file(const FileRequest request)
{
    commit();
    if (request != FileRequest::SaveAs && document_.unsaved()) {
        question_ = request;
        open_question_ = true;
    }
    else {
        file_action_ = {
            .request = request,
        };
    }
}

// --------------------------------------------------------------------------
void Editor::undo()
{
    commit();
    document_.undo();
}

// --------------------------------------------------------------------------
void Editor::redo()
{
    commit();
    document_.redo();
}

// --------------------------------------------------------------------------
bool Editor::can_close()
{
    commit();
    if (document_.unsaved()) {
        ask_file(FileRequest::Close);
        return false;
    }

    return true;
}

// --------------------------------------------------------------------------
void Editor::draw_file_buttons()
{
    if (ImGui::Button("New")) {
        ask_file(FileRequest::New);
    }
    ImGui::SetItemTooltip("Ctrl+N");
    ImGui::SameLine();
    if (ImGui::Button("Open...")) {
        ask_file(FileRequest::Open);
    }
    ImGui::SetItemTooltip("Ctrl+O");
    ImGui::SameLine();
    ImGui::BeginDisabled(!document_.unsaved() && !document_.is_new());
    if (ImGui::Button("Save")) {
        save();
    }
    ImGui::SetItemTooltip("Every modified file (Ctrl+S)");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save as...")) {
        ask_file(FileRequest::SaveAs);
    }
    ImGui::SetItemTooltip("The layout, with its data, under another name (Ctrl+Shift+S)");
}

// --------------------------------------------------------------------------
void Editor::draw_toolbar()
{
    draw_file_buttons();

    // What the pointer does on the layout.
    ImGui::SameLine(0, ImGui::GetFontSize() * 2);
    ImGui::AlignTextToFramePadding();
    if (ImGui::RadioButton("Inspect", inspect_)) {
        inspect_ = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Interact", !inspect_)) {
        inspect_ = false;
    }
    ImGui::SetItemTooltip("The pointer and the keyboard go to the layout (F2)");

    // Zoom and size of the layout.
    const float field = ImGui::GetFontSize() * 8;
    ImGui::SameLine(0, ImGui::GetFontSize() * 2);
    ImGui::SetNextItemWidth(field);
    ImGui::SliderFloat("Zoom", &zoom_, kMinimumZoom, kMaximumZoom, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine(0, ImGui::GetFontSize() * 2);
    ImGui::Checkbox("Fit", &fit_);
    if (!fit_) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(field);
        ImGui::DragInt2("px", size_, 1.0f, 1, kMaximumSize, "%d", ImGuiSliderFlags_AlwaysClamp);
    }

    ImGui::SameLine(0, ImGui::GetFontSize() * 2);
    if (ImGui::Button("Reload")) {
        document_.reload();
    }
    ImGui::SetItemTooltip("F5; the files are also read again when they change");

    // Edits, with what they would undo or do again.
    const History& history = document_.history();
    ImGui::SameLine();
    ImGui::BeginDisabled(!history.can_undo());
    if (ImGui::Button("Undo")) {
        undo();
    }
    ImGui::SetItemTooltip("%s (Ctrl+Z)", history.undo_label().c_str());
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!history.can_redo());
    if (ImGui::Button("Redo")) {
        redo();
    }
    ImGui::SetItemTooltip("%s (Ctrl+Y)", history.redo_label().c_str());
    ImGui::EndDisabled();

    if (document_.outdated() && document_.drawable()) {
        ImGui::SameLine();
        ImGui::TextColored(kWarningColor, "Drawing of the last correct version");
    }
    if (!document_.message().empty()) {
        ImGui::SameLine();
        ImGui::TextColored(kWarningColor, "%s", document_.message().c_str());
    }
}

// --------------------------------------------------------------------------
void Editor::draw_tree()
{
    // Lines without a gap: a node is dropped between two others too.
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {style.FramePadding.x, style.ItemSpacing.y / 2});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {style.ItemSpacing.x, 0});
    for (const std::size_t root : document_.nodes().roots()) {
        draw_tree_node(root);
    }
    ImGui::PopStyleVar(2);
    reveal_in_tree_ = false;
}

// --------------------------------------------------------------------------
void Editor::draw_tree_node(const std::size_t index)
{
    const LayoutNode& node = document_.nodes().all()[index];
    const LayoutNode* selected = document_.selected();
    const bool is_selected = selected == &node;

    // Nodes that contain the selected one opened to show it.
    const bool contains_selected = selected && selected->box.path.starts_with(node.box.path + "/");
    if (reveal_in_tree_ && contains_selected) {
        ImGui::SetNextItemOpen(true);
    }

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_FramePadding;
    if (node.children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (is_selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    const std::string label = fmt::format("{}  {}###{}", node.box.type, path_segment(node.box.path), node.box.path);
    const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
    if (reveal_in_tree_ && is_selected && !ImGui::IsItemVisible()) {
        ImGui::SetScrollHereY();
    }
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
        selection_ = Selection{
            .path = node.box.path,
            .in_source = true,
        };
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        selection_ = Selection{
            .path = node.box.path,
            .in_source = true,
        };
        menu_node_ = node.box.path;
        open_menu_ = true;
    }
    drag_tree_node(node);

    if (open) {
        for (const std::size_t child : node.children) {
            draw_tree_node(child);
        }
        ImGui::TreePop();
    }
}

// --------------------------------------------------------------------------
// The node, just drawn in the tree, is dragged onto another one: before it, in it or after it, by the part of its line.
// --------------------------------------------------------------------------
void Editor::drag_tree_node(const LayoutNode& node)
{
    constexpr const char* kPayload = "node";
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kPayload, node.box.path.c_str(), node.box.path.size());
        text_of(path_segment(node.box.path));
        ImGui::EndDragDropSource();
    }
    if (!ImGui::BeginDragDropTarget()) {
        return;
    }

    // Edges of the line: beside the node; only them if it cannot have children, neither of them for a root.
    const ImVec2 corner = ImGui::GetItemRectMin();
    const ImVec2 opposite = ImGui::GetItemRectMax();
    const float position = (ImGui::GetMousePos().y - corner.y) / (opposite.y - corner.y);
    const bool has_inside = takes_children(node.box.type);
    const float edge = has_inside ? kDropEdge : 0.5f;
    Place place = Place::Inside;
    if (node.parent && position < edge) {
        place = Place::Before;
    }
    else if (node.parent && position >= 1.0f - edge) {
        place = Place::After;
    }

    // Shown until the button is released.
    constexpr ImGuiDragDropFlags kFlags = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPayload, kFlags)) {
        ImDrawList& draw_list = *ImGui::GetWindowDrawList();
        const float thickness = kOutline * ImGui::GetStyle().FontScaleDpi;
        if (place == Place::Inside) {
            draw_list.AddRect(corner, opposite, kHoveredColor, 0.0f, thickness);
        }
        else {
            const float line = place == Place::Before ? corner.y : opposite.y;
            draw_list.AddLine({corner.x, line}, {opposite.x, line}, kHoveredColor, thickness);
        }
        if (payload->IsDelivery()) {
            const std::string moved(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize));
            request([this, moved, target = node.box.path, place] { document_.move(moved, target, place); });
        }
    }
    ImGui::EndDragDropTarget();
}

// --------------------------------------------------------------------------
// Menu of a node of the tree or of the drawing.
// --------------------------------------------------------------------------
void Editor::draw_node_menu()
{
    constexpr const char* kMenu = "node menu";
    if (open_menu_) {
        ImGui::OpenPopup(kMenu);
        open_menu_ = false;
    }
    if (!ImGui::BeginPopup(kMenu)) {
        return;
    }
    const auto index = document_.nodes().find(menu_node_);
    if (!index) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    // New nodes.
    const LayoutNode& node = document_.nodes().all()[*index];
    const std::string path = menu_node_;
    const bool has_parent = node.parent.has_value();
    const bool has_inside = takes_children(node.box.type) && !document_.is_instance(node);
    draw_add_menu("Add inside", node, Place::Inside);
    draw_add_menu("Add before", node, Place::Before);
    draw_add_menu("Add after", node, Place::After);
    draw_wrap_menu(node);

    // Component.
    ImGui::Separator();
    if (ImGui::MenuItem("New component...", nullptr, false, has_parent)) {
        ask_name(NamePrompt::Kind::Component, path);
    }
    if (const auto place = document_.component_place(node); place && ImGui::MenuItem("Show its component")) {
        target_ = *place;
    }

    // Clipboard.
    ImGui::Separator();
    if (ImGui::MenuItem("Cut", "Ctrl+X", false, has_parent)) {
        request([this, path] {
            copy(path);
            document_.remove(path);
        });
    }
    if (ImGui::MenuItem("Copy", "Ctrl+C")) {
        request([this, path] { copy(path); });
    }
    if (ImGui::MenuItem(has_inside ? "Paste inside" : "Paste after", "Ctrl+V", false, has_inside || has_parent)) {
        request([this, path] { paste(path); });
    }
    if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, has_parent)) {
        request([this, path] { document_.duplicate(path); });
    }

    // Order and removal.
    ImGui::Separator();
    if (ImGui::MenuItem("Move up", "Alt+Up", false, has_parent)) {
        request([this, path] { document_.shift(path, Direction::Up); });
    }
    if (ImGui::MenuItem("Move down", "Alt+Down", false, has_parent)) {
        request([this, path] { document_.shift(path, Direction::Down); });
    }
    if (ImGui::MenuItem("Delete", "Del", false, has_parent)) {
        request([this, path] { document_.remove(path); });
    }
    ImGui::EndPopup();
}

// --------------------------------------------------------------------------
// Types that can go there, then the components of the files.
// --------------------------------------------------------------------------
void Editor::draw_add_menu(const char* label, const LayoutNode& target, const Place place)
{
    const bool inside = place == Place::Inside;
    const LayoutNode* parent = target.parent ? &document_.nodes().all()[*target.parent] : nullptr;
    if (inside) {
        parent = document_.is_instance(target) ? nullptr : &target;
    }
    const bool enabled = parent && takes_children(parent->box.type);
    if (!ImGui::BeginMenu(label, enabled)) {
        return;
    }

    std::string text;
    for (const std::string& type : new_node_types()) {
        if (allows_child(parent->box.type, type) && ImGui::MenuItem(type.c_str())) {
            text = new_node(type);
        }
    }
    const std::vector<std::string> components = document_.components();
    if (!components.empty()) {
        ImGui::Separator();
    }
    for (const std::string& component : components) {
        if (ImGui::MenuItem(component.c_str())) {
            text = component + " {}";
        }
    }
    if (!text.empty()) {
        request([this, text, path = target.box.path, place] { document_.add(text, path, place); });
    }
    ImGui::EndMenu();
}

// --------------------------------------------------------------------------
void Editor::draw_wrap_menu(const LayoutNode& node)
{
    if (!ImGui::BeginMenu("Wrap in", node.parent.has_value())) {
        return;
    }
    for (const char* type : {"Row", "Column", "Stack", "Scroll"}) {
        if (ImGui::MenuItem(type, nullptr, false, document_.can_wrap(node, type))) {
            request([this, path = node.box.path, type] { document_.wrap(path, type); });
        }
    }
    ImGui::EndMenu();
}

// --------------------------------------------------------------------------
void Editor::ask_name(const NamePrompt::Kind kind, const std::string& path)
{
    prompt_ = NamePrompt{
        .kind = kind,
        .path = path,
        .name = {},
        .properties = {},
        .open = true,
    };
    if (kind == NamePrompt::Kind::Style) {
        prompt_->properties = document_.style_properties();
    }
}

// --------------------------------------------------------------------------
void Editor::draw_name_prompt()
{
    if (!prompt_) {
        return;
    }
    const bool is_style = prompt_->kind == NamePrompt::Kind::Style;
    const char* title = is_style ? "New style" : "New component";
    if (std::exchange(prompt_->open, false)) {
        ImGui::OpenPopup(title);
    }
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        prompt_.reset();
        return;
    }

    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    text_field("name", is_style ? "accent" : "Card", prompt_->name);
    if (is_style) {
        text_of("Properties moved to the style:");
    }
    for (Document::StyleProperty& property : prompt_->properties) {
        ImGui::Checkbox(property.name.c_str(), &property.chosen);
    }

    // Created with a correct name only.
    const bool correct = is_style ? document_.can_name_style(prompt_->name) : document_.can_name_component(prompt_->name);
    if (!correct && !prompt_->name.empty()) {
        ImGui::TextColored(kWarningColor, "%s",
                           is_style ? "Already used, or not a style name (accent)" : "Already used, or not a type name (Card)");
    }
    ImGui::BeginDisabled(!correct);
    const bool created = ImGui::Button("Create") || (correct && ImGui::IsKeyPressed(ImGuiKey_Enter, false));
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool canceled = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (created) {
        request([this, prompt = *prompt_] {
            if (prompt.kind == NamePrompt::Kind::Component) {
                document_.extract_component(prompt.path, prompt.name);
                return;
            }
            std::vector<std::string> properties;
            for (const auto& [name, chosen] : prompt.properties) {
                if (chosen) {
                    properties.push_back(name);
                }
            }
            document_.extract_style(prompt.name, properties);
        });
    }
    if (created || canceled) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// --------------------------------------------------------------------------
void Editor::draw_details()
{
    const LayoutNode* node = document_.selected();
    if (!node) {
        ImGui::TextDisabled("No selected node");
        return;
    }

    // Size in px, as it would be written.
    const float pixel = node->box.scale;
    text_of(node->box.type);
    text_of(node->box.path);
    text_of(node->box.source);
    text_of(fmt::format("{:.4g} x {:.4g} px", node->box.rect.w / pixel, node->box.rect.h / pixel));

    // Nodes written at the same place: iterations of a `for`, uses of a component.
    if (node->place) {
        const auto same = std::ranges::count(document_.nodes().all(), node->place, &LayoutNode::place);
        if (same > 1) {
            text_of(fmt::format("{} nodes written here", same));
        }
    }

    // Its handlers.
    if (!node->box.handlers.empty()) {
        ImGui::Separator();
    }
    for (const auto& handler : node->box.handlers) {
        text_of(fmt::format("on {}: {}", handler.event, handler.action));
    }

    ImGui::Separator();
    const std::string path = node->box.path;
    properties_.draw(document_);
    if (properties_.take_new_style()) {
        ask_name(NamePrompt::Kind::Style, path);
    }
    if (const std::string style = properties_.take_shown_style(); !style.empty()) {
        target_ = document_.style_place(style);
    }
}

// --------------------------------------------------------------------------
void Editor::draw_canvas(const float scale)
{
    if (!document_.drawable()) {
        ImGui::TextDisabled("No layout loaded yet");
        document_.update_nodes();
        return;
    }

    // The layout in a window of its size, which scrolls in the panel if it is larger.
    const float pixel = scale * zoom_;
    const ImVec2 size =
        fit_ ? ImGui::GetContentRegionAvail() : ImVec2(static_cast<float>(size_[0]) * pixel, static_cast<float>(size_[1]) * pixel);
    const ImGuiWindowFlags flags = inspect_ ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None;
    ImGui::BeginChild("layout", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | flags);

    // Background of the window of a host, then the layout.
    ImDrawList& draw_list = *ImGui::GetWindowDrawList();
    const ImVec2 corner = ImGui::GetWindowPos();
    const sle::Color background = host_.engine().colors().background;
    draw_list.AddRectFilled(corner, {corner.x + size.x, corner.y + size.y},
                            IM_COL32(background.r, background.g, background.b, background.a));
    sle::StatePreview preview;
    if (inspect_ && document_.selected()) {
        preview.path = document_.selected()->box.path;
        preview.state = properties_.state();
    }
    host_.frame(pixel, true, !inspect_, preview);
    document_.update_nodes();

    // Node under the pointer, selected by a click.
    std::optional<std::size_t> hovered;
    if (inspect_ && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
        const ImVec2 pointer = ImGui::GetMousePos();
        hovered = document_.nodes().at_point({.x = pointer.x, .y = pointer.y});
        if (hovered && !drag_.active() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            menu_node_ = document_.nodes().all()[*hovered].box.path;
            selection_ = Selection{
                .path = menu_node_,
                .in_source = true,
            };
            open_menu_ = true;
        }
    }
    draw_selection(draw_list, drag_.dragging() ? std::nullopt : hovered);
    draw_drop(draw_list);
    draw_handles(draw_list, scale);
    handle_pointer(scale, hovered);
    ImGui::EndChild();
}

// --------------------------------------------------------------------------
// Left button on the drawing. At the end of the frame: an edit reads the files again, and its nodes are those of the next
// drawing.
// --------------------------------------------------------------------------
void Editor::handle_pointer(const float scale, const std::optional<std::size_t> hovered)
{
    if (!inspect_) {
        drag_ = {};
        return;
    }

    // Press: on a node, or on a handle, whose half is outside of its node.
    const ImVec2 mouse = ImGui::GetMousePos();
    const sle::Vec2 pointer{
        .x = mouse.x,
        .y = mouse.y,
    };
    const bool over = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (over && !drag_.active() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const CanvasDrag::Reach reach{
            .handle = kHandleReach * scale,
            .threshold = ImGui::GetIO().MouseDragThreshold,
            .edge = kContainerEdge * scale,
        };
        const std::string selected = drag_.press(document_, pointer, reach);
        if (!selected.empty()) {
            selection_ = Selection{
                .path = selected,
                .in_source = true,
            };
        }
    }

    // Shape of the pointer over a handle.
    const LayoutNode* node = document_.selected();
    const auto handle = over && node ? handle_at(document_.nodes(), *node, pointer, kHandleReach * scale) : std::nullopt;
    if (handle && !drag_.dragging()) {
        switch (*handle) {
            case Handle::Right:
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                break;
            case Handle::Bottom:
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
                break;
            case Handle::Corner:
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
                break;
        }
    }
    if (!drag_.active()) {
        return;
    }

    // Drag, then release.
    if (drag_.resizing() && node) {
        const sle::Rect& rect = node->box.rect;
        ImGui::SetTooltip("%.0f x %.0f px", rect.w / node->box.scale, rect.h / node->box.scale);
    }
    drag_.move(document_, pointer);
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        return;
    }
    const CanvasDrag::Release release = drag_.release(document_);
    if (!release.selected.empty()) {
        selection_ = Selection{
            .path = release.selected,
            .in_source = true,
        };
    }
    if (!release.moved.empty()) {
        request([this, release] { document_.move(release.moved, release.target, release.place); });
    }
}

// --------------------------------------------------------------------------
// Of the selected node.
// --------------------------------------------------------------------------
void Editor::draw_handles(ImDrawList& draw_list, const float scale) const
{
    const LayoutNode* selected = document_.selected();
    if (!inspect_ || !selected) {
        return;
    }

    const float half = kHandleSize / 2 * scale;
    for (const Handle handle : handles_of(document_.nodes(), *selected)) {
        const sle::Vec2 center = handle_center(selected->box.rect, handle);
        const ImVec2 corner{center.x - half, center.y - half};
        const ImVec2 opposite{center.x + half, center.y + half};
        draw_list.AddRectFilled(corner, opposite, IM_COL32_WHITE);
        draw_list.AddRect(corner, opposite, kSelectedColor);
    }
}

// --------------------------------------------------------------------------
// Container that receives the dragged node, and its place in it.
// --------------------------------------------------------------------------
void Editor::draw_drop(ImDrawList& draw_list) const
{
    const auto& drop = drag_.drop();
    if (!drop || drop->container >= document_.nodes().all().size()) {
        return;
    }
    outline(draw_list, document_.nodes().all()[drop->container].box.rect, kHoveredColor);
    if (drop->place != Place::Inside) {
        const float thickness = 2 * kOutline * ImGui::GetStyle().FontScaleDpi;
        const sle::Rect& mark = drop->mark;
        draw_list.AddLine({mark.x, mark.y}, {mark.right(), mark.bottom()}, kHoveredColor, thickness);
    }
}

// --------------------------------------------------------------------------
void Editor::draw_selection(ImDrawList& draw_list, const std::optional<std::size_t> hovered) const
{
    // The selected node above those written at the same place.
    const LayoutNode* selected = document_.selected();
    if (selected && selected->place) {
        for (const LayoutNode& node : document_.nodes().all()) {
            if (node.place == selected->place) {
                outline(draw_list, node.box.rect, kSamePlaceColor);
            }
        }
    }
    if (selected) {
        outline(draw_list, selected->box.rect, kSelectedColor);
    }

    if (hovered) {
        const LayoutNode& node = document_.nodes().all()[*hovered];
        outline(draw_list, node.box.rect, kHoveredColor);
        ImGui::SetTooltip("%s  %s", node.box.type.c_str(), path_segment(node.box.path).c_str());
    }
}

// --------------------------------------------------------------------------
// One tab per file, that of the target in front, then the data.
// --------------------------------------------------------------------------
void Editor::draw_sources()
{
    // Place of the selected node, in the drawing of this frame.
    const LayoutNode* selected = document_.selected();
    if (reveal_in_source_ && selected && selected->place) {
        const auto source = std::ranges::find(document_.sources(), selected->place->file, &SourceText::name);
        target_ = SourceLine{
            .file = source->name(),
            .line = source->line_of(selected->place->range.begin),
        };
    }
    reveal_in_source_ = false;

    if (!ImGui::BeginTabBar("files", ImGuiTabBarFlags_FittingPolicyScroll)) {
        return;
    }
    for (const SourceText& source : document_.sources()) {
        const bool targeted = target_ && target_->file == source.name();
        ImGuiTabItemFlags flags = targeted ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        if (document_.unsaved(source)) {
            flags |= ImGuiTabItemFlags_UnsavedDocument;
        }
        if (ImGui::BeginTabItem(source.name().c_str(), nullptr, flags)) {
            ImGui::BeginChild("text", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
            draw_source(source);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
    }
    draw_data();
    ImGui::EndTabBar();
}

// --------------------------------------------------------------------------
// Last tab: the data document, or the button that creates it.
// --------------------------------------------------------------------------
void Editor::draw_data()
{
    const std::string name = sle::to_utf8(document_.data_file().filename());
    if (document_.data_text().empty()) {
        ImGui::BeginDisabled(document_.outdated());
        const bool pressed = ImGui::TabItemButton("+ data", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip);
        ImGui::SetItemTooltip("New %s, with an example of each variable that the layout reads", name.c_str());
        ImGui::EndDisabled();
        if (pressed) {
            commit();
            const std::string error = document_.create_data();
            show_data_ = error.empty();
            document_.report(error);
        }
        return;
    }

    ImGuiTabItemFlags flags = document_.unsaved_data() ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
    if (std::exchange(show_data_, false)) {
        flags |= ImGuiTabItemFlags_SetSelected;
    }
    if (ImGui::BeginTabItem(name.c_str(), nullptr, flags)) {
        ImGui::BeginChild("data", {0, 0}, ImGuiChildFlags_Borders);
        data_.draw(document_);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
}

// --------------------------------------------------------------------------
void Editor::draw_source(const SourceText& source)
{
    ImGui::PushFont(&fonts_->get("mono"), 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    const float line_height = ImGui::GetTextLineHeightWithSpacing();
    const std::string last_number = std::to_string(source.line_count());
    const float margin = text_width(last_number) + ImGui::GetFontSize();

    // Target in the middle, unless its line is already in sight.
    if (target_ && target_->file == source.name()) {
        const float top = static_cast<float>(target_->line - 1) * line_height;
        const float height = ImGui::GetWindowHeight();
        const bool in_sight = top >= ImGui::GetScrollY() && top + line_height <= ImGui::GetScrollY() + height;
        if (!in_sight) {
            ImGui::SetScrollY(std::max(top - height / 2, 0.0f));
        }
        target_.reset();
    }

    // Statement of the selected node, and lines with a diagnostic.
    const LayoutNode* selected = document_.selected();
    TextRange selection;
    if (selected && selected->place && selected->place->file == source.name()) {
        selection = selected->place->range;
    }
    const std::vector<sle::Diagnostic>& diagnostics = host_.diagnostics();

    // Visible lines only.
    ImDrawList& draw_list = *ImGui::GetWindowDrawList();
    std::optional<std::size_t> clicked;
    ImGuiListClipper clipper;
    clipper.Begin(source.line_count(), line_height);
    while (clipper.Step()) {
        for (int number = clipper.DisplayStart + 1; number <= clipper.DisplayEnd; ++number) {
            const TextRange line = source.line(number);
            const std::string_view text = source.line_text(number);
            const ImVec2 corner = ImGui::GetCursorScreenPos();
            const float text_left = corner.x + margin;

            // Selected part of the line.
            const std::size_t begin = std::clamp(selection.begin, line.begin, line.end);
            const std::size_t end = std::clamp(selection.end, line.begin, line.end);
            if (begin < end) {
                const float left = text_left + text_width(text.substr(0, begin - line.begin));
                const float right = text_left + text_width(text.substr(0, end - line.begin));
                draw_list.AddRectFilled({left, corner.y}, {right, corner.y + line_height}, kSelectedTextColor);
            }

            // Number, in the color of the diagnostic of the line, and text.
            const auto diagnostic = std::ranges::find_if(
                diagnostics, [&](const sle::Diagnostic& candidate) { return candidate.file == source.name() && candidate.line == number; });
            if (diagnostic == diagnostics.end()) {
                ImGui::TextDisabled("%d", number);
            }
            else {
                const bool is_error = diagnostic->severity == sle::Diagnostic::Severity::Error;
                ImGui::TextColored(is_error ? kErrorColor : kWarningColor, "%d", number);
                ImGui::SetItemTooltip("%s", diagnostic->message.c_str());
            }
            ImGui::SameLine(margin + ImGui::GetStyle().WindowPadding.x);
            text_of(text);

            // Character under the pointer.
            const ImVec2 pointer = ImGui::GetMousePos();
            const bool on_line = pointer.y >= corner.y && pointer.y < corner.y + line_height;
            if (on_line && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                std::size_t index = 0;
                while (index < text.size() && text_left + text_width(text.substr(0, sle::utf8_next(text, index))) < pointer.x) {
                    index = sle::utf8_next(text, index);
                }
                clicked = line.begin + index;
            }
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopFont();

    // Node written there: shown in the tree, the source stays in place.
    if (clicked) {
        const std::string preferred = selected ? selected->box.path : std::string();
        if (const auto index = document_.nodes().at_offset(source.name(), *clicked, preferred)) {
            selection_ = Selection{
                .path = document_.nodes().all()[*index].box.path,
                .in_source = false,
            };
        }
    }
}

// --------------------------------------------------------------------------
void Editor::draw_diagnostics()
{
    const std::string& data_error = document_.data_error();
    const std::vector<sle::Diagnostic>& diagnostics = host_.diagnostics();
    if (diagnostics.empty() && data_error.empty()) {
        ImGui::TextDisabled("No diagnostic");
        return;
    }

    if (!data_error.empty()) {
        ImGui::TextColored(kErrorColor, "data: %s", data_error.c_str());
    }

    // A click shows the line in the source.
    for (std::size_t index = 0; index < diagnostics.size(); ++index) {
        const sle::Diagnostic& diagnostic = diagnostics[index];
        const bool is_error = diagnostic.severity == sle::Diagnostic::Severity::Error;
        ImGui::PushID(static_cast<int>(index));
        ImGui::PushStyleColor(ImGuiCol_Text, is_error ? kErrorColor : kWarningColor);
        if (ImGui::Selectable(diagnostic.to_string().c_str()) && diagnostic.line > 0) {
            target_ = SourceLine{
                .file = diagnostic.file,
                .line = diagnostic.line,
            };
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
}

// --------------------------------------------------------------------------
// Asked when the window is closed, or another layout opened, with files to save.
// --------------------------------------------------------------------------
void Editor::draw_save_question()
{
    constexpr const char* kTitle = "Files not saved";
    if (open_question_) {
        ImGui::OpenPopup(kTitle);
        open_question_ = false;
    }
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    text_of("Some files are not saved.");
    if (ImGui::Button("Save")) {
        save(question_);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Do not save")) {
        file_action_ = {
            .request = question_,
        };
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

}   // namespace editor
