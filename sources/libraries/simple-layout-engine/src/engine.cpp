#include <sle/internal/backend.hpp>
#include <sle/internal/builder.hpp>
#include <sle/internal/debug_tools.hpp>
#include <sle/internal/file_dialog.hpp>
#include <sle/internal/import_source.hpp>
#include <sle/internal/interaction.hpp>
#include <sle/internal/parser.hpp>
#include <sle/internal/path_text.hpp>
#include <sle/internal/program.hpp>
#include <sle/internal/renderer.hpp>
#include <sle/internal/utf8.hpp>

#include <sle/engine.hpp>
#include <sle/painter_imgui.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <imgui.h>
#include <imgui_internal.h>   // ImGuiContext::PlatformImeData: platform text input

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace sle {

namespace {

// Wait of the loop when no window was drawn (all minimized).
constexpr std::chrono::milliseconds kIdleWait{10};

// --------------------------------------------------------------------------
// Content of a file, text or bytes, or nothing if it cannot be read.
// --------------------------------------------------------------------------
std::optional<std::string> read_text_file(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::stringstream text;
    text << in.rdbuf();

    return text.str();
}

// --------------------------------------------------------------------------
// The ImGui context current at construction is made current again on destruction.
// --------------------------------------------------------------------------
struct RestoreContext
{
    ImGuiContext* context = ImGui::GetCurrentContext();
    RestoreContext() = default;
    ~RestoreContext() { ImGui::SetCurrentContext(context); }
    RestoreContext(const RestoreContext&) = delete;
    RestoreContext& operator=(const RestoreContext&) = delete;
};

}   // namespace

// --------------------------------------------------------------------------
std::optional<std::string> memory_key(const std::filesystem::path& path)
{
    if (path.has_root_name() || path.has_root_directory()) {
        return std::nullopt;
    }

    // Not empty, nor the root itself, nor above it.
    const auto normal = path.lexically_normal();
    if (normal.empty() || normal == "." || *normal.begin() == "..") {
        return std::nullopt;
    }

    return to_generic_utf8(normal);
}

// --------------------------------------------------------------------------
std::string SourceLocation::key() const
{
    if (memory) {
        return memory_place(to_generic_utf8(path));
    }

    return to_generic_utf8(path);
}

// --------------------------------------------------------------------------
std::string Diagnostic::to_string() const
{
    const char* level = severity == Severity::Error ? "error" : "warning";
    if (file.empty()) {
        return fmt::format("{}: {}", level, message);
    }
    if (line <= 0) {
        return fmt::format("{}: {}: {}", file, level, message);
    }

    return fmt::format("{}:{}:{}: {}: {}", file, line, column, level, message);
}

// --------------------------------------------------------------------------
struct Engine::Impl
{
    explicit Impl(const ThemeOptions& colors) : assets(Assets::engine_defaults(colors)), types(colors) {}

    Assets assets;   // colors given to the constructor, fonts and icons registered by the host
    Actions actions;
    TypeRegistry types;   // before the program, which refers to it
    Program program;
    std::map<std::string, std::string> sources;       // memory tree of the imports, by memory_key
    std::map<std::string, std::string> unsaved;       // texts in place of files on disk, by canonical path
    std::vector<std::filesystem::path> import_dirs;   // absolute
    std::string shown;                                // screen selected by show(), empty: root of the layout

    std::vector<Diagnostic> diagnostics;
    std::vector<LoadedFile> files;      // read by the last loading
    std::size_t load_diagnostics = 0;   // loading diagnostics; those of the last draw follow

    std::vector<LayoutBox> boxes;

    Interaction interaction;
    DebugTools debug_tools;
    std::string pointed_node;          // path of the node under the pointer in the last draw, while the ID Stack Tool is shown
    std::vector<QueuedEvent> events;   // events of the last interactive draw, for dispatch()

    // Registered fonts in the atlas of the ImGui context where they were added (frame()).
    ImGuiContext* imgui_context = nullptr;
    std::unique_ptr<ImGuiFonts> imgui_fonts;

    // Window of the host (set_window): its ImGui context, its ImGui backends, the diagnostics written by render().
    ImGuiContext* host_context = nullptr;
    std::unique_ptr<HostWindow> host_window;
    std::unordered_set<std::string> host_printed;

    // Dialog of ask_open() and ask_save(), while it is open.
    struct AskedFile
    {
        FileDialog dialog;
        std::function<void(const std::filesystem::path&)> on_chosen;
        FileDialog::Keys keys;   // of the last frame
        bool held = true;        // the button held down at the opening is not a press in the dialog
        int frame = -1;          // last ImGui frame in which it was drawn: once per frame, whatever the calls of frame()
    };
    std::unique_ptr<AskedFile> asked_file;

    // Window of run() and run_loop().
    std::optional<Backend> backend;
    WindowOptions window;
    bool quit_requested = false;
    bool reopen_requested = false;

    // ----------------------------------------------------------------------
    // Error without a position in a file, in place of the diagnostics of the last draw.
    // ----------------------------------------------------------------------
    void set_error(std::string message)
    {
        diagnostics.resize(load_diagnostics);
        diagnostics.push_back({
            .severity = Diagnostic::Severity::Error,
            .message = std::move(message),
        });
    }

    // ----------------------------------------------------------------------
    // Error of a loading, in place of all the diagnostics: a layout file not found, a font that cannot be loaded.
    // ----------------------------------------------------------------------
    bool loading_error(const std::string& file, std::string message)
    {
        diagnostics = {{
            .severity = Diagnostic::Severity::Error,
            .file = file,
            .message = std::move(message),
        }};
        load_diagnostics = diagnostics.size();

        return false;
    }

    // ----------------------------------------------------------------------
    // Warnings of a draw or of the calls of actions, after the diagnostics.
    // ----------------------------------------------------------------------
    void take_warnings(RuntimeLog& log)
    {
        for (auto& diagnostic : log.take()) {
            diagnostics.push_back(std::move(diagnostic));
        }
    }

    // ----------------------------------------------------------------------
    // Face added to the assets; the fonts of the ImGui atlas are made again on the next frame.
    // ----------------------------------------------------------------------
    bool load_font(std::shared_ptr<const FontFile> file, const FontFace& face, const std::string& name)
    {
        if (std::string error = assets.load_font(std::move(file), face); !error.empty()) {
            return loading_error(name, std::move(error));
        }
        imgui_fonts.reset();

        return true;
    }

    // ----------------------------------------------------------------------
    // Image registered under `name`; `source`: file or name, for the diagnostics. The diagnostics of the loaded layout
    // are kept: an image may be loaded at any time.
    // ----------------------------------------------------------------------
    bool load_image(const std::string& name, std::vector<unsigned char> bytes, const std::string& source)
    {
        if (name.empty()) {
            set_error(fmt::format("image without a name: {}", source));
            return false;
        }
        try {
            assets.images[name] = ImageFile::from_bytes(std::move(bytes), source);
        }
        catch (const std::exception& exception) {
            set_error(exception.what());
            return false;
        }

        return true;
    }

    // ----------------------------------------------------------------------
    // Imported file or image `path`: next to `at`, then in the memory tree, then in the import folders. `tried`: places
    // searched, in order.
    // ----------------------------------------------------------------------
    bool find_import(const SourceLocation& at, const std::filesystem::path& path, SourceLocation& found,
                     std::vector<std::string>& tried) const
    {
        const auto note = [&](std::string place) {
            if (std::ranges::find(tried, place) == tried.end()) {
                tried.push_back(std::move(place));
            }
        };

        // A file of the memory tree.
        const auto in_memory = [&](const std::filesystem::path& candidate) {
            const auto key = memory_key(candidate);
            if (!key) {
                return false;
            }
            note(memory_place(*key));
            if (!sources.contains(*key)) {
                return false;
            }
            found = {
                .memory = true,
                .path = path_from_utf8(*key),
            };
            return true;
        };

        // A file on disk.
        const auto on_disk = [&](const std::filesystem::path& candidate) {
            note(to_utf8(candidate.lexically_normal()));
            std::error_code error;
            if (!std::filesystem::is_regular_file(candidate, error)) {
                return false;
            }
            found = {
                .memory = false,
                .path = std::filesystem::weakly_canonical(candidate, error),
            };
            return true;
        };

        // Next to the importing file, in its own tree.
        const auto next_to = at.path.parent_path() / path;
        const bool beside = at.memory ? in_memory(next_to) : on_disk(next_to);
        if (beside || in_memory(path)) {
            return true;
        }

        return std::ranges::any_of(import_dirs, [&](const auto& directory) { return on_disk(directory / path); });
    }

    // ----------------------------------------------------------------------
    // What a loading has read: files and their imports, `done` being their places, `stack` those being read, and the
    // images named by the layouts, by their places.
    // ----------------------------------------------------------------------
    struct Reading
    {
        std::vector<ast::Document> documents;
        std::set<std::string> done;
        std::vector<std::string> stack;
        std::map<std::string, ImagePtr> images;
    };

    // ----------------------------------------------------------------------
    // Content of a file found by find_import; none if it cannot be read.
    // ----------------------------------------------------------------------
    std::optional<std::string> content_of(const SourceLocation& found) const
    {
        if (found.memory) {
            return sources.at(to_generic_utf8(found.path));
        }

        return disk_text(found.path);
    }

    // ----------------------------------------------------------------------
    // Text of a file on disk, or the unsaved one that replaces it; none if it cannot be read.
    // ----------------------------------------------------------------------
    std::optional<std::string> disk_text(const std::filesystem::path& path) const
    {
        const auto replaced = unsaved.find(to_generic_utf8(std::filesystem::weakly_canonical(path)));
        if (replaced != unsaved.end()) {
            return replaced->second;
        }

        return read_text_file(path);
    }

    // ----------------------------------------------------------------------
    // Images named by `document`, a file at `at`: each file is searched like an import, and read once.
    // ----------------------------------------------------------------------
    bool read_images(const ast::Document& document, const SourceLocation& at, std::map<std::string, ImagePtr>& images)
    {
        bool ok = true;
        for (const auto& source : document.images) {
            const auto error = [&](std::string message) {
                diagnostics.push_back({
                    .severity = Diagnostic::Severity::Error,
                    .file = source->pos.file,
                    .line = source->pos.line,
                    .column = source->pos.column,
                    .message = std::move(message),
                });
                ok = false;
            };

            // A relative path, to a file found.
            const std::filesystem::path path = path_from_utf8(source->path);
            if (path.has_root_name() || path.has_root_directory()) {
                error(fmt::format("absolute path of an image: {}", source->path));
                continue;
            }
            SourceLocation found;
            if (std::vector<std::string> tried; !find_import(at, path, found, tried)) {
                error(fmt::format("image not found: {} (searched: {})", source->path, fmt::join(tried, ", ")));
                continue;
            }

            // Already read, or read and decoded now.
            ImagePtr& image = images[found.key()];
            if (!image) {
                const auto content = content_of(found);
                if (!content) {
                    error(fmt::format("image cannot be read: {}", to_utf8(found.path)));
                    continue;
                }
                files.push_back({
                    .kind = LoadedFile::Kind::Image,
                    .name = source->path,
                    .path = found.memory ? std::filesystem::path() : found.path,
                });
                try {
                    image = ImageFile::from_bytes({content->begin(), content->end()}, source->path);
                }
                catch (const std::exception& exception) {
                    error(exception.what());
                    continue;
                }
            }
            source->image = image;
        }

        return ok;
    }

    // ----------------------------------------------------------------------
    // Reading of a file, its images and its imports; a circular import is an error.
    // ----------------------------------------------------------------------
    bool read(const SourceLocation& at, const std::string& source, const std::string& name, Reading& reading)
    {
        files.push_back({
            .kind = LoadedFile::Kind::Layout,
            .name = name,
            .path = at.memory ? std::filesystem::path() : at.path,
            .text = source,
        });

        ast::Document document;
        if (!parse_document(source, name, document, diagnostics)) {
            return false;
        }

        // Imports of the file, kept before the document is moved.
        std::vector<ast::Import> imports;
        for (const auto& statement : document.statements) {
            if (const auto* import = std::get_if<ast::Import>(&statement)) {
                imports.push_back(*import);
            }
        }
        bool ok = read_images(document, at, reading.images);
        reading.documents.push_back(std::move(document));

        for (const auto& import : imports) {
            const auto error = [&](std::string message) {
                diagnostics.push_back({
                    .severity = Diagnostic::Severity::Error,
                    .file = import.pos.file,
                    .line = import.pos.line,
                    .column = import.pos.column,
                    .message = std::move(message),
                });
                ok = false;
            };

            // A relative path, to a file found.
            const std::filesystem::path path = path_from_utf8(import.path);
            if (path.has_root_name() || path.has_root_directory()) {
                error(fmt::format("absolute path in an import: {}", import.path));
                continue;
            }
            SourceLocation found;
            if (std::vector<std::string> tried; !find_import(at, path, found, tried)) {
                error(fmt::format("imported file not found: {} (searched: {})", import.path, fmt::join(tried, ", ")));
                continue;
            }

            // Not being read; importing twice has no further effect.
            const auto key = found.key();
            if (std::ranges::find(reading.stack, key) != reading.stack.end()) {
                error(fmt::format("circular import: {}", import.path));
                continue;
            }
            if (!reading.done.insert(key).second) {
                continue;
            }

            // Its text, from the memory tree or the disk.
            const auto text = content_of(found);
            if (!text) {
                error(fmt::format("imported file cannot be read: {}", to_utf8(found.path)));
                continue;
            }

            // Read in turn, under its key in the memory tree or its file name; under its whole path if another file has
            // this name.
            reading.stack.push_back(key);
            auto shown_name = found.memory ? to_generic_utf8(found.path) : to_utf8(found.path.filename());
            const bool name_taken = std::ranges::any_of(
                files, [&](const LoadedFile& file) { return file.kind == LoadedFile::Kind::Layout && file.name == shown_name; });
            if (name_taken) {
                shown_name = key;
            }
            ok = read(found, *text, shown_name, reading) && ok;
            reading.stack.pop_back();
        }

        return ok;
    }

    // ----------------------------------------------------------------------
    bool load(const SourceLocation& at, const std::string& source, const std::string& name, const StrictData& data)
    {
        // The file, its imports and their images.
        diagnostics.clear();
        files.clear();
        Reading reading;
        reading.done.insert(at.key());
        reading.stack.push_back(at.key());
        if (!read(at, source, name, reading)) {
            return false;
        }

        // A failure does not replace the already loaded tree.
        Program loaded;
        if (!load_program(reading.documents, assets, actions, types, data, loaded, diagnostics)) {
            return false;
        }
        program = std::move(loaded);

        // A screen that is no longer there: back to the default root.
        if (!shown.empty() && !program.nodes.contains(shown)) {
            diagnostics.push_back({
                .severity = Diagnostic::Severity::Warning,
                .file = name,
                .message = fmt::format("node #{} shown before the reload not found: back to the default root", shown),
            });
            shown.clear();
            interaction.cancel();
        }

        return true;
    }

    // ----------------------------------------------------------------------
    // Without base_dir, the text is at the root of the memory tree (in a folder of it if `name` has one).
    // ----------------------------------------------------------------------
    bool load_text(const std::string& source, const std::string& name, const std::filesystem::path& base_dir, const StrictData& data)
    {
        SourceLocation at;
        if (const auto key = memory_key(path_from_utf8(name)); base_dir.empty() && key) {
            at = {
                .memory = true,
                .path = path_from_utf8(*key),
            };
        }
        else {
            at = {
                .memory = false,
                .path = std::filesystem::weakly_canonical(base_dir / path_from_utf8(name)),
            };
        }
        const bool ok = load(at, source, name, data);
        load_diagnostics = diagnostics.size();

        return ok;
    }

    // ----------------------------------------------------------------------
    bool load_file(const std::filesystem::path& path, const StrictData& data)
    {
        const auto text = disk_text(path);
        if (!text) {
            return loading_error(to_utf8(path), "file not found");
        }

        const SourceLocation at{
            .memory = false,
            .path = std::filesystem::weakly_canonical(path),
        };
        const bool ok = load(at, *text, to_utf8(path.filename()), data);
        load_diagnostics = diagnostics.size();

        return ok;
    }

    // ----------------------------------------------------------------------
    // Node drawn: `id`, otherwise the screen shown, otherwise the only root; null, with an error, if there is none or
    // it is a floating node.
    // ----------------------------------------------------------------------
    const ast::Node* drawn_root(const std::string& id)
    {
        const auto error = [&](std::string message) {
            diagnostics.push_back({
                .severity = Diagnostic::Severity::Error,
                .message = std::move(message),
            });
            return nullptr;
        };

        // Without identifier nor screen: a single root.
        std::string root = id.empty() ? shown : id;
        if (root.empty()) {
            if (program.roots.size() != 1) {
                return error(fmt::format("{} possible root(s): specify the root by its identifier", program.roots.size()));
            }
            root = program.roots.front();
        }

        // A known node, which is not floating.
        const auto it = program.nodes.find(root);
        if (it == program.nodes.end()) {
            return error(fmt::format("node #{} not found", root));
        }
        if (const auto floating = floating_name(program, it->second); !floating.empty()) {
            return error(fmt::format("node #{} is {}: it cannot be a root", root, floating));
        }

        return &it->second;
    }

    // ----------------------------------------------------------------------
    // Drawing, interactive with `input`: layout, interaction (hover, events), then drawing.
    // ----------------------------------------------------------------------
    void draw(const std::string& id, const Rect& area, const nlohmann::json& data, Painter& painter, const DrawOptions& options,
              const Input* input)
    {
        // A draw replaces the boxes, the events and the diagnostics of the previous one.
        boxes.clear();
        if (input) {
            events.clear();
        }
        diagnostics.resize(load_diagnostics);

        const ast::Node* root = drawn_root(id);
        if (!root) {
            return;
        }

        // Tree built and linked to its types.
        RuntimeLog log;
        Widget tree = build_tree(program, *root, data, log);
        link_parents(tree, *program.types);

        // States of the pointer and of the focus: those of a preview, if any, instead of those of the interaction.
        const StatePreview& preview = options.preview;
        const bool previewed = preview.state != NodeState::None;
        const std::vector<std::string> preview_chain = previewed_chain(preview);
        if (previewed) {
            preview_state(tree, preview);
        }
        const auto apply_current_states = [&] {
            if (previewed) {
                const std::string pressed = preview.state == NodeState::Pressed ? preview.path : std::string();
                const std::string focused = preview.state == NodeState::Focus ? preview.path : std::string();
                return apply_states(tree, preview_chain, pressed, focused);
            }
            return input ? apply_states(tree, interaction.hovered_chain(), interaction.pressed(), interaction.focused()) :
                           apply_states(tree, {}, {});
        };

        // Pointer tested on the layout with the states of the previous frame, the one on the screen. A static output
        // only has the states :disabled and :checked.
        Widget tooltip_style;   // built if a tooltip is shown
        const FrameContext frame{
            .assets = assets,
            .options = options,
            .log = log,
            .interaction = input ? &interaction : nullptr,
            .tooltip = &tooltip_style,
        };
        static const std::unordered_map<std::string, std::size_t> no_kept_tabs;
        static const std::unordered_map<std::string, bool> no_kept_items;
        choose_tabs(tree, input ? interaction.kept_tabs() : no_kept_tabs);
        open_tree_items(tree, input ? interaction.kept_tree_items() : no_kept_items);
        apply_current_states();
        layout_tree(tree, area, frame);

        // Interaction: events and new states, laid out again if they change it; style of a shown tooltip.
        if (input) {
            interaction.update(tree, *input, FontMetrics{assets.fonts}, events);
            choose_tabs(tree, interaction.kept_tabs());
            open_tree_items(tree, interaction.kept_tree_items());
            const bool states_changed = apply_current_states();
            if (states_changed || interaction.layout_changed()) {
                layout_tree(tree, area, frame);
            }
            if (interaction.tooltip()) {
                tooltip_style = build_tooltip_style(program, data, log);
            }
        }

        // Node under the pointer, for the ID Stack Tool of ImGui.
        pointed_node.clear();
        if (input && input->hovered && id_stack_tool_shown()) {
            pointed_node = interaction.node_at(tree, input->pointer);
        }

        draw_tree(tree, frame, painter, boxes);
        take_warnings(log);
    }

    // ----------------------------------------------------------------------
    // Actions of the events of the last interactive draw, in order, then queue emptied.
    // ----------------------------------------------------------------------
    std::size_t dispatch()
    {
        // An action may draw again or reload.
        const auto queued = std::exchange(events, {});
        RuntimeLog log;
        const std::size_t called = dispatch_events(queued, actions, log);
        take_warnings(log);

        return called;
    }

    // ----------------------------------------------------------------------
    // Dialog of ask_open() and ask_save() opened, with the colors, the fonts and the icons of this engine.
    // ----------------------------------------------------------------------
    void ask_file(const FileDialogMode mode, const FileDialogOptions& options, std::function<void(const std::filesystem::path&)> on_chosen)
    {
        const FileDialog::Places places = {
            .user = user_places(),
            .computer = computer_places(),
        };
        std::unique_ptr<AskedFile> asked(new AskedFile{
            .dialog = FileDialog(mode, options, places, assets.colors),
            .on_chosen = std::move(on_chosen),
        });

        // The layout of the dialog is written for the default size.
        constexpr float kFontSize = 14;
        Assets& dialog_assets = asked->dialog.engine().impl_->assets;
        dialog_assets = assets;
        dialog_assets.default_font(assets.default_family, kFontSize);
        asked->dialog.load();

        asked_file = std::move(asked);
    }

    // ----------------------------------------------------------------------
    // Dialog drawn over the layout, with the painter of this engine, which has the same fonts.
    // ----------------------------------------------------------------------
    void draw_asked_file(const Rect& area, Painter& painter, const DrawOptions& options, Input input)
    {
        AskedFile& asked = *asked_file;
        FileDialog& dialog = asked.dialog;
        Impl& inner = *dialog.engine().impl_;

        // Button held down since the opening: nothing is pressed until its release.
        asked.held = asked.held && std::ranges::any_of(input.down, std::identity{});
        if (asked.held) {
            std::ranges::fill(input.down, false);
        }

        // Place of the list in the last frame, in px of the layout.
        const auto list = std::ranges::find_if(inner.boxes, [](const LayoutBox& box) { return box.path.ends_with("/list"); });
        const bool drawn = list != inner.boxes.end();
        const std::string path = drawn ? list->path : std::string();
        const float scale = drawn ? list->scale : 1.0f;
        const float height = drawn ? list->rect.h / scale : area.h / options.scale;

        // Rows around the visible ones, and scroll asked for by the dialog.
        const nlohmann::json& data = dialog.data(inner.interaction.scroll_position(path).y / scale, height);
        if (const auto scroll = dialog.take_scroll(); scroll && drawn) {
            inner.interaction.scroll_to(path, {
                                                  .x = 0,
                                                  .y = *scroll * scale,
                                              });
        }

        // Keys that no text field, list or question of the dialog takes.
        asked.keys = {.button_down = input.down[Input::Left]};
        if (!inner.interaction.captures_text()) {
            asked.keys.accept = input.key && input.pressed[Input::KeyEnter];
            asked.keys.up = input.key && input.pressed[Input::KeyBackspace];
            asked.keys.move = int(input.pressed[Input::KeyDown]) - int(input.pressed[Input::KeyUp]);
        }

        dialog.set_escape(input.escape);
        inner.draw({}, area, data, painter, options, &input);
        pointed_node = inner.pointed_node;
    }

    // ----------------------------------------------------------------------
    // Actions of the dialog after its drawing, and `on_chosen` if the user has chosen a file.
    // ----------------------------------------------------------------------
    void dispatch_asked_file()
    {
        AskedFile& asked = *asked_file;
        FileDialog& dialog = asked.dialog;
        Impl& inner = *dialog.engine().impl_;

        const std::filesystem::path directory = dialog.browser().directory();
        inner.dispatch();
        dialog.update(asked.keys);
        diagnostics.insert(diagnostics.end(), inner.diagnostics.begin(), inner.diagnostics.end());

        // Another directory: a name being typed is over.
        if (dialog.browser().directory() != directory) {
            inner.interaction.cancel();
        }

        // Closed before the call: the host may ask for another file.
        if (dialog.ended()) {
            const std::unique_ptr<AskedFile> ended = std::move(asked_file);
            const std::filesystem::path chosen = ended->dialog.chosen();
            if (!chosen.empty() && ended->on_chosen) {
                ended->on_chosen(chosen);
            }
        }
    }

    // ----------------------------------------------------------------------
    // Registered fonts in the atlas of the current ImGui context, added once per context, the default family first
    // (fallback for unknown families). False, with an error, if ImGui rejects them.
    // ----------------------------------------------------------------------
    bool ensure_imgui_fonts()
    {
        if (imgui_fonts && imgui_context == ImGui::GetCurrentContext()) {
            return true;
        }
        imgui_fonts.reset();

        const auto fail = [&](const std::string& message) {
            set_error(message);
            return false;
        };
        if (ImGui::GetIO().Fonts->Locked) {
            return fail("ImGui font atlas locked: the renderer backend must support ImGuiBackendFlags_RendererHasTextures");
        }

        // Each loaded face of each family.
        std::vector<ImGuiFontFace> faces;
        for (const auto& [family, font] : assets.fonts) {
            for (const FontStyle style : {FontStyle::Normal, FontStyle::Italic}) {
                for (const FontWeight weight : {FontWeight::Regular, FontWeight::Bold}) {
                    if (const auto& file = font.find(weight, style)) {
                        faces.push_back({
                            .family = family,
                            .file = file,
                            .fallbacks = font.fallbacks,
                            .weight = weight,
                            .style = style,
                        });
                    }
                }
            }
        }

        // The regular face of the default family first: that of the ImGui windows if the engine owns them.
        const auto is_default = [&](const ImGuiFontFace& face) {
            return face.family == assets.default_family && face.weight == FontWeight::Regular && face.style == FontStyle::Normal;
        };
        std::ranges::stable_partition(faces, is_default);
        try {
            imgui_fonts = std::make_unique<ImGuiFonts>(faces);
        }
        catch (const std::exception& exception) {
            return fail(exception.what());
        }
        imgui_context = ImGui::GetCurrentContext();

        return true;
    }

    // ----------------------------------------------------------------------
    // Window of the host (set_window): the previous one released, an ImGui context created, the ImGui backends opened
    // on the window by `attach`. False, with an error, if they cannot be opened. The current context is unchanged.
    // ----------------------------------------------------------------------
    bool attach_host(const std::function<std::unique_ptr<HostWindow>()>& attach)
    {
        release_host();
        const RestoreContext restore;

        // Fonts of the context of the host removed while it is current; those of the window added on its first frame.
        imgui_fonts.reset();
        imgui_context = nullptr;

        // ImGui context of the window.
        ImGuiContext* const context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGui::GetIO().IniFilename = nullptr;

        // ImGui backends on the window of the host.
        try {
            host_window = attach();
        }
        catch (const std::runtime_error& exception) {
            ImGui::DestroyContext(context);
            set_error(exception.what());
            return false;
        }
        host_context = context;
        host_printed.clear();

        return true;
    }

    // ----------------------------------------------------------------------
    // ImGui backends of the window of the host closed, then its context destroyed, with the fonts added to it. The
    // current context is unchanged, unless it was that of the window: then there is none.
    // ----------------------------------------------------------------------
    void release_host()
    {
        if (!host_window) {
            return;
        }

        // Backends closed in their context, then the context destroyed.
        ImGuiContext* const previous = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(host_context);
        host_window.reset();
        ImGui::DestroyContext(host_context);

        // Fonts of that context: nothing to remove from a destroyed atlas.
        if (imgui_context == host_context) {
            imgui_fonts.reset();
            imgui_context = nullptr;
        }

        ImGui::SetCurrentContext(previous == host_context ? nullptr : previous);
        host_context = nullptr;
    }
};

namespace {

// --------------------------------------------------------------------------
// Where the layout of a frame goes in ImGui.
// --------------------------------------------------------------------------
struct ImGuiArea
{
    Rect area;
    ImDrawList* draw_list = nullptr;
    bool hovered = false;   // pointer over the area
};

// --------------------------------------------------------------------------
// Area, draw list and pointer over the area: the whole display below the ImGui windows, or the remaining
// space of the current window. In a window, an invisible button (ImGui id `id`) takes the press (the window
// does not move, io.WantCaptureMouse); the hover comes from the window, to let a host put other items above
// it (SetNextItemAllowOverlap).
// --------------------------------------------------------------------------
ImGuiArea read_imgui_area(const void* id, const bool in_window)
{
    ImGuiArea result;
    if (in_window) {
        // Remaining space of the window, at least one pixel, taken by the invisible button.
        const ImVec2 position = ImGui::GetCursorScreenPos();
        const ImVec2 available = ImGui::GetContentRegionAvail();
        const ImVec2 size{std::max(available.x, 1.0f), std::max(available.y, 1.0f)};
        ImGui::PushID(id);
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##sle", size,
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        ImGui::PopID();

        result.area = {
            .x = position.x,
            .y = position.y,
            .w = size.x,
            .h = size.y,
        };
        result.draw_list = ImGui::GetWindowDrawList();
        result.hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                         ImGui::IsMouseHoveringRect(position, {position.x + size.x, position.y + size.y});
    }
    else {
        // The whole display, below the ImGui windows.
        const ImGuiIO& io = ImGui::GetIO();
        result.area = {
            .x = 0,
            .y = 0,
            .w = io.DisplaySize.x,
            .h = io.DisplaySize.y,
        };
        result.draw_list = ImGui::GetBackgroundDrawList();
        result.hovered = !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                         !ImGui::IsAnyItemActive();
    }
    result.hovered = result.hovered && ImGui::IsMousePosValid();

    return result;
}

// --------------------------------------------------------------------------
// Input of the frame read from ImGui; `hovered` decided by the caller according to the area. The clipboard is
// only read to paste in the focused TextEdit (`editing`).
// --------------------------------------------------------------------------
Input read_imgui_input(const bool hovered, const bool editing)
{
    // Pointer and its buttons.
    const ImGuiIO& io = ImGui::GetIO();
    Input input;
    input.pointer = {io.MousePos.x, io.MousePos.y};
    input.hovered = hovered;
    for (int button = 0; button < Input::ButtonCount; ++button) {
        input.down[button] = io.MouseDown[button];
        input.double_click[button] = io.MouseClickedCount[button] == 2;
    }

    // Editing keys, with repeat.
    const std::pair<Input::Key, ImGuiKey> keys[] = {
        {Input::KeyBackspace, ImGuiKey_Backspace}, {Input::KeyDelete, ImGuiKey_Delete}, {Input::KeyLeft, ImGuiKey_LeftArrow},
        {Input::KeyRight, ImGuiKey_RightArrow},    {Input::KeyUp, ImGuiKey_UpArrow},    {Input::KeyDown, ImGuiKey_DownArrow},
        {Input::KeyHome, ImGuiKey_Home},           {Input::KeyEnd, ImGuiKey_End},       {Input::KeyEscape, ImGuiKey_Escape},
    };
    for (const auto& [key, imgui_key] : keys) {
        input.pressed[key] = ImGui::IsKeyPressed(imgui_key, true);
    }
    input.pressed[Input::KeyEnter] = ImGui::IsKeyPressed(ImGuiKey_Enter, true) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, true);
    input.escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);

    // Any key of the keyboard, without repeat: the mouse buttons and the wheel are keys of ImGui too.
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END && !input.key; ++key) {
        const bool mouse = key >= ImGuiKey_MouseLeft && key <= ImGuiKey_MouseWheelY;
        const bool modifier = key >= ImGuiKey_ReservedForModCtrl && key <= ImGuiKey_ReservedForModSuper;
        input.key = !mouse && !modifier && ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false);
    }

    // Wheel, modifiers, time.
    input.wheel = {io.MouseWheelH, io.MouseWheel};
    input.ctrl = io.KeyCtrl;
    input.shift = io.KeyShift;
    input.time = ImGui::GetTime();
    input.caret_blink = io.ConfigInputTextCursorBlink;

    // Shortcuts; AltGr comes as Ctrl+Alt: it is not a shortcut, and its character is typed.
    const bool ctrl = io.KeyCtrl && !io.KeyAlt;
    const auto with_ctrl = [&](const ImGuiKey key) { return ctrl && !io.KeyShift && ImGui::IsKeyPressed(key, true); };
    const auto with_shift = [&](const ImGuiKey key) { return io.KeyShift && !io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed(key, true); };
    input.pressed[Input::KeySelectAll] = with_ctrl(ImGuiKey_A);
    input.pressed[Input::KeyCopy] = with_ctrl(ImGuiKey_C) || with_ctrl(ImGuiKey_Insert);
    input.pressed[Input::KeyCut] = with_ctrl(ImGuiKey_X) || with_shift(ImGuiKey_Delete);
    input.pressed[Input::KeyPaste] = with_ctrl(ImGuiKey_V) || with_shift(ImGuiKey_Insert);

    // Shift+Delete cuts, it does not delete.
    if (with_shift(ImGuiKey_Delete)) {
        input.pressed[Input::KeyDelete] = false;
    }

    // Clipboard to paste, and the typed characters.
    if (editing && input.pressed[Input::KeyPaste]) {
        if (const char* text = ImGui::GetClipboardText()) {
            input.clipboard = text;
        }
    }
    if (!ctrl) {
        for (const ImWchar character : io.InputQueueCharacters) {
            append_utf8(input.text, character);
        }
    }

    return input;
}

