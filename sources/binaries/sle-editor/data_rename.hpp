#pragma once

#include "data_edit.hpp"
#include "source_edit.hpp"
#include "structure_edit.hpp"

#include <map>
#include <span>
#include <string>
#include <vector>

namespace editor {

// --------------------------------------------------------------------------
// Another key for a member of the data document, there and in the layouts that read it. `error`: why it cannot be done,
// without any edit then.
// --------------------------------------------------------------------------
struct DataRename
{
    std::vector<TextEdit> data;
    std::map<std::string, std::vector<TextEdit>> layouts;   // by name of source
    std::string error;
};

// --------------------------------------------------------------------------
// `root`: values of the document; `member`: one of an object. If the layouts read it in the items of an array, it is
// renamed in all of them. Refused if a name would then read another value.
// --------------------------------------------------------------------------
DataRename rename_data(std::span<const ParsedSource> sources, const DataValue& root, const DataValue& member, const std::string& key);

// --------------------------------------------------------------------------
// Correct name of a variable (`$name`), or of a field (`.name`), in a layout.
// --------------------------------------------------------------------------
bool is_layout_name(const std::string& name, bool is_variable);

}   // namespace editor
