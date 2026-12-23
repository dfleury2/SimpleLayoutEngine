#pragma once

#include "source_edit.hpp"
#include "source_text.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Values of a JSON document read and written in its text: the rest of the text, its order and its formatting are kept.
namespace editor {

// --------------------------------------------------------------------------
// Value of a JSON text.
// --------------------------------------------------------------------------
struct DataValue
{
    enum class Kind { Object, Array, String, Number, Bool, Null };

    Kind kind = Kind::Null;
    std::string name;   // key in an object, index in an array
    std::string path;   // from the root: `songs[2].title`
    TextRange range;    // of the value
    TextRange member;   // with its key
    TextRange key;      // with its quotes, empty out of an object
    std::vector<DataValue> children;

    [[nodiscard]] bool is_container() const { return kind == Kind::Object || kind == Kind::Array; }
};

// --------------------------------------------------------------------------
// Root of a text, none if it is not correct.
// --------------------------------------------------------------------------
std::optional<DataValue> parse_data(const std::string& text);

// --------------------------------------------------------------------------
// The text is a single correct JSON value.
// --------------------------------------------------------------------------
bool is_data(const std::string& text);

// --------------------------------------------------------------------------
// JSON string and its content.
// --------------------------------------------------------------------------
std::string json_string(const std::string& content);
std::string json_content(const std::string& json);

// --------------------------------------------------------------------------
// Text with a new member after the others of a container, written like them. `key`: ignored in an array.
// --------------------------------------------------------------------------
std::string with_member(const std::string& text, const DataValue& container, const std::string& key, const std::string& value);

// --------------------------------------------------------------------------
// Text without the child `index` of a container.
// --------------------------------------------------------------------------
std::string without_member(const std::string& text, const DataValue& container, std::size_t index);

// --------------------------------------------------------------------------
// Text with the item `index` of an array and the next one exchanged; what separates them stays in place.
// --------------------------------------------------------------------------
std::string with_next_swapped(const std::string& text, const DataValue& array, std::size_t index);

// --------------------------------------------------------------------------
// JSON text of a value changed to another kind, with what it can keep: the number written in a string, a value as the
// only item of an array and back. Otherwise the empty value of that kind.
// --------------------------------------------------------------------------
std::string converted(const std::string& text, const DataValue& value, DataValue::Kind kind);

}   // namespace editor
