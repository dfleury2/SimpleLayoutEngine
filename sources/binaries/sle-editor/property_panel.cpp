#include "property_panel.hpp"

#include "text_field.hpp"

#include <sle/internal/parser.hpp>
#include <sle/internal/schema.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <vector>

namespace editor {

namespace {

// Parts of the width of the panel.
constexpr float kNamePart = 0.42f;
constexpr float kValuePart = 0.58f;

// Width of the label of a list, in characters.
constexpr float kLabelWidth = 3.0f;

// Change of a number for each pixel of a drag.
constexpr float kDragSpeed = 0.5f;

constexpr float kColorMaximum = 255.0f;
constexpr std::size_t kHexColorLength = 7;   // #rrggbb

const ImVec4 kErrorColor{0.95f, 0.35f, 0.35f, 1.0f};
const ImVec4 kErrorBackground{0.45f, 0.15f, 0.15f, 1.0f};

// --------------------------------------------------------------------------
// Color written `#rrggbb`, from 0 to 1; none for any other value.
// --------------------------------------------------------------------------
std::optional<std::array<float, 3>> hex_color(const std::string& value)
{
    if (value.size() != kHexColorLength || value.front() != '#') {
        return std::nullopt;
    }

    std::array<float, 3> color{};
    for (std::size_t channel = 0; channel < color.size(); ++channel) {
        const char* digits = value.data() + 1 + 2 * channel;
        int number = 0;
        const auto [end, error] = std::from_chars(digits, digits + 2, number, 16);
        if (error != std::errc{} || end != digits + 2) {
            return std::nullopt;
        }
        color[channel] = static_cast<float>(number) / kColorMaximum;
    }

    return color;
}

// --------------------------------------------------------------------------
std::string hex_text(const std::array<float, 3>& color)
{
    const auto byte = [](const float channel) { return std::lround(std::clamp(channel, 0.0f, 1.0f) * kColorMaximum); };

    return fmt::format("#{:02x}{:02x}{:02x}", byte(color[0]), byte(color[1]), byte(color[2]));
}

}   // namespace

// --------------------------------------------------------------------------
void PropertyPanel::draw(Document& document)
{
    // What was typed for another node does not concern this one.
    const LayoutNode* node = document.selected();
    const std::string path = node ? node->box.path : std::string();
    if (path != node_) {
        node_ = path;
        show_block({});
    }
    if (document.selected_properties().empty()) {
        return;
    }

    // Edited block, that of the node if its style was removed.
    draw_styles(document);
    draw_block(document);
    if (document.selected_properties(block_).empty()) {
        show_block({});
    }
    const std::vector<NodeProperty> properties = document.selected_properties(block_);

    // One row per property, those that are written first.
    filter_.Draw("##filter", -1);
    ImGui::SetItemTooltip("Filter on the names");
    if (!ImGui::BeginTable("properties", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
        return;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, kNamePart);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, kValuePart);
    ImGui::TableSetupColumn("remove", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, ImGui::GetFrameHeight());
    for (const NodeProperty& property : properties) {
        if (filter_.PassFilter(property.name.c_str())) {
            draw_row(property);
        }
    }
    ImGui::EndTable();

    // The edit reads the files again: after the rows, which show them.
    if (request_) {
        write(document, *request_);
        request_.reset();
    }
}

// --------------------------------------------------------------------------
void PropertyPanel::show_block(const EditedBlock& block)
{
    block_ = block;
    typed_.reset();
    rejected_.reset();
    dragged_.clear();
}

// --------------------------------------------------------------------------
// Styles of the node, chosen in the list of those of the files.
// --------------------------------------------------------------------------
void PropertyPanel::draw_styles(Document& document)
{
    const std::vector<std::string> used = document.selected_styles();
    std::string names;
    for (const std::string& name : used) {
        names += names.empty() ? name : " " + name;
    }

    // The edit reads the files again: after the list.
    std::string changed;
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * kLabelWidth);
    if (ImGui::BeginCombo("use", names.empty() ? "no style" : names.c_str())) {
        if (ImGui::MenuItem("New style...")) {
            new_style_ = true;
        }
        ImGui::Separator();
        const std::vector<std::string> styles = document.styles();
        for (const std::string& name : styles) {
            bool is_used = std::ranges::find(used, name) != used.end();
            if (ImGui::Checkbox(name.c_str(), &is_used)) {
                changed = name;
            }
        }
        if (styles.empty()) {
            ImGui::TextDisabled("No style in the files");
        }
        ImGui::EndCombo();
    }
    if (!changed.empty()) {
        const bool was_used = std::ranges::find(used, changed) != used.end();
        const std::string error = document.use_style(changed, !was_used);
        if (!error.empty()) {
            document.report(fmt::format("use {}: {}", changed, error));
        }
    }
}

