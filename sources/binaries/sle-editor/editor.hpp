#pragma once

#include "canvas_drag.hpp"
#include "data_panel.hpp"
#include "document.hpp"
#include "layout_nodes.hpp"
#include "property_panel.hpp"
#include "source_text.hpp"

#include <demo_host.hpp>

#include <sle/engine.hpp>
#include <sle/painter_imgui.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct ImDrawList;

namespace editor {

// --------------------------------------------------------------------------
// What the window asks to its workspace, which opens the files; `then`: once the layout is saved under a name.
// --------------------------------------------------------------------------
enum class FileRequest { None, New, Open, SaveAs, Close };

struct FileAction
{
    FileRequest request = FileRequest::None;
    FileRequest then = FileRequest::None;
};

// --------------------------------------------------------------------------
// Window of the editor, drawn with Dear ImGui: toolbar, tree and properties of the selected node, layout, source,
// diagnostics.
// --------------------------------------------------------------------------
class Editor
{
  public:
    // `untitled`: a new layout, whose name is asked by the first save.
    Editor(demo::Host& host, const demo::HostOptions& options, bool untitled = false);

    // One frame, between ImGui::NewFrame() and ImGui::Render(); `scale`: density of the display.
    void frame(float scale);

    [[nodiscard]] Document& document() { return document_; }

    // The user closes the window: true if nothing is to be saved, otherwise the next frame asks what to do.
    bool can_close();
    // The user then chose to close it.
    [[nodiscard]] bool closed() const { return file_action_.request == FileRequest::Close; }

    // Something to do with the files, given once: the edits are saved, or the user gave them up.
    [[nodiscard]] FileAction take_file_action() { return std::exchange(file_action_, {}); }
    [[nodiscard]] bool untitled() const { return untitled_; }

    // The pointer selects the nodes; otherwise it goes to the layout, like in the player.
    void inspect(const bool enabled) { inspect_ = enabled; }
    [[nodiscard]] bool inspecting() const { return inspect_; }

  private:
    // Node to select at the start of the next frame, once the value being typed is written.
    struct Selection
    {
        std::string path;
        bool in_source = false;   // the source shows it
    };

    // Question on the name of a new style or of a new component.
    struct NamePrompt
    {
        enum class Kind { Style, Component };
        Kind kind = Kind::Style;
        std::string path;   // of the node
        std::string name;
        std::vector<Document::StyleProperty> properties;   // of the style
        bool open = false;
    };

    void ensure_fonts();
    void handle_keys();
    void handle_file_keys();
    void apply_selection();
    void commit();   // what is being typed, in any panel
    void save(FileRequest then = FileRequest::None);
    void ask_file(FileRequest request);   // at once if nothing is to be saved, otherwise after a question
    void undo();
    void redo();

    // Edit of the structure, done before the next drawing whose nodes are up to date: neither while they are listed, nor
    // on places that a value just written has shifted.
    void request(std::function<void()> action) { action_ = std::move(action); }
    void run_action();
    void handle_structure_keys();
    void copy(const std::string& path);
    void paste(const std::string& path);

    void draw_toolbar();
    void draw_file_buttons();
    void draw_tree();
    void draw_tree_node(std::size_t index);
    void drag_tree_node(const LayoutNode& node);
    void draw_node_menu();
    void draw_add_menu(const char* label, const LayoutNode& target, Place place);
    void draw_wrap_menu(const LayoutNode& node);
    void ask_name(NamePrompt::Kind kind, const std::string& path);
    void draw_name_prompt();
    void draw_details();
    void draw_canvas(float scale);
    void handle_pointer(float scale, std::optional<std::size_t> hovered);
    void draw_selection(ImDrawList& draw_list, std::optional<std::size_t> hovered) const;
    void draw_handles(ImDrawList& draw_list, float scale) const;
    void draw_drop(ImDrawList& draw_list) const;
    void draw_sources();
    void draw_data();
    void draw_source(const SourceText& source);
    void draw_diagnostics();
    void draw_save_question();

    demo::Host& host_;
    Document document_;
    PropertyPanel properties_;
    DataPanel data_;

    std::unique_ptr<sle::ImGuiFonts> fonts_;   // panels: `ui`, and `mono` for the source
    double next_check_ = 0;                    // time of the next look at the files

    bool inspect_ = true;
    float zoom_ = 1.0f;
    bool fit_ = true;             // the layout takes the size of its panel, otherwise `size_`
    int size_[2] = {1024, 768};   // px of the layout
    std::optional<Selection> selection_;
    CanvasDrag drag_;
    std::optional<NamePrompt> prompt_;
    std::function<void()> action_;
    std::string menu_node_;   // path of the node of the menu
    bool open_menu_ = false;
    bool reveal_in_tree_ = false;        // the tree opens and scrolls to the selected node
    bool reveal_in_source_ = false;      // the source too
    bool show_data_ = false;             // the tab of the data comes to the front
    std::optional<SourceLine> target_;   // to show in the source, on its next frame
    bool untitled_ = false;
    FileAction file_action_;
    FileRequest question_ = FileRequest::None;   // waits for the answer on the files to save
    bool open_question_ = false;
};

}   // namespace editor