// --------------------------------------------------------------------------
// Requests of the frame given back to ImGui after the drawing: mouse cursor, wheel, clipboard, keyboard and
// text input. In a window, the last ImGui item must still be the invisible button of read_imgui_area().
// --------------------------------------------------------------------------
void write_imgui_requests(const Interaction& interaction, const bool in_window)
{
    if (const auto axis = interaction.resize_axis()) {
        const ImGuiMouseCursor cursor = *axis == Axis::X ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS;
        ImGui::SetMouseCursor(cursor);
    }

    // Wheel taken from the ImGui window that contains the layout (item: the invisible button).
    if (in_window && interaction.captures_wheel()) {
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelX);
    }

    if (const auto& copied = interaction.copied()) {
        ImGui::SetClipboardText(copied->c_str());
    }

    // Keyboard taken (focused TextEdit, open Combo list or Overlay): ImGui tells the host
    // (io.WantCaptureKeyboard) and, except for an Overlay, requests text input from the platform (SDL3:
    // SDL_StartTextInput).
    if (interaction.captures_keyboard()) {
        ImGui::SetNextFrameWantCaptureKeyboard(true);
    }
    if (interaction.captures_text()) {
        ImGuiPlatformImeData& ime = ImGui::GetCurrentContext()->PlatformImeData;
        ime.WantTextInput = true;
        ime.ViewportId = in_window ? ImGui::GetCurrentWindowRead()->Viewport->ID : ImGui::GetMainViewport()->ID;
    }
}

