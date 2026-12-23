#pragma once

#include <sle/internal/ast.hpp>

#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

// What the layouts read in the data document: found in their syntax trees, whether or not there is a document.
namespace editor {

// --------------------------------------------------------------------------
// Example value that a use suggests: the strongest one is kept.
// --------------------------------------------------------------------------
struct Hint
{
    using Json = nlohmann::ordered_json;
    enum class Strength { None, Weak, Strong };

    Json value;
    Strength strength = Strength::None;
};

// --------------------------------------------------------------------------
// Value of the document, known by what the layouts read in it.
// --------------------------------------------------------------------------
struct DataSlot
{
    std::string name;
    std::string path;   // from the root: `songs[].title`
    std::vector<std::unique_ptr<DataSlot>> fields;
    std::unique_ptr<DataSlot> element;      // any one of an array
    std::vector<const DataSlot*> same_as;   // values that a component inside itself reads in the same way
    Hint hint;
    bool is_object = false;
    bool is_array = false;
    bool is_required = false;    // read elsewhere than on the left of a `??`
    bool is_recursive = false;   // given to a component inside itself: like a value that contains it

    // Field, or element, added if it is not there.
    DataSlot& field(const std::string& field_name);
    DataSlot& any_element();

    // Null if nothing reads it.
    [[nodiscard]] const DataSlot* find(const std::string& field_name) const;
};

// --------------------------------------------------------------------------
// Place where a name is written to read a value: `$name`, `.name` or `["name"]`.
// --------------------------------------------------------------------------
struct DataReading
{
    sle::ast::Pos pos;   // just before the name
    std::string name;
    std::vector<const DataSlot*> slots;   // values of the document with this name, none if it is not there
    bool is_variable = false;
    bool is_declared = false;   // variable that a declaration of the layouts may also give
};

// --------------------------------------------------------------------------
struct DataUsage
{
    std::unique_ptr<DataSlot> root = std::make_unique<DataSlot>();
    std::vector<DataReading> readings;   // in the order of the walk, the same for the same structure
};

// --------------------------------------------------------------------------
// Variables that the layouts read without declaring them, with the scopes of the strict check of the engine.
// --------------------------------------------------------------------------
DataUsage data_usage(std::span<const std::reference_wrapper<const sle::ast::Document>> documents);

}   // namespace editor
