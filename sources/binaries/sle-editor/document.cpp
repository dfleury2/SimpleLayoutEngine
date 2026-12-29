#include "document.hpp"

#include "data_rename.hpp"
#include "data_template.hpp"

#include <sle/internal/path_text.hpp>

#include <sle/internal/parser.hpp>
#include <sle/internal/properties.hpp>
#include <sle/internal/schema.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <exception>
#include <fstream>
#include <functional>
#include <optional>
#include <span>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace editor {

namespace {

// --------------------------------------------------------------------------
std::optional<std::string> read_file(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();

    return text.str();
}

// --------------------------------------------------------------------------
bool write_file(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();

    return !out.fail();
}

// Layout of a new file.
constexpr const char* kNewLayout = "Column #main {\n}\n";

}   // namespace

// --------------------------------------------------------------------------
Document::Document(demo::Host& host, const demo::HostOptions& options)
    : host_(host), options_(options), main_(std::filesystem::weakly_canonical(options.input))
{
    if (!std::filesystem::exists(main_)) {
        host_.engine().set_unsaved_text(main_, kNewLayout);
    }
    load();
}

// --------------------------------------------------------------------------
void Document::load()
{
    // Layout and data; the data document may be missing or incorrect.
    bool loaded = false;
    data_error_.clear();
    try {
        loaded = host_.load();
    }
    catch (const std::exception& exception) {
        data_error_ = exception.what();
    }
    nodes_current_ = false;
    drawable_ = drawable_ || loaded;
    outdated_ = !loaded;

    // Texts read, and files to watch: those of the command line even if nothing was read.
    sources_.clear();
    places_.clear();
    parsed_.clear();
    std::vector<std::filesystem::path> watched{options_.input, demo::data_path(options_)};
    for (const auto& file : host_.engine().files()) {
        if (!file.path.empty()) {
            watched.push_back(file.path);
        }
        if (file.kind != sle::LoadedFile::Kind::Layout) {
            continue;
        }
        sources_.emplace_back(file.name, file.text);
        if (file.path.empty()) {
            continue;
        }
        places_[file.name] = file.path;
        const auto [known, added] = files_.try_emplace(file.path, File{.saved = file.text, .text = file.text});
        if (added) {
            known->second.on_disk = std::filesystem::exists(file.path);
        }
        if (!added && known->second.text != file.text) {
            take_disk_text(file.path, known->second, file.text);
        }
    }
    if (const auto text = files_.contains(data_file()) ? std::nullopt : read_file(data_file())) {
        files_[data_file()] = File{
            .saved = *text,
            .text = *text,
        };
    }
    watcher_.watch(watched);
}

// --------------------------------------------------------------------------
void Document::reload()
{
    if (read_disk()) {
        message_ = "File changed by another program: its edits here are replaced, undo brings them back";
    }
    load();
}

// --------------------------------------------------------------------------
bool Document::reload_if_changed()
{
    if (!watcher_.changed()) {
        return false;
    }
    reload();

    return true;
}

// --------------------------------------------------------------------------
bool Document::read_disk()
{
    bool replaced = false;
    for (auto& [path, file] : files_) {
        const auto text = read_file(path);
        if (text && (!file.on_disk || *text != file.saved)) {
            replaced = replaced || (file.to_write() && file.text != *text);
            file.on_disk = true;
            take_disk_text(path, file, *text);
        }
    }

    return replaced;
}

// --------------------------------------------------------------------------
// The change is in the history like an edit: each text can be found again.
// --------------------------------------------------------------------------
void Document::take_disk_text(const std::filesystem::path& path, File& file, const std::string& text)
{
    if (file.text != text) {
        history_.seal();
        history_.push({
            .files =
                {
                    {
                        .path = path,
                        .before = file.text,
                        .after = text,
                    },
                },
            .label = fmt::format("{} changed on disk", sle::to_utf8(path.filename())),
            .before = {.path = selected_},
            .after = {.path = selected_},
        });
        history_.seal();
    }
    file.saved = text;
    set_text(path, text);
}

// --------------------------------------------------------------------------
// Text of the next loading.
// --------------------------------------------------------------------------
void Document::set_text(const std::filesystem::path& path, const std::string& text)
{
    File& file = files_.at(path);
    file.text = text;
    const std::optional<std::string> unsaved = file.to_write() ? std::optional(text) : std::nullopt;
    if (path == data_file()) {
        host_.set_unsaved_data(unsaved);
    }
    else {
        host_.engine().set_unsaved_text(path, unsaved);
    }
}