// --------------------------------------------------------------------------
// Diagnostics on the standard error, once each (`printed`).
// --------------------------------------------------------------------------
void report(const std::span<const Diagnostic> diagnostics, std::unordered_set<std::string>& printed)
{
    for (const auto& diagnostic : diagnostics) {
        if (const auto [text, added] = printed.insert(diagnostic.to_string()); added) {
            fmt::println(stderr, "{}", *text);
        }
    }
}

}   // namespace

// --------------------------------------------------------------------------
Engine::Engine(const ThemeOptions& colors) : impl_(std::make_unique<Impl>(colors))
{
}

// --------------------------------------------------------------------------
Engine::~Engine()
{
    impl_->release_host();
}

// --------------------------------------------------------------------------
const ThemeOptions& Engine::colors() const
{
    return impl_->assets.colors;
}

// --------------------------------------------------------------------------
bool Engine::load_font_file(const std::filesystem::path& path, const FontFace& face)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return impl_->loading_error(to_utf8(path), "font file not found");
    }
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    return load_font_data(std::move(bytes), face, to_utf8(path));
}

// --------------------------------------------------------------------------
bool Engine::load_font_data(std::vector<unsigned char> bytes, const FontFace& face, const std::string& name)
{
    std::shared_ptr<const FontFile> file;
    try {
        file = FontFile::from_bytes(std::move(bytes), to_utf8(path_from_utf8(name).filename()));
    }
    catch (const std::exception&) {
        return impl_->loading_error(name, "not a TrueType font");
    }

    return impl_->load_font(std::move(file), face, name);
}

