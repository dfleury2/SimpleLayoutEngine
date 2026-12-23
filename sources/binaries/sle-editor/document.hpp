#pragma once

#include "data_edit.hpp"
#include "file_watcher.hpp"
#include "history.hpp"
#include "layout_nodes.hpp"
#include "property_edit.hpp"
#include "source_text.hpp"
#include "structure_edit.hpp"
#include "style_edit.hpp"

#include <demo_host.hpp>

#include <sle/internal/ast.hpp>
#include <sle/node_state.hpp>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace editor {

// --------------------------------------------------------------------------
// Block edited through the selected node: its own, or that of a style that it uses, by its name (the type of the node for
// the type style); its properties without a state, or those of a state.
// --------------------------------------------------------------------------
struct EditedBlock
{
    std::string style;   // empty: the node
    sle::NodeState state = sle::NodeState::None;

    bool operator==(const EditedBlock&) const = default;
};

// --------------------------------------------------------------------------
// Position in a source.
// --------------------------------------------------------------------------
struct SourceLine
{
    std::string file;
    int line = 1;
};

// --------------------------------------------------------------------------
// Edited layout, without its display: loads the files, reads them again when they change, edits their texts, and keeps
// the selection. The texts are in memory until save(). A loading that fails keeps the previous drawing.
// --------------------------------------------------------------------------
class Document
{
  public:
    // A layout that is not on disk starts with an empty root, written by save().
    explicit Document(demo::Host& host, const demo::HostOptions& options);

    // Reads the files again, whether they changed or not. A file changed by another program replaces its text here, even
    // edited: undo() brings it back.
    void reload();
    // Reads them again if one of them changed; true if so.
    bool reload_if_changed();

    // Nodes drawn by the last frame of the host.
    void update_nodes();
    // Nothing was loaded since: the places of the nodes are those of the texts. The structure is only edited then.
    [[nodiscard]] bool nodes_current() const { return nodes_current_; }

    [[nodiscard]] demo::Host& host() const { return host_; }
    [[nodiscard]] const std::vector<SourceText>& sources() const { return sources_; }
    [[nodiscard]] const LayoutNodes& nodes() const { return nodes_; }

    // A layout was loaded at least once: there is something to draw.
    [[nodiscard]] bool drawable() const { return drawable_; }
    // The last loading failed: the drawing is that of a previous text, and its nodes have no place in the sources.
    [[nodiscard]] bool outdated() const { return outdated_; }
    // Error of the data document; empty if none.
    [[nodiscard]] const std::string& data_error() const { return data_error_; }
    // What the user must know about the files: edits replaced, file not written. Empty if nothing.
    [[nodiscard]] const std::string& message() const { return message_; }
    void report(const std::string& message) { message_ = message; }

    // Selected node, kept by its path from one loading to the next; none if it is not drawn.
    void select(const std::string& path);
    [[nodiscard]] const LayoutNode* selected() const;

    // Properties of the selected node, or of a style of it; none if it has no place in the sources.
    [[nodiscard]] std::vector<NodeProperty> selected_properties(const EditedBlock& block = {}) const;
    // Writes a property of the selected node, or removes it if `value` is empty. An edit that the engine rejects is not
    // kept: returns the error, otherwise an empty text.
    std::string set_property(const std::string& name, const std::string& value, const EditedBlock& block = {});
    // Several at once. `label`: that of the change in the history, where it extends the last one with the same label.
    std::string set_properties(const std::vector<PropertyValue>& values, const std::string& label, const EditedBlock& block = {});

    // States that the block can write, with whether it does; none for a type without states.
    struct WritableState
    {
        sle::NodeState state = sle::NodeState::None;
        bool written = false;
    };
    [[nodiscard]] std::vector<WritableState> selected_states(const std::string& style) const;

    // Named styles of the files, and those of the selected node; its type style if there is one.
    [[nodiscard]] std::vector<std::string> styles() const;
    [[nodiscard]] std::vector<std::string> selected_styles() const;
    [[nodiscard]] bool has_type_style() const;
    // The selected node uses the style, or no longer does. Returns the error.
    std::string use_style(const std::string& name, bool used);
    // Properties of the selected node moved to a new style: false, with a message, if it cannot be done.
    bool extract_style(const std::string& name, const std::vector<std::string>& properties);
    // Properties written by the selected node that a style can have, with whether they make its appearance: the others are
    // its content, or read a variable that the style would not see.
    struct StyleProperty
    {
        std::string name;
        bool chosen = false;
    };
    [[nodiscard]] std::vector<StyleProperty> style_properties() const;
    // Where a style, or the component of an instance, is written.
    [[nodiscard]] std::optional<SourceLine> style_place(const std::string& name) const;
    [[nodiscard]] std::optional<SourceLine> component_place(const LayoutNode& node) const;
    // The name is correct, and free.
    [[nodiscard]] bool can_name_style(const std::string& name) const;
    [[nodiscard]] bool can_name_component(const std::string& name) const;