// --------------------------------------------------------------------------
void Document::update_nodes()
{
    // The positions of an outdated drawing are not those of the texts.
    const std::span<const SourceText> sources = outdated_ ? std::span<const SourceText>() : std::span<const SourceText>(sources_);
    nodes_ = LayoutNodes(host_.boxes(), sources);
    nodes_current_ = true;

    // Node added or moved, known by its place until now.
    if (!pending_ || outdated_) {
        return;
    }
    const auto found = std::ranges::find_if(nodes_.all(), [this](const LayoutNode& node) {
        return node.place && node.place->file == pending_->file && node.place->range.begin == pending_->offset;
    });
    if (found != nodes_.all().end()) {
        selected_ = found->box.path;
    }
    pending_.reset();
}

// --------------------------------------------------------------------------
void Document::select(const std::string& path)
{
    selected_ = path;
    pending_.reset();
}

// --------------------------------------------------------------------------
void Document::select_target(const NodeTarget& target)
{
    if (target.file.empty()) {
        select(target.path);
    }
    else {
        pending_ = target;
    }
}

// --------------------------------------------------------------------------
const LayoutNode* Document::selected() const
{
    const auto index = nodes_.find(selected_);

    return index ? &nodes_.all()[*index] : nullptr;
}

// --------------------------------------------------------------------------
const SourceText* Document::source_of(const LayoutNode& node) const
{
    if (!node.place || outdated_) {
        return nullptr;
    }
    const auto source = std::ranges::find(sources_, node.place->file, &SourceText::name);

    return source != sources_.end() ? &*source : nullptr;
}

// --------------------------------------------------------------------------
const sle::ast::Document& Document::parsed(const SourceText& source) const
{
    const auto [entry, added] = parsed_.try_emplace(source.name());
    if (added) {
        std::vector<sle::Diagnostic> ignored;   // already given by the loading
        sle::parse_document(source.text(), source.name(), entry->second, ignored);
    }

    return entry->second;
}