// --------------------------------------------------------------------------
bool Engine::load_font(std::shared_ptr<const FontFile> file, const FontFace& face)
{
    const std::string name = file ? file->name() : std::string();

    return impl_->load_font(std::move(file), face, name);
}

// --------------------------------------------------------------------------
void Engine::default_font(std::string family, const float size)
{
    impl_->assets.default_font(std::move(family), size);
}

// --------------------------------------------------------------------------
void Engine::icon(std::string name, IconDef icon)
{
    impl_->assets.icon(std::move(name), std::move(icon));
}

// --------------------------------------------------------------------------
bool Engine::load_image_file(const std::string& name, const std::filesystem::path& path)
{
    const auto content = read_text_file(path);
    if (!content) {
        impl_->set_error(fmt::format("image not found: {}", to_utf8(path)));
        return false;
    }

    return impl_->load_image(name, {content->begin(), content->end()}, to_utf8(path));
}

// --------------------------------------------------------------------------
bool Engine::load_image_data(const std::string& name, std::vector<unsigned char> png_bytes)
{
    return impl_->load_image(name, std::move(png_bytes), name);
}

// --------------------------------------------------------------------------
void Engine::add_type(std::unique_ptr<WidgetType> type)
{
    impl_->types.add(std::move(type));
}

// --------------------------------------------------------------------------
void Engine::add_source(const std::string& path, std::string text)
{
    const auto key = memory_key(path_from_utf8(path));
    if (!key) {
        throw std::invalid_argument(fmt::format("Engine::add_source: absolute path or above the root: {}", path));
    }
    impl_->sources[*key] = std::move(text);
}

