#pragma once

#include "document.hpp"
#include "property_edit.hpp"

#include <imgui.h>

#include <optional>
#include <string>
#include <utility>

namespace editor {

// --------------------------------------------------------------------------
// Styles and properties of the selected node of a Document, or properties of one of its styles or states, drawn with Dear ImGui in the
// current window: each value is edited as it is written in the file, with a help for the numbers (drag), the colors (picker) and the
// keywords (list).
// --------------------------------------------------------------------------
class PropertyPanel
{
  public:
    void draw(Document& document);

    // Writes the value being typed, if any: to be called before the selection changes, or the files are saved.
    void commit(Document& document);

    // State in which the selected node is edited, for its drawing.
    [[nodiscard]] sle::NodeState state() const { return block_.state; }

    // What the user asked since the last call: a new style, the source of a style (empty if none).
    [[nodiscard]] bool take_new_style() { return std::exchange(new_style_, false); }
    [[nodiscard]] std::string take_shown_style() { return std::exchange(shown_style_, {}); }

  private:
    // Value typed or rejected, not in the text of the file.
    struct Entry
    {
        std::string name;
        std::string value;
        std::string error;   // empty while it is typed
    };

    void show_block(const EditedBlock& block);
    void draw_styles(Document& document);
    void draw_block(const Document& document);
    void draw_row(const NodeProperty& property);
    void draw_drag(const NodeProperty& property, const std::string& value);
    void draw_color(const NodeProperty& property, const std::string& value);
    void draw_keywords(const NodeProperty& property);
    void write(Document& document, const Entry& entry);

    ImGuiTextFilter filter_;
    std::string node_;   // path of the node of the entries
    EditedBlock block_;
    bool new_style_ = false;
    std::string shown_style_;
    std::optional<Entry> typed_;      // in the active field
    std::optional<Entry> rejected_;   // still shown, to be corrected
    std::optional<Entry> request_;    // to write once the rows are drawn
    std::string dragged_;             // property whose number is dragged
    double drag_number_ = 0;          // not rounded: a slow drag adds up
};

}   // namespace editor