// --------------------------------------------------------------------------
std::optional<Document::BlockPlace> Document::block_place(const EditedBlock& block) const
{
    const LayoutNode* selected_node = selected();
    const SourceText* source = selected_node ? source_of(*selected_node) : nullptr;
    if (!source || !node_at(parsed(*source), *source, selected_node->place->range.begin)) {
        return std::nullopt;
    }
    if (block.style.empty()) {
        return BlockPlace{
            .source = source,
            .target =
                {
                    .begin = selected_node->place->range.begin,
                    .state = block.state,
                },
        };
    }

    // Style, in whichever file.
    for (const SourceText& candidate : sources_) {
        for (const auto& statement : parsed(candidate).statements) {
            const auto* style = std::get_if<sle::ast::Style>(&statement);
            if (style && style->name == block.style) {
                return BlockPlace{
                    .source = &candidate,
                    .target =
                        {
                            .begin = candidate.offset(style->pos.line, style->pos.column),
                            .state = block.state,
                        },
                };
            }
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::vector<NodeProperty> Document::selected_properties(const EditedBlock& block) const
{
    const auto place = block_place(block);
    if (!place) {
        return {};
    }

    // Parameters of its component, in whichever file: they are only written by the node itself.
    std::vector<std::string> parameters;
    if (block == EditedBlock{}) {
        const auto* node = node_at(parsed(*place->source), *place->source, place->target.begin);
        for (const SourceText& candidate : sources_) {
            for (const auto& statement : parsed(candidate).statements) {
                const auto* component = std::get_if<sle::ast::Component>(&statement);
                if (component && component->name == node->type) {
                    parameters = component->params;
                }
            }
        }
    }

    // A state that is not written yet has none.
    const auto written = block_at(parsed(*place->source), *place->source, place->target);
    std::vector<NodeProperty> properties =
        block_properties(written.value_or(PropertyBlock{}), *place->source, selected()->box.type, parameters);
    if (block.state != sle::NodeState::None) {
        std::erase_if(properties, [](const NodeProperty& property) { return property.name == sle::Property::enabled; });
    }

    return properties;
}

// --------------------------------------------------------------------------
std::string Document::set_property(const std::string& name, const std::string& value, const EditedBlock& block)
{
    const std::vector<PropertyValue> values = {
        {
            .name = name,
            .value = value,
        },
    };
    const std::string owner = block.style.empty() ? path_segment(selected_) : "style " + block.style;
    const std::string state = block.state == sle::NodeState::None ? std::string() : ":" + sle::state_name(block.state);

    return set_properties(values, fmt::format("{}{}: {}", owner, state, name), block);
}

// --------------------------------------------------------------------------
std::string Document::set_properties(const std::vector<PropertyValue>& values, const std::string& label, const EditedBlock& block)
{
    const auto place = block_place(block);
    if (!place) {
        return "this node cannot be edited";
    }
    for (const PropertyValue& written : values) {
        if (std::string error = value_error(written.value); !error.empty()) {
            return error;
        }
    }

    return replace_text(*place->source, with_properties(*place->source, place->target, values), label, {.path = selected_});
}

// --------------------------------------------------------------------------
std::string Document::replace_text(const SourceText& source, const std::string& text, const std::string& label, const NodeTarget& after)
{
    if (!places_.contains(source.name())) {
        return fmt::format("{} is not a file: it cannot be edited", source.name());
    }
    if (text == source.text()) {
        return {};
    }

    std::vector<TextChange> files;
    files.push_back({
        .path = places_.at(source.name()),
        .before = source.text(),
        .after = text,
    });

    return apply(std::move(files), label, after);
}

// --------------------------------------------------------------------------
std::vector<Document::WritableState> Document::selected_states(const std::string& style) const
{
    const auto place = block_place({.style = style});
    if (!place || sle::has_no_states(selected()->box.type)) {
        return {};
    }

    std::vector<WritableState> states;
    using enum sle::NodeState;
    for (const sle::NodeState state : {Hover, Pressed, Focus, Checked, Disabled}) {
        if (sle::allows_state(selected()->box.type, state)) {
            const BlockTarget target{
                .begin = place->target.begin,
                .state = state,
            };
            states.push_back({
                .state = state,
                .written = block_at(parsed(*place->source), *place->source, target).has_value(),
            });
        }
    }

    return states;
}

// --------------------------------------------------------------------------
std::vector<std::string> Document::styles() const
{
    std::vector<std::string> names;
    for (const SourceText& source : sources_) {
        for (const auto& statement : parsed(source).statements) {
            const auto* style = std::get_if<sle::ast::Style>(&statement);
            if (style && !sle::is_builtin_type(style->name)) {
                names.push_back(style->name);
            }
        }
    }
    std::ranges::sort(names);

    return names;
}

// --------------------------------------------------------------------------
std::vector<std::string> Document::selected_styles() const
{
    const auto place = block_place({});
    const auto block = place ? block_at(parsed(*place->source), *place->source, place->target) : std::nullopt;

    return block ? used_styles(*block) : std::vector<std::string>();
}

// --------------------------------------------------------------------------
bool Document::has_type_style() const
{
    return selected() && block_place({.style = selected()->box.type}).has_value();
}

// --------------------------------------------------------------------------
std::string Document::use_style(const std::string& name, const bool used)
{
    const auto place = block_place({});
    if (!place) {
        return "this node cannot be edited";
    }

    return replace_text(*place->source, with_style(*place->source, place->target, name, used),
                        fmt::format("{} {}", used ? "use" : "do not use", name), {.path = selected_});
}

// --------------------------------------------------------------------------
std::vector<Document::StyleProperty> Document::style_properties() const
{
    const auto place = block_place({});
    const auto block = place ? block_at(parsed(*place->source), *place->source, place->target) : std::nullopt;
    if (!block) {
        return {};
    }

    // What a node shows, not how.
    constexpr std::array<std::string_view, 14> kContent = {
        "checked",  "enabled",  "icon", "image", "items",   "open",  "placeholder",
        "selected", "shortcut", "text", "title", "tooltip", "value", "visible",
    };
    const std::vector<std::string> locals = structure().locals(place->source->name(), place->target.begin);
    const auto reads_local = [&](const sle::ast::Expr& expression) {
        return std::ranges::any_of(variables_of(expression),
                                   [&](const std::string& name) { return std::ranges::find(locals, name) != locals.end(); });
    };
    const std::vector<NodeProperty> properties = selected_properties();
    std::vector<StyleProperty> result;
    for (const auto* property : block->properties) {
        const auto described = std::ranges::find(properties, property->name, &NodeProperty::name);
        if (described != properties.end() && !described->parameter && std::ranges::none_of(property->values, reads_local)) {
            result.push_back({
                .name = property->name,
                .chosen = std::ranges::find(kContent, property->name) == kContent.end(),
            });
        }
    }

    return result;
}

// --------------------------------------------------------------------------
bool Document::extract_style(const std::string& name, const std::vector<std::string>& properties)
{
    const LayoutNode* node = editable(selected_);
    if (!node) {
        return false;
    }

    const SourceText& source = *source_of(*node);
    const ExtractedStyle extracted = editor::extract_style(source, node->place->range.begin, name, properties);
    const std::string label = "new style " + name;
    const NodeTarget after{
        .path = selected_,
        .file = source.name(),
        .offset = extracted.node,
    };
    history_.seal();
    const std::string error = replace_text(source, extracted.text, label, after);
    history_.seal();
    if (!error.empty()) {
        message_ = fmt::format("{}: {}", label, error);
    }

    return error.empty();
}

// --------------------------------------------------------------------------
std::optional<SourceLine> Document::style_place(const std::string& name) const
{
    const auto place = block_place({.style = name});
    if (!place) {
        return std::nullopt;
    }

    return SourceLine{
        .file = place->source->name(),
        .line = place->source->line_of(place->target.begin),
    };
}

// --------------------------------------------------------------------------
std::optional<SourceLine> Document::component_place(const LayoutNode& node) const
{
    const auto* written = source_of(node) ? structure().node(node.place->file, node.place->range.begin) : nullptr;
    if (!written) {
        return std::nullopt;
    }
    for (const SourceText& source : sources_) {
        for (const auto& statement : parsed(source).statements) {
            const auto* component = std::get_if<sle::ast::Component>(&statement);
            if (component && component->name == written->type) {
                return SourceLine{
                    .file = source.name(),
                    .line = component->pos.line,
                };
            }
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
bool Document::can_name_style(const std::string& name) const
{
    const std::vector<std::string> names = styles();

    return is_style_name(name) && std::ranges::find(names, name) == names.end();
}

// --------------------------------------------------------------------------
bool Document::can_name_component(const std::string& name) const
{
    const std::vector<std::string> names = components();

    return is_component_name(name) && std::ranges::find(names, name) == names.end();
}

// --------------------------------------------------------------------------
std::string Document::apply(std::vector<TextChange> files, const std::string& label, NodeTarget after)
{
    message_.clear();
    for (const TextChange& file : files) {
        set_text(file.path, file.after);
    }
    load();

    // Rejected texts replaced by the previous ones, which were correct.
    if (outdated_) {
        std::string error = load_error();
        for (const TextChange& file : files) {
            set_text(file.path, file.before);
        }
        load();
        return error;
    }

    history_.push({
        .files = std::move(files),
        .label = label,
        .before = {.path = selected_},
        .after = after,
    });
    select_target(after);

    return {};
}

// --------------------------------------------------------------------------
// First error of the last loading.
// --------------------------------------------------------------------------
std::string Document::load_error() const
{
    if (!data_error_.empty()) {
        return data_error_;
    }
    const std::vector<sle::Diagnostic>& diagnostics = host_.diagnostics();
    const auto error = std::ranges::find(diagnostics, sle::Diagnostic::Severity::Error, &sle::Diagnostic::severity);

    return error != diagnostics.end() ? error->message : "rejected";
}

// --------------------------------------------------------------------------
Structure Document::structure() const
{
    std::vector<ParsedSource> parsed_sources;
    for (const SourceText& source : sources_) {
        parsed_sources.push_back({
            .text = &source,
            .tree = &parsed(source),
        });
    }

    return Structure(std::move(parsed_sources));
}

// --------------------------------------------------------------------------
const LayoutNode* Document::editable(const std::string& path)
{
    message_.clear();
    const auto index = nodes_.find(path);
    const LayoutNode* node = index ? &nodes_.all()[*index] : nullptr;
    if (!node || !nodes_current_ || !source_of(*node)) {
        message_ = "This node cannot be edited";
        return nullptr;
    }

    return node;
}

// --------------------------------------------------------------------------
bool Document::is_instance(const LayoutNode& node) const
{
    if (!source_of(node)) {
        return false;
    }
    const auto* written = structure().node(node.place->file, node.place->range.begin);
    const std::vector<std::string> names = components();

    return written && std::ranges::find(names, written->type) != names.end();
}

// --------------------------------------------------------------------------
std::vector<std::string> Document::components() const
{
    std::vector<std::string> names;
    for (const SourceText& source : sources_) {
        for (const auto& statement : parsed(source).statements) {
            if (const auto* component = std::get_if<sle::ast::Component>(&statement)) {
                names.push_back(component->name);
            }
        }
    }
    std::ranges::sort(names);

    return names;
}

// --------------------------------------------------------------------------
// The engine draws nothing of a child where it is not expected, sometimes without an error: refused here.
// --------------------------------------------------------------------------
bool Document::check_place(const LayoutNode& target, const Place place, const std::string& type)
{
    const LayoutNode* parent = &target;
    if (place != Place::Inside) {
        parent = target.parent ? &nodes_.all()[*target.parent] : nullptr;
    }
    if (!parent) {
        message_ = "A node cannot be placed beside a root";
        return false;
    }
    if (place == Place::Inside && is_instance(target)) {
        message_ = "The content of this node is written in its component";
        return false;
    }

    // Type of a component not known: only what holds for every type.
    const std::string& parent_type = parent->box.type;
    const bool allowed = type.empty() ? takes_children(parent_type) : allows_child(parent_type, type);
    if (!allowed) {
        message_ = fmt::format("A {} cannot contain {}", parent_type, type.empty() ? "a node" : type);
    }

    return allowed;
}

// --------------------------------------------------------------------------
std::optional<std::vector<TextChange>> Document::changes(const std::map<std::string, std::vector<TextEdit>>& edits)
{
    std::vector<TextChange> files;
    for (const auto& [name, file_edits] : edits) {
        const auto place = places_.find(name);
        if (place == places_.end()) {
            message_ = fmt::format("{} is not a file: it cannot be edited", name);
            return std::nullopt;
        }
        const std::string& before = files_.at(place->second).text;
        files.push_back({
            .path = place->second,
            .before = before,
            .after = edited(before, file_edits),
        });
    }

    return files;
}

// --------------------------------------------------------------------------
bool Document::apply_structure(const StructureEdit& edit, const std::string& label, const std::string& after)
{
    if (edit.edits.empty()) {
        return false;
    }

    // Edits by file.
    std::map<std::string, std::vector<TextEdit>> edits;
    for (const FileEdit& file_edit : edit.edits) {
        edits[file_edit.file].push_back(file_edit.edit);
    }
    auto files = changes(edits);
    if (!files) {
        return false;
    }
    if (std::ranges::all_of(*files, [](const TextChange& file) { return file.before == file.after; })) {
        return false;   // already there
    }

    // Undone alone, whatever was done before and after.
    const NodeTarget target{
        .path = after,
        .file = edit.file,
        .offset = edit.node,
    };
    history_.seal();
    const std::string error = apply(std::move(*files), label, target);
    history_.seal();
    if (!error.empty()) {
        message_ = fmt::format("{}: {}", label, error);
    }

    return error.empty();
}

// --------------------------------------------------------------------------
bool Document::add(const std::string& text, const std::string& target, const Place place)
{
    const LayoutNode* node = editable(target);
    if (!node) {
        return false;
    }

    // Type of each added node.
    if (!has_only_nodes(text)) {
        message_ = "This text is not a node";
        return false;
    }
    sle::ast::Document added;
    std::vector<sle::Diagnostic> ignored;
    sle::parse_document(text, "added", added, ignored);
    std::string label = "add";
    for (const auto& statement : added.statements) {
        const std::string& type = std::get<sle::ast::Node>(statement).type;
        if (!check_place(*node, place, sle::builtin_registry().contains(type) ? type : std::string())) {
            return false;
        }
        label += " " + type;
    }

    return apply_structure(structure().insert(text, node->place->file, node->place->range.begin, place), label, target);
}

// --------------------------------------------------------------------------
bool Document::remove(const std::string& path)
{
    const LayoutNode* node = editable(path);
    if (!node) {
        return false;
    }
    if (!node->parent) {
        message_ = "A root cannot be removed";
        return false;
    }
    const std::string parent = nodes_.all()[*node->parent].box.path;

    return apply_structure(structure().remove(node->place->file, node->place->range.begin), "remove " + path_segment(path), parent);
}

// --------------------------------------------------------------------------
bool Document::duplicate(const std::string& path)
{
    const LayoutNode* node = editable(path);
    if (!node || !check_place(*node, Place::After, node->box.type)) {
        return false;
    }
    const Structure files = structure();
    const std::string& file = node->place->file;
    const std::size_t begin = node->place->range.begin;

    return apply_structure(files.insert(files.copy(file, begin), file, begin, Place::After), "duplicate " + path_segment(path), path);
}

// --------------------------------------------------------------------------
bool Document::move(const std::string& path, const std::string& target, const Place place)
{
    // Neither on itself nor in itself.
    if (target == path || target.starts_with(path + "/")) {
        return false;
    }
    const LayoutNode* node = editable(path);
    const LayoutNode* target_node = node ? editable(target) : nullptr;
    if (!target_node || !check_place(*target_node, place, node->box.type)) {
        return false;
    }
    if (!node->parent) {
        message_ = "A root cannot be moved";
        return false;
    }
    const StructureEdit edit =
        structure().move(node->place->file, node->place->range.begin, target_node->place->file, target_node->place->range.begin, place);

    return apply_structure(edit, "move " + path_segment(path), path);
}

// --------------------------------------------------------------------------
bool Document::shift(const std::string& path, const Direction direction)
{
    const LayoutNode* node = editable(path);
    if (!node) {
        return false;
    }

    return apply_structure(structure().shift(node->place->file, node->place->range.begin, direction), "move " + path_segment(path), path);
}

// --------------------------------------------------------------------------
bool Document::can_wrap(const LayoutNode& node, const std::string& type) const
{
    return node.parent && allows_child(nodes_.all()[*node.parent].box.type, type) && allows_child(type, node.box.type);
}

// --------------------------------------------------------------------------
bool Document::wrap(const std::string& path, const std::string& type)
{
    const LayoutNode* node = editable(path);
    if (!node) {
        return false;
    }
    if (!can_wrap(*node, type)) {
        message_ = fmt::format("This node cannot be placed in a {}", type);
        return false;
    }

    return apply_structure(structure().wrap(node->place->file, node->place->range.begin, type),
                           fmt::format("wrap {} in {}", path_segment(path), type), path);
}

// --------------------------------------------------------------------------
bool Document::extract_component(const std::string& path, const std::string& name)
{
    const LayoutNode* node = editable(path);
    if (!node) {
        return false;
    }
    if (!node->parent) {
        message_ = "A root cannot be made a component";
        return false;
    }

    return apply_structure(structure().extract(node->place->file, node->place->range.begin, name), "new component " + name, path);
}

// --------------------------------------------------------------------------
std::string Document::data_text() const
{
    // A file that was deleted is no longer read.
    const auto file = files_.find(data_file());
    const bool read = file != files_.end() && (file->second.unsaved() || std::filesystem::exists(file->first));

    return read ? file->second.text : std::string();
}

// --------------------------------------------------------------------------
bool Document::unsaved_data() const
{
    const auto file = files_.find(data_file());

    return file != files_.end() && file->second.unsaved();
}

// --------------------------------------------------------------------------
std::string Document::set_data(const std::string& text, const std::string& label)
{
    const std::string before = data_text();
    if (before.empty() || before == text) {
        return {};
    }
    if (text.empty()) {
        return "the data document is empty";
    }

    std::vector<TextChange> files;
    files.push_back({
        .path = data_file(),
        .before = before,
        .after = text,
    });

    return apply(std::move(files), label, {.path = selected_});
}

// --------------------------------------------------------------------------
std::string Document::rename_data(const DataValue& member, const std::string& key)
{
    const std::string before = data_text();
    const auto root = parse_data(before);
    if (!root || outdated_) {
        return "the files are not correct";
    }

    // Edits of the data and of the layouts read by the last loading.
    std::vector<ParsedSource> parsed_sources;
    for (const SourceText& source : sources_) {
        parsed_sources.push_back({
            .text = &source,
            .tree = &parsed(source),
        });
    }
    const DataRename rename = editor::rename_data(parsed_sources, *root, member, key);
    if (!rename.error.empty()) {
        return rename.error;
    }
    auto files = changes(rename.layouts);
    if (!files) {
        return std::exchange(message_, {});
    }
    files->push_back({
        .path = data_file(),
        .before = before,
        .after = edited(before, rename.data),
    });

    // Undone alone.
    history_.seal();
    std::string error = apply(std::move(*files), "rename " + member.path, {.path = selected_});
    history_.seal();

    return error;
}

// --------------------------------------------------------------------------
std::string Document::create_data()
{
    if (!data_text().empty()) {
        return {};
    }

    // Layouts read by the last loading.
    std::vector<std::reference_wrapper<const sle::ast::Document>> documents;
    for (const SourceText& source : sources_) {
        documents.push_back(std::cref(parsed(source)));
    }

    // Known from now on, without a text yet.
    files_.try_emplace(data_file(), File{.on_disk = false});
    std::vector<TextChange> files;
    files.push_back({
        .path = data_file(),
        .before = {},
        .after = data_template(documents),
    });

    return apply(std::move(files), fmt::format("new {}", sle::to_utf8(data_file().filename())), {.path = selected_});
}

// --------------------------------------------------------------------------
std::string Document::copy(const std::string& path)
{
    const LayoutNode* node = editable(path);

    return node ? structure().copy(node->place->file, node->place->range.begin) : std::string();
}

// --------------------------------------------------------------------------
void Document::undo()
{
    if (history_.can_undo()) {
        restore(history_.undo(), true);
    }
}

// --------------------------------------------------------------------------
void Document::redo()
{
    if (history_.can_redo()) {
        restore(history_.redo(), false);
    }
}

// --------------------------------------------------------------------------
void Document::restore(const Change& change, const bool undone)
{
    message_.clear();
    for (const TextChange& file : change.files) {
        set_text(file.path, undone ? file.before : file.after);
    }
    const NodeTarget target = undone ? change.before : change.after;
    load();
    select_target(target);
}

// --------------------------------------------------------------------------
bool Document::unsaved() const
{
    return std::ranges::any_of(files_, [](const auto& entry) { return entry.second.unsaved(); });
}

// --------------------------------------------------------------------------
bool Document::unsaved(const SourceText& source) const
{
    const auto place = places_.find(source.name());

    return place != places_.end() && files_.at(place->second).unsaved();
}

// --------------------------------------------------------------------------
bool Document::is_new() const
{
    const auto file = files_.find(main_);

    return file != files_.end() && !file->second.on_disk;
}

// --------------------------------------------------------------------------
// A file changed on disk since it was read is not overwritten.
// --------------------------------------------------------------------------
bool Document::prepare_save()
{
    history_.seal();
    message_.clear();
    reload();

    return message_.empty();
}

// --------------------------------------------------------------------------
bool Document::write(const std::filesystem::path& path, File& file)
{
    // Creation undone: no file.
    std::error_code error;
    const bool removed = file.text.empty() && path == data_file();
    if (removed) {
        std::filesystem::remove(path, error);
    }
    if (error || (!removed && !write_file(path, file.text))) {
        message_ = fmt::format("{} cannot be written", sle::to_utf8(path));
        return false;
    }
    file.saved = file.text;
    file.on_disk = !removed;
    set_text(path, file.text);

    return true;
}

// --------------------------------------------------------------------------
bool Document::save()
{
    if (!prepare_save()) {
        return false;
    }

    return std::ranges::all_of(files_, [this](auto& entry) { return !entry.second.to_write() || write(entry.first, entry.second); });
}

// --------------------------------------------------------------------------
bool Document::save_as(const std::filesystem::path& path)
{
    const std::filesystem::path target = std::filesystem::weakly_canonical(path);
    if (target == main_) {
        return save();
    }
    if (!prepare_save()) {
        return false;
    }
    const auto layout = files_.find(main_);
    if (layout == files_.end()) {
        message_ = "There is no layout to save";
        return false;
    }

    // The data document next to the layout follows it, without replacing that of another layout.
    const std::string data = options_.data.empty() ? data_text() : std::string();
    std::filesystem::path target_data = target;
    target_data.replace_extension(".json");
    if (!data.empty() && std::filesystem::exists(target_data)) {
        message_ = fmt::format("{} already exists: choose another name", sle::to_utf8(target_data.filename()));
        return false;
    }

    // The other files first: nothing is written under the new name if one of them fails.
    for (auto& [other, file] : files_) {
        const bool follows = other == main_ || (options_.data.empty() && other == data_file());
        if (!follows && file.to_write() && !write(other, file)) {
            return false;
        }
    }
    if (!data.empty() && !write_file(target_data, data)) {
        message_ = fmt::format("{} cannot be written", sle::to_utf8(target_data));
        return false;
    }
    if (!write_file(target, layout->second.text)) {
        message_ = fmt::format("{} cannot be written", sle::to_utf8(target));
        return false;
    }

    return true;
}

}   // namespace editor