// --------------------------------------------------------------------------
void Engine::add_import_dir(const std::filesystem::path& dir)
{
    impl_->import_dirs.push_back(std::filesystem::absolute(dir));
}

// --------------------------------------------------------------------------
void Engine::register_action(std::string name, ActionSpec spec)
{
    impl_->actions[std::move(name)] = std::move(spec);
}

// --------------------------------------------------------------------------
bool Engine::load_file(const std::filesystem::path& path)
{
    return impl_->load_file(path, std::nullopt);
}

// --------------------------------------------------------------------------
bool Engine::load_file(const std::filesystem::path& path, const nlohmann::json& data)
{
    return impl_->load_file(path, std::cref(data));
}

// --------------------------------------------------------------------------
bool Engine::load_text(const std::string& source, const std::string& name, const std::filesystem::path& base_dir)
{
    return impl_->load_text(source, name, base_dir, std::nullopt);
}

// --------------------------------------------------------------------------
bool Engine::load_text_strict(const std::string& source, const nlohmann::json& data, const std::string& name,
                              const std::filesystem::path& base_dir)
{
    return impl_->load_text(source, name, base_dir, std::cref(data));
}

// --------------------------------------------------------------------------
bool Engine::show(const std::string& id)
{
    // A known node that is not floating, or the default root (empty).
    const auto& nodes = impl_->program.nodes;
    const auto it = nodes.find(id);
    const std::string floating = it != nodes.end() ? floating_name(impl_->program, it->second) : std::string();
    if (!id.empty() && (it == nodes.end() || !floating.empty())) {
        std::string message = fmt::format("show: node #{} not found", id);
        if (!floating.empty()) {
            message = fmt::format("show: node #{} is {}, it cannot be a screen", id, floating);
        }
        impl_->diagnostics.push_back({
            .severity = Diagnostic::Severity::Error,
            .message = std::move(message),
        });
        return false;
    }

    // Another screen: the interaction of the previous one is cancelled.
    if (id != impl_->shown) {
        impl_->shown = id;
        impl_->interaction.cancel();
    }

    return true;
}