// --------------------------------------------------------------------------
// Block whose properties are below: the node or one of its styles, with or without a state, which the drawing shows.
// --------------------------------------------------------------------------
void PropertyPanel::draw_block(const Document& document)
{
    const auto label = [](const std::string& style) { return style.empty() ? std::string("this node") : "style " + style; };
    std::vector<std::string> styles = document.selected_styles();
    if (document.has_type_style()) {
        styles.push_back(document.selected()->box.type);
    }
    styles.insert(styles.begin(), std::string());

    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * kLabelWidth);
    if (ImGui::BeginCombo("edit", label(block_.style).c_str())) {
        for (const std::string& style : styles) {
            if (ImGui::Selectable(label(style).c_str(), style == block_.style)) {
                show_block({.style = style});
                shown_style_ = style;
            }
        }
        ImGui::EndCombo();
    }
    if (!block_.style.empty()) {
        ImGui::SetItemTooltip("Every node that uses this style changes");
    }

    // A state already written has a star.
    const std::vector<Document::WritableState> states = document.selected_states(block_.style);
    if (states.empty()) {
        return;
    }
    const auto state_label = [](const sle::NodeState state) {
        return state == sle::NodeState::None ? std::string("no state") : ":" + sle::state_name(state);
    };
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * kLabelWidth);
    if (ImGui::BeginCombo("state", state_label(block_.state).c_str())) {
        if (ImGui::Selectable(state_label(sle::NodeState::None).c_str(), block_.state == sle::NodeState::None)) {
            show_block({.style = block_.style});
        }
        for (const auto& [state, written] : states) {
            const std::string name = state_label(state) + (written ? " *" : "");
            if (ImGui::Selectable(name.c_str(), block_.state == state)) {
                show_block({
                    .style = block_.style,
                    .state = state,
                });
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The drawing shows the node in this state, whose properties are below");
}

// --------------------------------------------------------------------------
void PropertyPanel::commit(Document& document)
{
    if (typed_) {
        write(document, *typed_);
        typed_.reset();
    }
}

// --------------------------------------------------------------------------
void PropertyPanel::write(Document& document, const Entry& entry)
{
    const Entry written = entry;
    const std::string error = document.set_property(written.name, written.value, block_);
    if (!error.empty()) {
        rejected_ = Entry{
            .name = written.name,
            .value = written.value,
            .error = error,
        };
    }
    else if (rejected_ && rejected_->name == written.name) {
        rejected_.reset();
    }
}

// --------------------------------------------------------------------------
void PropertyPanel::draw_row(const NodeProperty& property)
{
    ImGui::PushID(property.name.c_str());
    ImGui::TableNextRow();

    // Name, dimmed if it is not written.
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (property.written) {
        ImGui::TextUnformatted(property.name.c_str());
    }
    else {
        ImGui::TextDisabled("%s", property.name.c_str());
    }
    if (property.parameter) {
        ImGui::SetItemTooltip("Parameter of the component");
    }

    // Value: typed, otherwise rejected, otherwise written; on one line.
    const bool is_typed = typed_ && typed_->name == property.name;
    const bool is_rejected = rejected_ && rejected_->name == property.name;
    std::string value = property.value;
    if (is_typed) {
        value = typed_->value;
    }
    else if (is_rejected) {
        value = rejected_->value;
    }
    std::ranges::replace_if(value, [](const char character) { return character == '\n' || character == '\r'; }, ' ');

    // Help, then the field in the rest of the width.
    ImGui::TableNextColumn();
    if (sle::number_value(value)) {
        draw_drag(property, value);
    }
    if (property.kind == sle::PropKind::Color && (value.empty() || hex_color(value))) {
        draw_color(property, value);
    }
    const bool has_keywords = !property.keywords.empty();
    const float list_width = has_keywords ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x : 0.0f;
    ImGui::SetNextItemWidth(-std::max(list_width, 1.0f));
    if (is_rejected) {
        ImGui::PushStyleColor(ImGuiCol_FrameBg, kErrorBackground);
    }
    text_field("##value", property.fallback, value);
    if (is_rejected) {
        ImGui::PopStyleColor();
    }

    // Written when the field is left; Escape gives the previous value back.
    if (ImGui::IsItemActive()) {
        typed_ = Entry{
            .name = property.name,
            .value = value,
            .error = {},
        };
    }
    else if (ImGui::IsItemDeactivatedAfterEdit()) {
        request_ = Entry{
            .name = property.name,
            .value = value,
            .error = {},
        };
        typed_.reset();
    }
    else if (is_typed) {
        typed_.reset();
    }
    if (has_keywords) {
        draw_keywords(property);
    }
    if (is_rejected) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::TextWrapped("%s", rejected_->error.c_str());
        ImGui::PopStyleColor();
    }

    // Rejected value given up, otherwise removal.
    ImGui::TableNextColumn();
    if (is_rejected) {
        if (ImGui::Button("x")) {
            rejected_.reset();
        }
        ImGui::SetItemTooltip("Back to the value of the file");
    }
    else if (property.written) {
        if (ImGui::Button("x")) {
            request_ = Entry{
                .name = property.name,
                .value = {},
                .error = {},
            };
        }
        ImGui::SetItemTooltip("Remove from the file");
    }
    ImGui::PopID();
}

// --------------------------------------------------------------------------
void PropertyPanel::draw_drag(const NodeProperty& property, const std::string& value)
{
    const bool dragged = dragged_ == property.name;
    double number = dragged ? drag_number_ : sle::number_value(value)->number();

    // Not below zero where it has no meaning; it can still be typed.
    constexpr double kZero = 0;
    const double* minimum = allows_negative(property) ? nullptr : &kZero;
    ImGui::SetNextItemWidth(ImGui::GetFrameHeight());
    const bool changed =
        ImGui::DragScalar("##drag", ImGuiDataType_Double, &number, kDragSpeed, minimum, nullptr, "<>", ImGuiSliderFlags_NoInput);
    if (ImGui::IsItemActive()) {
        dragged_ = property.name;
        drag_number_ = number;
    }
    else if (dragged) {
        dragged_.clear();
    }
    if (changed) {
        request_ = Entry{
            .name = property.name,
            .value = with_number(value, number),
            .error = {},
        };
    }
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
}

// --------------------------------------------------------------------------
void PropertyPanel::draw_color(const NodeProperty& property, const std::string& value)
{
    std::array<float, 3> color = hex_color(value).value_or(std::array<float, 3>{1.0f, 1.0f, 1.0f});
    if (ImGui::ColorEdit3("##color", color.data(), ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
        request_ = Entry{
            .name = property.name,
            .value = hex_text(color),
            .error = {},
        };
    }
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
}

// --------------------------------------------------------------------------
void PropertyPanel::draw_keywords(const NodeProperty& property)
{
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    if (!ImGui::BeginCombo("##keywords", "", ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft)) {
        return;
    }
    for (const std::string& keyword : property.keywords) {
        if (ImGui::Selectable(keyword.c_str(), keyword == property.value)) {
            request_ = Entry{
                .name = property.name,
                .value = keyword,
                .error = {},
            };
        }
    }
    ImGui::EndCombo();
}

}   // namespace editor
