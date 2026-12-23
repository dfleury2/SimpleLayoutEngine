#include "data_panel.hpp"

#include "text_field.hpp"

#include <fmt/format.h>
#include <imgui.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>

namespace editor {

namespace {

// Column of the values, in characters.
constexpr float kValueColumn = 14.0f;

// Change of a number for each pixel of a drag.
constexpr float kDragSpeed = 0.5f;

const ImVec4 kErrorColor{0.95f, 0.35f, 0.35f, 1.0f};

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
        draw_value(text, root->children[index], [&, index] {
            if (ImGui::MenuItem("Remove")) {
                request_ = Entry{
                    .text = without_member(text, *root, index),
                    .label = "remove " + root->children[index].path,
                };
            }
        });
    }
    draw_add(text, *root);

    // The edit reads the files again: after the values, which come from them.
    if (request_) {
        write(document, *request_);
        request_.reset();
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
// Name, then value. `draw_menu`: items of the menu of its right click.
// --------------------------------------------------------------------------
void DataPanel::draw_value(const std::string& text, const DataValue& value, const std::function<void()>& draw_menu)
{
    ImGui::PushID(value.path.c_str());
    if (value.is_container()) {
        draw_container(text, value, draw_menu);
        ImGui::PopID();
        return;
    }

    constexpr ImGuiTreeNodeFlags kLeaf = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_FramePadding;
    ImGui::TreeNodeEx("name", kLeaf, "%s", value.name.c_str());
    if (ImGui::BeginPopupContextItem("menu")) {
        draw_menu();
        ImGui::EndPopup();
    }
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
void DataPanel::draw_container(const std::string& text, const DataValue& value, const std::function<void()>& draw_menu)
{
    const bool is_array = value.kind == DataValue::Kind::Array;
    const std::string count = fmt::format(fmt::runtime(is_array ? "[{}]" : "{{{}}}"), value.children.size());
    const bool open = ImGui::TreeNodeEx("name", ImGuiTreeNodeFlags_FramePadding, "%s  %s", value.name.c_str(), count.c_str());
    if (ImGui::BeginPopupContextItem("menu")) {
        draw_menu();
        ImGui::EndPopup();
    }
    if (!open) {
        return;
    }

    for (std::size_t index = 0; index < value.children.size(); ++index) {
        const DataValue& child = value.children[index];
        draw_value(text, child, [&] {
            if (is_array && ImGui::MenuItem("Duplicate at the end")) {
                request_ = Entry{
                    .text = with_member(text, value, {}, text.substr(child.range.begin, child.range.end - child.range.begin)),
                    .label = "duplicate " + child.path,
                };
            }
            if (ImGui::MenuItem("Remove")) {
                request_ = Entry{
                    .text = without_member(text, value, index),
                    .label = "remove " + child.path,
                };
            }
        });
    }
    draw_add(text, value);
    ImGui::TreePop();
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
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        text_field("key", {}, new_key_);
        const bool used = std::ranges::find(container.children, new_key_, &DataValue::name) != container.children.end();
        ImGui::BeginDisabled(new_key_.empty() || used);
        if (ImGui::Button("Add") || (ImGui::IsKeyPressed(ImGuiKey_Enter) && !new_key_.empty() && !used)) {
            request_ = Entry{
                .text = with_member(text, container, new_key_, "null"),
                .label = "add " + new_key_,
            };
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

}   // namespace editor