// --------------------------------------------------------------------------
std::span<const Diagnostic> Engine::diagnostics() const
{
    return impl_->diagnostics;
}

// --------------------------------------------------------------------------
void Engine::draw(const std::string& id, const Rect& area, const nlohmann::json& data, Painter& painter, const DrawOptions& options)
{
    impl_->draw(id, area, data, painter, options, nullptr);
}

// --------------------------------------------------------------------------
std::size_t Engine::frame(const std::string& id, const nlohmann::json& data, const FrameOptions& options)
{
    if (!impl_->ensure_imgui_fonts()) {
        return 0;
    }

    // Area and input read from ImGui.
    const auto [area, draw_list, hovered] = read_imgui_area(this, options.in_window);
    Input input;
    if (options.input) {
        input = read_imgui_input(hovered, !impl_->interaction.focused().empty());
    }
    else {
        input.time = ImGui::GetTime();
    }
    ImGuiPainter painter(*draw_list, *impl_->imgui_fonts);

    // The dialog of ask_open() takes all the input, as long as it is open.
    const bool asking = asking_file();
    Input layout_input;
    layout_input.time = input.time;
    if (!asking) {
        layout_input = input;
    }

    // Drawing, the dialog over the layout, once per frame of ImGui.
    impl_->draw(id, area, data, painter, options.draw, &layout_input);
    const bool draws_dialog = asking && std::exchange(impl_->asked_file->frame, ImGui::GetFrameCount()) != ImGui::GetFrameCount();
    if (draws_dialog) {
        impl_->draw_asked_file(area, painter, options.draw, std::move(input));
    }

    // Requests given back to ImGui.
    if (options.input) {
        const Interaction& interaction = asking ? impl_->asked_file->dialog.engine().impl_->interaction : impl_->interaction;
        write_imgui_requests(interaction, options.in_window);
    }

    // The layout has no ImGui item: the ID Stack Tool only sees the node declared here.
    hover_imgui_node(impl_->pointed_node);
    impl_->debug_tools.frame();

    // Actions of the events, of the dialog first.
    if (draws_dialog) {
        impl_->dispatch_asked_file();
    }

    return impl_->dispatch();
}

