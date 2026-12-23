#pragma once

#include "data_edit.hpp"
#include "document.hpp"

#include <cstddef>
#include <optional>
#include <string>

namespace editor {

// --------------------------------------------------------------------------
// Values of the data document, drawn with Dear ImGui in the current window as a tree: each one is edited in the text of
// its file, the items of the arrays are added and removed.
// --------------------------------------------------------------------------
class DataPanel
{
  public:
    void draw(Document& document);

    // Writes the text being typed, if any: to be called before the files are saved.
    void commit(Document& document);

  private:
    // New text of the document.
    struct Entry
    {
        std::string text;
        std::string label;
    };

    // New key of a member.
    struct Renaming
    {
        DataValue member;
        std::string key;
    };

    // Child `index` of a container.
    void draw_value(const std::string& text, const DataValue& container, std::size_t index);
    void draw_container(const std::string& text, const DataValue& container, std::size_t index);
    void draw_menu(const std::string& text, const DataValue& container, std::size_t index);
    void draw_field(const std::string& text, const DataValue& value);
    void draw_number(const std::string& text, const DataValue& value);
    void draw_kinds(const std::string& text, const DataValue& value);
    void draw_moves(const std::string& text, const DataValue& array, std::size_t index);
    bool draw_key(const DataValue& container, const char* action);
    void draw_add(const std::string& text, const DataValue& container);
    void write(Document& document, const Entry& entry);
    void replace(const std::string& text, const DataValue& value, const std::string& written);

    std::optional<Entry> typed_;         // in the active field
    std::optional<Entry> request_;       // to write once the values are drawn
    std::optional<Renaming> renaming_;   // likewise
    std::string typed_path_;             // of the value of the active field
    std::string typed_text_;
    std::string error_;
    std::string new_key_;   // typed for a new member, or for one renamed
};

}   // namespace editor
