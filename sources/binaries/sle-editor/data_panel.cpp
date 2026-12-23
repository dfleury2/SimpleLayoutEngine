#include "data_panel.hpp"

#include "text_field.hpp"

#include <fmt/format.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <utility>

namespace editor {

namespace {

// Column of the values, in characters.
constexpr float kValueColumn = 14.0f;

// Change of a number for each pixel of a drag.
constexpr float kDragSpeed = 0.5f;

const ImVec4 kErrorColor{0.95f, 0.35f, 0.35f, 1.0f};

// Kinds of the values, by their name in the menu.
constexpr std::array<std::pair<DataValue::Kind, const char*>, 6> kKinds{{
    {DataValue::Kind::String, "Text"},
    {DataValue::Kind::Number, "Number"},
    {DataValue::Kind::Bool, "Boolean"},
    {DataValue::Kind::Array, "Array"},
    {DataValue::Kind::Object, "Object"},
    {DataValue::Kind::Null, "Null"},
}};

}   // namespace

// --------------------------------------------------------------------------
void DataPanel::draw(Document& document)
{
    const std::string text = document.data_text();
    const auto root = parse_data(text);
    if (!root) {
        ImGui::TextDisabled("The data document is not correct");
        return;
    }
    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::TextWrapped("%s", error_.c_str());
        ImGui::PopStyleColor();
    }

    // Members of the root, then a new one.
    for (std::size_t index = 0; index < root->children.size(); ++index) {
        draw_value(text, *root, index);
    }
    draw_add(text, *root);

    // The edit reads the files again: after the values, which come from them.
    if (request_) {
        write(document, *request_);
        request_.reset();
    }
    if (renaming_) {
        const std::string error = document.rename_data(renaming_->member, renaming_->key);
        error_ = error.empty() ? std::string() : fmt::format("rename {}: {}", renaming_->member.path, error);
        renaming_.reset();
    }
}

// --------------------------------------------------------------------------
void DataPanel::commit(Document& document)
{
    if (typed_) {
        write(document, *typed_);
        typed_.reset();
        typed_path_.clear();
    }
}

// --------------------------------------------------------------------------
void DataPanel::write(Document& document, const Entry& entry)
{
    const std::string error = document.set_data(entry.text, entry.label);
    error_ = error.empty() ? std::string() : fmt::format("{}: {}", entry.label, error);
}

// --------------------------------------------------------------------------
void DataPanel::replace(const std::string& text, const DataValue& value, const std::string& written)
{
    request_ = Entry{
        .text = edited(text,
                       {
                           .range = value.range,
                           .text = written,
                       }),
        .label = "data " + value.path,
    };
}

// --------------------------------------------------------------------------
// Name, then value.
// --------------------------------------------------------------------------
void DataPanel::draw_value(const std::string& text, const DataValue& container, const std::size_t index)
{
    const DataValue& value = container.children[index];
    ImGui::PushID(value.path.c_str());
    if (value.is_container()) {
        draw_container(text, container, index);
        ImGui::PopID();
        return;
    }

    constexpr ImGuiTreeNodeFlags kLeaf = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_FramePadding;
    ImGui::TreeNodeEx("name", kLeaf, "%s", value.name.c_str());
    draw_menu(text, container, index);
    ImGui::SameLine(ImGui::GetFontSize() * kValueColumn);
    ImGui::SetNextItemWidth(-1);
    switch (value.kind) {
        case DataValue::Kind::Bool: {
            bool checked = text[value.range.begin] == 't';
            if (ImGui::Checkbox("##value", &checked)) {
                replace(text, value, checked ? "true" : "false");
            }
            break;
        }
        case DataValue::Kind::Number:
            draw_number(text, value);
            break;
        default:
            draw_field(text, value);
            break;
    }
    ImGui::PopID();
}

// --------------------------------------------------------------------------
void DataPanel::draw_container(const std::string& text, const DataValue& container, const std::size_t index)
{
    const DataValue& value = container.children[index];
    const bool is_array = value.kind == DataValue::Kind::Array;
    const std::string count = fmt::format(fmt::runtime(is_array ? "[{}]" : "{{{}}}"), value.children.size());
    const bool open = ImGui::TreeNodeEx("name", ImGuiTreeNodeFlags_FramePadding, "%s  %s", value.name.c_str(), count.c_str());
    draw_menu(text, container, index);
    if (!open) {
        return;
    }

    for (std::size_t child = 0; child < value.children.size(); ++child) {
        draw_value(text, value, child);
    }
    draw_add(text, value);
    ImGui::TreePop();
}

// --------------------------------------------------------------------------
// Menu of the right click on the name of a value, drawn just before.
// --------------------------------------------------------------------------
void DataPanel::draw_menu(const std::string& text, const DataValue& container, const std::size_t index)
{
    const DataValue& value = container.children[index];
    const bool is_item = container.kind == DataValue::Kind::Array;
    bool renamed = false;
    if (ImGui::BeginPopupContextItem("menu")) {
        draw_kinds(text, value);
        if (is_item) {
            draw_moves(text, container, index);
        }
        if (is_item && ImGui::MenuItem("Duplicate at the end")) {
            request_ = Entry{
                .text = with_member(text, container, {}, text.substr(value.range.begin, value.range.end - value.range.begin)),
                .label = "duplicate " + value.path,
            };
        }
        renamed = !is_item && ImGui::MenuItem("Rename...");
        if (ImGui::MenuItem("Remove")) {
            request_ = Entry{
                .text = without_member(text, container, index),
                .label = "remove " + value.path,
            };
        }
        ImGui::EndPopup();
    }

    // New key, once the menu is closed.
    if (renamed) {
        new_key_ = value.name;
        ImGui::OpenPopup("rename");
    }
    if (ImGui::BeginPopup("rename")) {
        if (draw_key(container, "Rename")) {
            renaming_ = Renaming{
                .member = value,
                .key = new_key_,
            };
        }
        ImGui::EndPopup();
    }
}