// --------------------------------------------------------------------------
void Engine::ask_open(const FileDialogOptions& options, std::function<void(const std::filesystem::path&)> on_chosen)
{
    impl_->ask_file(FileDialogMode::Open, options, std::move(on_chosen));
}

// --------------------------------------------------------------------------
void Engine::ask_save(const FileDialogOptions& options, std::function<void(const std::filesystem::path&)> on_chosen)
{
    impl_->ask_file(FileDialogMode::Save, options, std::move(on_chosen));
}

// --------------------------------------------------------------------------
bool Engine::asking_file() const
{
    return impl_->asked_file != nullptr;
}

// --------------------------------------------------------------------------
void Engine::debug_tools(const bool enabled)
{
    impl_->debug_tools.enable(enabled);
}

// --------------------------------------------------------------------------
void Engine::backend(const Backend backend, WindowOptions window)
{
    impl_->backend = backend;
    impl_->window = std::move(window);
}

// --------------------------------------------------------------------------
void Engine::set_window_title(const std::string& title)
{
    impl_->window.title = title;
}

// --------------------------------------------------------------------------
void Engine::quit()
{
    impl_->quit_requested = true;
}

// --------------------------------------------------------------------------
void Engine::reopen()
{
    impl_->reopen_requested = true;
}

// --------------------------------------------------------------------------
bool Engine::set_window(SDL_Window& window, SDL_Renderer& renderer)
{
    return impl_->attach_host([&] { return attach_window(window, renderer); });
}

// --------------------------------------------------------------------------
bool Engine::set_window(GLFWwindow& window)
{
    return impl_->attach_host([&] { return attach_window(window); });
}

// --------------------------------------------------------------------------
void Engine::release_window()
{
    impl_->release_host();
}

// --------------------------------------------------------------------------
bool Engine::process(const SDL_Event& event)
{
    if (!impl_->host_window) {
        return false;
    }

    const RestoreContext restore;
    ImGui::SetCurrentContext(impl_->host_context);

    return impl_->host_window->process(event);
}

// --------------------------------------------------------------------------
std::size_t Engine::render(const nlohmann::json& data)
{
    Impl& impl = *impl_;
    if (!impl.host_window) {
        impl.set_error("no window: call Engine::set_window() before Engine::render()");
        report(impl.diagnostics, impl.host_printed);
        return 0;
    }

    // ImGui frame of the window, the layout drawn in it at the display density.
    const RestoreContext restore;
    ImGui::SetCurrentContext(impl.host_context);
    impl.host_window->new_frame();
    ImGui::NewFrame();
    const FrameOptions options{
        .draw =
            {
                .scale = impl.host_window->scale(),
            },
    };
    const std::size_t called = frame({}, data, options);
    ImGui::Render();
    impl.host_window->render();

    // Diagnostics written once each, like run().
    report(impl.diagnostics, impl.host_printed);

    return called;
}

// --------------------------------------------------------------------------
int Engine::run(const nlohmann::json& data)
{
    const EngineRun engines[] = {{*this, data}};

    return sle::run(engines);
}

// --------------------------------------------------------------------------
int Engine::run_loop(const std::function<void(float scale)>& on_frame)
{
    Engine* const engines[] = {this};

    return loop(engines, [&](std::size_t, const float scale) { on_frame(scale); });
}

