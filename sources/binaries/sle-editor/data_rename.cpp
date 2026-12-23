#include "data_rename.hpp"

#include "data_usage.hpp"

#include <sle/internal/parser.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <functional>
#include <optional>
#include <set>
#include <utility>

namespace editor {

namespace {

// --------------------------------------------------------------------------
// Object of the document, and what the layouts read in it. An object may have several ones.
// --------------------------------------------------------------------------
struct ReadObject
{
    const DataValue* value = nullptr;
    const DataSlot* slot = nullptr;
};

using Slots = std::set<const DataSlot*>;

// --------------------------------------------------------------------------
const DataValue* child_named(const DataValue& object, const std::string& key)
{
    const auto found = std::ranges::find(object.children, key, &DataValue::name);

    return found != object.children.end() ? &*found : nullptr;
}

// --------------------------------------------------------------------------
// Objects that the layouts read, from `value`. `is_same`: `slot` is one of DataSlot::same_as, not to be followed twice.
// --------------------------------------------------------------------------
void find_objects(const DataValue& value, const DataSlot& slot, const bool is_same, std::vector<ReadObject>& objects)
{
    if (value.kind == DataValue::Kind::Object) {
        objects.push_back({
            .value = &value,
            .slot = &slot,
        });
        for (const DataValue& child : value.children) {
            if (const DataSlot* field = slot.find(child.name)) {
                find_objects(child, *field, false, objects);
            }
        }
    }
    else if (value.kind == DataValue::Kind::Array && slot.element) {
        for (const DataValue& child : value.children) {
            find_objects(child, *slot.element, false, objects);
        }
    }
    if (!is_same) {
        for (const DataSlot* same : slot.same_as) {
            find_objects(value, *same, true, objects);
        }
    }
}

// --------------------------------------------------------------------------
// Object that contains a member, known by the place of its key.
// --------------------------------------------------------------------------
const DataValue* owner_of(const DataValue& value, const DataValue& member)
{
    for (const DataValue& child : value.children) {
        if (value.kind == DataValue::Kind::Object && child.key == member.key) {
            return &value;
        }
        if (const DataValue* owner = owner_of(child, member)) {
            return owner;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
// Objects where the key is renamed, and what reads it: an object read in two ways brings the others that are read in the
// same ones.
// --------------------------------------------------------------------------
struct RenamedKeys
{
    std::set<const DataValue*> objects;
    Slots parents;   // slots of these objects
    Slots slots;     // of the key in them
};

// --------------------------------------------------------------------------
RenamedKeys renamed_keys(const DataValue& root, const DataSlot& root_slot, const DataValue& owner, const std::string& name)
{
    std::vector<ReadObject> read;
    find_objects(root, root_slot, false, read);

    RenamedKeys renamed;
    renamed.objects.insert(&owner);
    bool changed = true;
    while (changed) {
        changed = false;
        for (const ReadObject& object : read) {
            const DataSlot* slot = object.slot->find(name);
            if (!slot || !child_named(*object.value, name)) {
                continue;
            }
            if (renamed.objects.contains(object.value) || renamed.slots.contains(slot)) {
                const bool new_object = renamed.objects.insert(object.value).second;
                const bool new_slot = renamed.slots.insert(slot).second;
                renamed.parents.insert(object.slot);
                changed = changed || new_object || new_slot;
            }
        }
    }

    return renamed;
}

// --------------------------------------------------------------------------
// Bytes of the name of a reading: after its `$`, its `.` or its `["`.
// --------------------------------------------------------------------------
std::optional<TextRange> name_range(const SourceText& source, const DataReading& reading)
{
    const std::string& text = source.text();
    const std::size_t begin = text.find_first_not_of("$.[\"\\ \t\r\n", source.offset(reading.pos.line, reading.pos.column));
    if (begin == std::string::npos || text.compare(begin, reading.name.size(), reading.name) != 0) {
        return std::nullopt;
    }

    return TextRange{
        .begin = begin,
        .end = begin + reading.name.size(),
    };
}

// --------------------------------------------------------------------------
std::string text_of(const DataReading& reading)
{
    return fmt::format("{}:{}: {}{}", reading.pos.file, reading.pos.line, reading.is_variable ? "$" : ".", reading.name);
}

// --------------------------------------------------------------------------
// Paths read at a place, once the slots `renamed` have the name `key`.
// --------------------------------------------------------------------------
std::set<std::string> renamed_paths(const DataReading& reading, const Slots& renamed, const std::string& key)
{
    // The deepest ones first: the paths of the others stay correct.
    std::vector<const DataSlot*> slots(renamed.begin(), renamed.end());
    std::ranges::sort(slots, std::ranges::greater{}, [](const DataSlot* slot) { return slot->path.size(); });

    std::set<std::string> paths;
    for (const DataSlot* read : reading.slots) {
        std::string path = read->path;
        for (const DataSlot* slot : slots) {
            const std::size_t end = slot->path.size();
            const bool is_inside = path.starts_with(slot->path) && (path.size() == end || path[end] == '.' || path[end] == '[');
            if (is_inside) {
                path.replace(end - slot->name.size(), slot->name.size(), key);
            }
        }
        paths.insert(path);
    }

    return paths;
}

// --------------------------------------------------------------------------
// The edited layouts read the same values as before under their new name: no declaration hides them.
// --------------------------------------------------------------------------
bool reads_the_same(const std::span<const ParsedSource> sources, const DataRename& rename, const DataUsage& before, const Slots& renamed,
                    const std::string& key)
{
    std::vector<sle::ast::Document> trees;
    for (const ParsedSource& source : sources) {
        const auto edits = rename.layouts.find(source.text->name());
        const std::string text = edits != rename.layouts.end() ? edited(source.text->text(), edits->second) : source.text->text();
        std::vector<sle::Diagnostic> ignored;
        sle::parse_document(text, source.text->name(), trees.emplace_back(), ignored);
    }
    const std::vector<std::reference_wrapper<const sle::ast::Document>> documents(trees.begin(), trees.end());
    const DataUsage after = data_usage(documents);

    return std::ranges::equal(before.readings, after.readings, [&](const DataReading& old_reading, const DataReading& new_reading) {
        return old_reading.is_declared == new_reading.is_declared &&
               renamed_paths(old_reading, renamed, key) == renamed_paths(new_reading, {}, key);
    });
}

// --------------------------------------------------------------------------
DataRename refused(std::string error)
{
    return {
        .data = {},
        .layouts = {},
        .error = std::move(error),
    };
}

}   // namespace

// --------------------------------------------------------------------------
bool is_layout_name(const std::string& name, const bool is_variable)
{
    constexpr std::string_view kLower = "abcdefghijklmnopqrstuvwxyz";
    constexpr std::string_view kUpper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    constexpr std::string_view kDigits = "0123456789";
    const auto is_one_of = [](const char character, const std::string_view characters) {
        return characters.find(character) != std::string_view::npos;
    };

    const bool is_start =
        !name.empty() && (is_one_of(name.front(), kLower) || name.front() == '_' || (!is_variable && is_one_of(name.front(), kUpper)));

    return is_start && std::ranges::all_of(name, [&](const char character) {
               return is_one_of(character, kLower) || is_one_of(character, kUpper) || is_one_of(character, kDigits) || character == '_' ||
                      (!is_variable && character == '-');
           });
}

// --------------------------------------------------------------------------
DataRename rename_data(const std::span<const ParsedSource> sources, const DataValue& root, const DataValue& member, const std::string& key)
{
    const DataValue* owner = owner_of(root, member);
    if (!owner) {
        return refused("the value is no longer there");
    }

    // Objects and layouts that have the key.
    std::vector<std::reference_wrapper<const sle::ast::Document>> documents;
    for (const ParsedSource& source : sources) {
        documents.push_back(std::cref(*source.tree));
    }
    const DataUsage usage = data_usage(documents);
    const RenamedKeys renamed = renamed_keys(root, *usage.root, *owner, member.name);

    // Same key in all these objects.
    DataRename rename;
    for (const DataValue* object : renamed.objects) {
        if (child_named(*object, key)) {
            return refused(fmt::format("{} already has a key {}", object->path.empty() ? "the document" : object->path, key));
        }
        rename.data.push_back({
            .range = child_named(*object, member.name)->key,
            .text = json_string(key),
        });
    }
    for (const DataSlot* parent : renamed.parents) {
        if (const DataSlot* other = parent->find(key)) {
            return refused(fmt::format("the layout already reads {}", other->path));
        }
    }

    // Same name where the layouts read it, and nothing else there.
    for (const DataReading& reading : usage.readings) {
        const auto is_renamed = [&](const DataSlot* slot) { return renamed.slots.contains(slot); };
        if (std::ranges::none_of(reading.slots, is_renamed)) {
            continue;
        }
        if (reading.is_declared) {
            return refused(fmt::format("{} is also declared by the layout", text_of(reading)));
        }
        if (const auto other = std::ranges::find_if_not(reading.slots, is_renamed); other != reading.slots.end()) {
            return refused(fmt::format("{} also reads {}", text_of(reading), (*other)->path));
        }
        if (!is_layout_name(key, reading.is_variable)) {
            return refused(fmt::format("{} is read by the layout: {} is not a correct name there", text_of(reading), key));
        }
        const auto source = std::ranges::find(sources, reading.pos.file, [](const ParsedSource& parsed) { return parsed.text->name(); });
        const auto range = source != sources.end() ? name_range(*source->text, reading) : std::nullopt;
        if (!range) {
            return refused(fmt::format("{} is not found in the text", text_of(reading)));
        }
        rename.layouts[reading.pos.file].push_back({
            .range = *range,
            .text = key,
        });
    }
    if (!reads_the_same(sources, rename, usage, renamed.slots, key)) {
        return refused(fmt::format("the layout already has another ${}", key));
    }

    return rename;
}

}   // namespace editor
