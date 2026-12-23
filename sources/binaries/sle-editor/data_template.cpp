#include "data_template.hpp"

#include "data_usage.hpp"

namespace editor {

// --------------------------------------------------------------------------
Hint::Json example_of(const DataSlot& slot)
{
    if (slot.is_object) {
        Hint::Json object = Hint::Json::object();
        for (const auto& field : slot.fields) {
            if (field->is_required) {
                object[field->name] = example_of(*field);
            }
        }
        return object;
    }
    if (slot.is_array) {
        Hint::Json array = Hint::Json::array();
        if (slot.element && !slot.element->is_recursive) {
            array.push_back(example_of(*slot.element));
        }
        return array;
    }
    if (slot.is_recursive) {
        return nullptr;
    }

    return slot.hint.strength == Hint::Strength::None ? Hint::Json(slot.name) : slot.hint.value;
}

// --------------------------------------------------------------------------
std::string data_template(const std::span<const std::reference_wrapper<const sle::ast::Document>> documents)
{
    constexpr int kIndentation = 2;

    return example_of(*data_usage(documents).root).dump(kIndentation) + "\n";
}

}   // namespace editor