    // Structure, by the paths of the nodes. An edit that cannot be done, or that the engine rejects, changes nothing:
    // returns false, with a message. The new or moved node is selected at the next update_nodes(), the parent of a
    // removed one.
    bool add(const std::string& text, const std::string& target, Place place);
    bool remove(const std::string& path);
    bool duplicate(const std::string& path);
    bool move(const std::string& path, const std::string& target, Place place);
    bool shift(const std::string& path, Direction direction);
    // The node in a new one of type `type`, or made a new component.
    bool wrap(const std::string& path, const std::string& type);
    [[nodiscard]] bool can_wrap(const LayoutNode& node, const std::string& type) const;
    bool extract_component(const std::string& path, const std::string& name);
    // Text of a node, those written apart included; empty if it has no place in the sources.
    [[nodiscard]] std::string copy(const std::string& path);
    // Components that can be used in the layout.
    [[nodiscard]] std::vector<std::string> components() const;
    // Node drawn by a component: its content is written in the component.
    [[nodiscard]] bool is_instance(const LayoutNode& node) const;

    // Text of the data document, edited like the layouts; empty if there is none.
    [[nodiscard]] std::string data_text() const;
    [[nodiscard]] std::filesystem::path data_file() const { return demo::data_path(options_); }
    [[nodiscard]] bool unsaved_data() const;
    // An edit with which the layout cannot be loaded is not kept: returns the error.
    std::string set_data(const std::string& text, const std::string& label);
    // New data document, with an example of each variable that the layouts read (data_template.hpp); written by save(). An
    // undo of a saved one removes its file at the next save. Returns the error.
    std::string create_data();
    // Another key for a member of an object of the data document, there and in the layouts that read it (data_rename.hpp).
    // Returns the error.
    std::string rename_data(const DataValue& member, const std::string& key);

    // Edits of the texts, undone and done again.
    [[nodiscard]] const History& history() const { return history_; }
    void seal_history() { history_.seal(); }
    void undo();
    void redo();

    // Files whose text is not that of the disk.
    [[nodiscard]] bool unsaved() const;
    [[nodiscard]] bool unsaved(const SourceText& source) const;
    // The layout was not written yet: it is only here.
    [[nodiscard]] bool is_new() const;
    // Writes them; false, with a message, if one of them was not written.
    bool save();
    // Writes the layout, with its data document if it has the same name, in another place; the other files changed are
    // written in theirs. The document stays that of the first file, to be opened again from the new one.
    bool save_as(const std::filesystem::path& path);

  private:
    struct File
    {
        std::string saved;   // on disk
        std::string text;    // here
        bool on_disk = true;

        [[nodiscard]] bool unsaved() const { return saved != text; }
        // An empty text is that of no file: a data document not created, or whose creation is undone.
        [[nodiscard]] bool to_write() const { return unsaved() || (!on_disk && !text.empty()); }
    };

    void load();
    bool prepare_save();   // false, with a message, if another program changed a file edited here
    bool write(const std::filesystem::path& path, File& file);
    void set_text(const std::filesystem::path& path, const std::string& text);
    [[nodiscard]] std::string load_error() const;

    // Texts loaded, and kept in the history if they are correct; otherwise returns the error. `after`: node to select.
    std::string apply(std::vector<TextChange> files, const std::string& label, NodeTarget after);
    // Changes of the sources, by their names; nothing, with a message, if one is not a file.
    std::optional<std::vector<TextChange>> changes(const std::map<std::string, std::vector<TextEdit>>& edits);
    bool apply_structure(const StructureEdit& edit, const std::string& label, const std::string& after);
    void restore(const Change& change, bool undone);
    void select_target(const NodeTarget& target);

    // Place of an edited block; none if it cannot be edited.
    struct BlockPlace
    {
        const SourceText* source = nullptr;
        BlockTarget target;
    };
    [[nodiscard]] std::optional<BlockPlace> block_place(const EditedBlock& block) const;
    // Text of one file replaced; `after`: node to select. Returns the error.
    std::string replace_text(const SourceText& source, const std::string& text, const std::string& label, const NodeTarget& after);

    // Drawn node with a place in the sources; null otherwise, with a message.
    [[nodiscard]] const LayoutNode* editable(const std::string& path);
    // Whether a node can go there; otherwise with a message. `type`: builtin type, empty if it is not known.
    bool check_place(const LayoutNode& target, Place place, const std::string& type);
    [[nodiscard]] Structure structure() const;

    // Texts changed on disk by another program taken here; true if one of them replaced an edit.
    bool read_disk();
    void take_disk_text(const std::filesystem::path& path, File& file, const std::string& text);

    // Syntax tree of a source, kept until the next loading.
    const sle::ast::Document& parsed(const SourceText& source) const;
    [[nodiscard]] const SourceText* source_of(const LayoutNode& node) const;

    demo::Host& host_;
    const demo::HostOptions& options_;
    std::filesystem::path main_;   // layout opened, as in `files_`
    FileWatcher watcher_;
    History history_;
    std::map<std::filesystem::path, File> files_;                // layouts on disk, once read
    std::map<std::string, std::filesystem::path> places_;        // paths of the sources, by their names
    mutable std::map<std::string, sle::ast::Document> parsed_;   // by the names of the sources
    std::vector<SourceText> sources_;
    LayoutNodes nodes_;
    std::string selected_;
    std::optional<NodeTarget> pending_;   // selected once it is drawn
    std::string data_error_;
    std::string message_;
    bool nodes_current_ = false;
    bool drawable_ = false;
    bool outdated_ = false;
};

}   // namespace editor