// --------------------------------------------------------------------------
int Engine::loop(const std::span<Engine* const> engines, const std::function<void(std::size_t index, float scale)>& on_frame)
{
    const auto fail = [](Impl& impl, const std::string& message) {
        impl.set_error(message);
        std::unordered_set<std::string> printed;
        report(impl.diagnostics, printed);
        return EXIT_FAILURE;
    };

    // Each engine: a backend, a loaded layout, given once.
    for (std::size_t index = 0; index < engines.size(); ++index) {
        Impl& impl = *engines[index]->impl_;
        if (!impl.backend) {
            return fail(impl, "no backend: call Engine::backend() before Engine::run()");
        }
        if (impl.program.roots.empty()) {
            return fail(impl, "no layout loaded: call Engine::load_file() or Engine::load_text() before Engine::run()");
        }
        const auto previous = engines.subspan(0, index);
        if (std::ranges::find(previous, engines[index]) != previous.end()) {
            return fail(impl, "engine given twice to sle::run()");
        }
    }
    if (engines.empty()) {
        return EXIT_FAILURE;
    }

    // ImGui context and window of an engine, closed together. The fonts of the engine are bound to a context:
    // those of the context of the host are removed on opening, those of the window after the destruction of its
    // context, even if an action throws an exception: the next context may have the same address.
    struct Window
    {
        Impl& impl;
        ImGuiContext* context = nullptr;
        std::unique_ptr<BackendWindow> backend;
        std::string title;   // shown

        explicit Window(Impl& engine) : impl(engine), title(engine.window.title)
        {
            release_fonts();
            context = ImGui::CreateContext();
            ImGui::SetCurrentContext(context);
            ImGui::GetIO().IniFilename = nullptr;
            try {
                backend = open_backend(*impl.backend, impl.window);
            }
            catch (...) {
                ImGui::DestroyContext(context);
                throw;
            }

            // ImGui windows of the host at the display density; the layout has its own (DrawOptions::scale).
            ImGuiStyle& style = ImGui::GetStyle();
            style.ScaleAllSizes(backend->scale());
            style.FontScaleDpi = backend->scale();
        }
        ~Window()
        {
            ImGui::SetCurrentContext(context);
            backend.reset();
            ImGui::DestroyContext(context);
            release_fonts();
        }
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        void release_fonts()
        {
            impl.imgui_fonts.reset();
            impl.imgui_context = nullptr;
        }
    };

    // The ImGui context of the host is made current again at the end, after the destruction of the windows.
    const RestoreContext restore;

    // A window per engine.
    std::vector<std::unique_ptr<Window>> windows(engines.size());
    for (std::size_t index = 0; index < engines.size(); ++index) {
        try {
            windows[index] = std::make_unique<Window>(*engines[index]->impl_);
        }
        catch (const std::runtime_error& exception) {
            windows.clear();
            return fail(*engines[index]->impl_, exception.what());
        }
    }
    for (Engine* engine : engines) {
        engine->impl_->quit_requested = false;
        engine->impl_->reopen_requested = false;
    }

    const auto open = [&] { return std::ranges::any_of(windows, [](const auto& window) { return window != nullptr; }); };
    std::vector<BackendWindow*> polled;
    while (open()) {
        // Events read once per backend, for all its windows.
        for (const Backend backend : {Backend::SDL3, Backend::GLFW}) {
            polled.clear();
            for (const auto& window : windows) {
                if (window && window->backend->backend() == backend) {
                    polled.push_back(window->backend.get());
                }
            }
            if (!polled.empty()) {
                poll_events(backend, polled);
            }
        }

        // A frame in each open window that is not minimized; a window asked to close is closed.
        bool drawn = false;
        for (std::size_t index = 0; index < windows.size(); ++index) {
            if (windows[index] && windows[index]->backend->close_requested()) {
                const auto& can_close = windows[index]->impl.window.can_close;
                if (!can_close || can_close()) {
                    windows[index].reset();
                }
                else {
                    windows[index]->backend->refuse_close();
                }
            }
            if (!windows[index] || windows[index]->backend->minimized()) {
                continue;
            }
            Window& window = *windows[index];
            ImGui::SetCurrentContext(window.context);
            window.backend->new_frame();
            ImGui::NewFrame();
            on_frame(index, window.backend->scale());
            ImGui::Render();
            if (window.title != window.impl.window.title) {
                window.title = window.impl.window.title;
                window.backend->set_title(window.title);
            }
            window.backend->render(window.impl.assets.color(EngineColor::Background));
            drawn = true;
        }

        // quit() and reopen() of an engine, from its own frame or from that of another one. A window that cannot
        // be opened again leaves an error in the diagnostics of its engine, the others go on.
        for (std::size_t index = 0; index < windows.size(); ++index) {
            Impl& impl = *engines[index]->impl_;
            if (impl.quit_requested) {
                impl.quit_requested = false;
                windows[index].reset();
            }
            if (impl.reopen_requested) {
                impl.reopen_requested = false;
                if (!windows[index]) {
                    try {
                        windows[index] = std::make_unique<Window>(impl);
                    }
                    catch (const std::runtime_error& exception) {
                        fail(impl, exception.what());
                    }
                }
            }
        }

        if (!drawn) {
            std::this_thread::sleep_for(kIdleWait);
        }
    }

    return EXIT_SUCCESS;
}

// --------------------------------------------------------------------------
int run(const std::span<const EngineRun> engines)
{
    // Diagnostics of the loading, before the first frame replaces those of a show().
    std::vector<Engine*> list;
    std::vector<std::unordered_set<std::string>> printed(engines.size());
    for (std::size_t index = 0; index < engines.size(); ++index) {
        list.push_back(&engines[index].engine);
        report(engines[index].engine.impl_->diagnostics, printed[index]);
    }

    return Engine::loop(list, [&](const std::size_t index, const float scale) {
        Engine& engine = *list[index];
        Engine::Impl& impl = *engine.impl_;

        // Selected screen, otherwise first root, read again on every frame: an action may change the screen
        // or reload.
        std::string root = impl.shown;
        if (root.empty() && !impl.program.roots.empty()) {
            root = impl.program.roots.front();
        }

        FrameOptions options;
        options.draw.scale = scale;
        engine.frame(root, engines[index].data, options);
        report(impl.diagnostics, printed[index]);
    });
}

// --------------------------------------------------------------------------
bool Engine::captures_keyboard() const
{
    return asking_file() || impl_->interaction.captures_keyboard();
}

// --------------------------------------------------------------------------
void Engine::set_unsaved_text(const std::filesystem::path& path, std::optional<std::string> text)
{
    const std::string key = to_generic_utf8(std::filesystem::weakly_canonical(path));
    if (text) {
        impl_->unsaved.insert_or_assign(key, *std::move(text));
    }
    else {
        impl_->unsaved.erase(key);
    }
}

// --------------------------------------------------------------------------
std::span<const LoadedFile> Engine::files() const
{
    return impl_->files;
}

// --------------------------------------------------------------------------
std::span<const LayoutBox> Engine::boxes() const
{
    return impl_->boxes;
}

}   // namespace sle