// --------------------------------------------------------------------------
// Items of the menu that exchange an item of an array with the one before it, or after it.
// --------------------------------------------------------------------------
void DataPanel::draw_moves(const std::string& text, const DataValue& array, const std::size_t index)
{
    const std::string label = "move " + array.children[index].path;
    if (ImGui::MenuItem("Move up", nullptr, false, index > 0)) {
        request_ = Entry{
            .text = with_next_swapped(text, array, index - 1),
            .label = label,
        };
    }
    if (ImGui::MenuItem("Move down", nullptr, false, index + 1 < array.children.size())) {
        request_ = Entry{
            .text = with_next_swapped(text, array, index),
            .label = label,
        };
    }
}

// --------------------------------------------------------------------------
// Key typed in a popup, which is closed when it is accepted: true then. A key already used in `container` is not.
// --------------------------------------------------------------------------
bool DataPanel::draw_key(const DataValue& container, const char* action)
{
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    text_field("key", {}, new_key_);
    const bool used = std::ranges::find(container.children, new_key_, &DataValue::name) != container.children.end();
    const bool is_correct = !new_key_.empty() && !used;

    // Refused: the typing goes on.
    const bool entered = ImGui::IsKeyPressed(ImGuiKey_Enter);
    if (entered && !is_correct) {
        ImGui::SetKeyboardFocusHere(-1);
    }

    ImGui::BeginDisabled(!is_correct);
    const bool pressed = ImGui::Button(action);
    ImGui::EndDisabled();
    const bool accepted = pressed || (is_correct && entered);
    if (accepted) {
        ImGui::CloseCurrentPopup();
    }

    return accepted;
}

// --------------------------------------------------------------------------
// Content of a string, or JSON text of a null: it can become any value.
// --------------------------------------------------------------------------
void DataPanel::draw_field(const std::string& text, const DataValue& value)
{
    const bool is_string = value.kind == DataValue::Kind::String;
    const std::string json = text.substr(value.range.begin, value.range.end - value.range.begin);
    std::string content = is_string ? json_content(json) : json;
    const bool is_typed = typed_path_ == value.path;
    if (is_typed) {
        content = typed_text_;
    }
    text_field("##value", {}, content);
    if (!is_string) {
        ImGui::SetItemTooltip("JSON value: a string between quotes, a number, [], {}...");
    }

    // Written when the field is left; Escape gives the previous value back.
    if (ImGui::IsItemActive()) {
        typed_path_ = value.path;
        typed_text_ = content;
        typed_ = Entry{
            .text = edited(text,
                           {
                               .range = value.range,
                               .text = is_string ? json_string(content) : content,
                           }),
            .label = "data " + value.path,
        };
    }
    else if (is_typed) {
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            replace(text, value, is_string ? json_string(content) : content);
        }
        typed_.reset();
        typed_path_.clear();
    }
}

// --------------------------------------------------------------------------
// Dragged, or typed after a Ctrl+click or a double click. An integer stays one.
// --------------------------------------------------------------------------
void DataPanel::draw_number(const std::string& text, const DataValue& value)
{
    const std::string json = text.substr(value.range.begin, value.range.end - value.range.begin);
    double number = 0;
    std::from_chars(json.data(), json.data() + json.size(), number);
    const bool is_integer = json.find_first_of(".eE") == std::string::npos;
    const float speed = is_integer ? kDragSpeed : static_cast<float>(std::max(std::abs(number), 1.0) / 100.0);
    if (!ImGui::DragScalar("##value", ImGuiDataType_Double, &number, speed, nullptr, nullptr, is_integer ? "%.0f" : "%.6g")) {
        return;
    }

    replace(text, value, is_integer ? fmt::format("{:.0f}", number) : fmt::format("{:.6g}", number));
}

// --------------------------------------------------------------------------
// Submenu of the kinds, that of the value checked: another one converts it.
// --------------------------------------------------------------------------
void DataPanel::draw_kinds(const std::string& text, const DataValue& value)
{
    if (!ImGui::BeginMenu("Type")) {
        return;
    }
    for (const auto& [kind, name] : kKinds) {
        const bool is_current = kind == value.kind;
        if (ImGui::MenuItem(name, nullptr, is_current) && !is_current) {
            replace(text, value, converted(text, value, kind));
        }
    }
    ImGui::EndMenu();
}

// --------------------------------------------------------------------------
// New member: like the last one in an array, with a key in an object.
// --------------------------------------------------------------------------
void DataPanel::draw_add(const std::string& text, const DataValue& container)
{
    ImGui::PushID("add");
    if (ImGui::SmallButton("+")) {
        ImGui::OpenPopup("new");
        new_key_.clear();
        if (container.kind == DataValue::Kind::Array) {
            const bool has_last = !container.children.empty();
            const TextRange last = has_last ? container.children.back().range : TextRange{};
            request_ = Entry{
                .text = with_member(text, container, {}, has_last ? text.substr(last.begin, last.end - last.begin) : "null"),
                .label = fmt::format("add to {}", container.path),
            };
        }
    }
    ImGui::SetItemTooltip("Add a value");

    // Its key; its value is written next.
    if (container.kind == DataValue::Kind::Object && ImGui::BeginPopup("new")) {
        if (draw_key(container, "Add")) {
            request_ = Entry{
                .text = with_member(text, container, new_key_, "null"),
                .label = "add " + new_key_,
            };
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

}   // namespace editor
