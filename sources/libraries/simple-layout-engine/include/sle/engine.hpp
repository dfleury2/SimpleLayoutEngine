#pragma once

#include <sle/action.hpp>
#include <sle/backend.hpp>
#include <sle/file_dialog.hpp>
#include <sle/geometry.hpp>
#include <sle/node_state.hpp>
#include <sle/painter.hpp>
#include <sle/theme.hpp>

#include <nlohmann/json.hpp>

#include <concepts>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Windows of the host given to Engine::set_window(): types of SDL3 and GLFW, declared without their headers.
struct SDL_Window;
struct SDL_Renderer;
union SDL_Event;
struct GLFWwindow;

// SimpleLayout engine: loading of .layout files, checking, flex layout, drawing through a Painter.
// Specification: docs/language.md.
namespace sle {

class WidgetType;
struct EngineRun;

// --------------------------------------------------------------------------
// Diagnostic: "file:line:column: message".
// --------------------------------------------------------------------------
struct Diagnostic
{
    enum class Severity { Error, Warning };
    Severity severity = Severity::Error;
    std::string file;
    int line = 0;
    int column = 0;
    std::string message;

    [[nodiscard]] std::string to_string() const;
};

// --------------------------------------------------------------------------
// File read by a loading: a layout, or an image named by a layout with `image("path")`.
// --------------------------------------------------------------------------
struct LoadedFile
{
    enum class Kind { Layout, Image };
    Kind kind = Kind::Layout;
    std::string name;             // of a layout: the `file` of the diagnostics and of LayoutBox::source, unique in a loading
    std::filesystem::path path;   // on disk; empty for a file of the memory tree
    std::string text;             // of a layout, as it was read; empty for an image
};

// --------------------------------------------------------------------------
// Drawing settings provided by the host.
// --------------------------------------------------------------------------
struct DrawOptions
{
    float scale = 1.0f;                // output density / 96 dpi
    float font_scale = 1.0f;           // factor specific to fonts (kDefaultFontZoom of the ImGui UI)
    bool round_font_size = true;       // font size rounded to the pixel, like ImGui >= 1.90
    bool border_takes_space = false;   // false: border over the padding, taking no space; true: CSS
    StatePreview preview;
};

// --------------------------------------------------------------------------
// Settings of an interactive Dear ImGui frame (Engine::frame).
// --------------------------------------------------------------------------
struct FrameOptions
{
    DrawOptions draw;
    // False: the whole ImGui display (DisplaySize), in the background draw list, below the ImGui windows,
    // which take the pointer when they are under it. True: the remaining space of the current ImGui window
    // (between ImGui::Begin and ImGui::End), reserved like an ImGui item.
    bool in_window = false;
    // False: the layout ignores the pointer and the keyboard, and takes neither of them; it keeps its state (chosen
    // tab, scroll positions, open list…). For an editor, whose clicks select the nodes instead of calling actions.
    bool input = true;
};

// --------------------------------------------------------------------------
class Engine
{
  public:
    // `colors`: the six colors of the engine (language § 11.2), fixed for its lifetime; by default those of Dear ImGui.
    explicit Engine(const ThemeOptions& colors = {});
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Colors given to the constructor.
    [[nodiscard]] const ThemeOptions& colors() const;

    // Registrations, before loading.
    // Face of a font family (language § 11.3), one per call: regular, bold, italic or bold italic, or fallback font
    // of the family for the characters missing from its faces. A face loaded again replaces the previous one. A
    // new engine has the family `ui` at 14 px by default, whose regular face is the vector font embedded in ImGui.
    // False, with an error in the diagnostics, if the file cannot be read, is not a TrueType font, or if the family
    // is empty or reserved (`regular`, `bold`, `normal`, `italic`). From a file, from bytes in memory (`name`
    // for the diagnostics), or from a FontFile already loaded, shared by several engines.
    bool load_font_file(const std::filesystem::path& path, const FontFace& face);
    bool load_font_data(std::vector<unsigned char> bytes, const FontFace& face, const std::string& name = "data");
    bool load_font(std::shared_ptr<const FontFile> file, const FontFace& face);
    // Font of the virtual root, inherited by the root and its descendants, in its regular face: a loaded family
    // and its size.
    void default_font(std::string family, float size);
    // Icon `name`, shapes on a 24 × 24 grid. A new engine has the icon `chevron`, arrow of a Combo.
    void icon(std::string name, IconDef icon);
    // Image `name`, a PNG file or its bytes in memory. A name written in a layout must be loaded before it; a name read
    // from the data may be loaded at any time. An image loaded again under the same name replaces the previous one,
    // from the next draw on. False, with an error in the diagnostics, if it cannot be read or decoded; an image already
    // loaded under this name is then kept.
    bool load_image_file(const std::string& name, const std::filesystem::path& path);
    bool load_image_data(const std::string& name, std::vector<unsigned char> png_bytes);

    // Action called by the handlers `on …: name(…)`: the signature of `f` gives the number and types of the
    // parameters (bool, integer, floating point, std::string), checked on loading. See action.hpp.
    // The signature is read from `F::operator()`, a function or a function pointer: a generic lambda (`auto`
    // parameter) or a functor with several operator() is rejected at compile time. Parameters are taken by
    // value or by const reference, not by non-const reference. A `const std::string&` refers to an argument
    // that only lives during the call: `f` copies it if it must keep it.
    template <class F>
    void on(std::string name, F&& f)
    {
        register_action(std::move(name), make_action(std::forward<F>(f)));
    }
    void register_action(std::string name, ActionSpec spec);

    // Type of widget of the host (sle/internal/widget_type.hpp, provisional), usable in the layouts loaded
    // afterwards like a builtin type: its properties, their fallbacks, its events, its measure, its drawing, its
    // reaction to the pointer. std::invalid_argument if it cannot be added (TypeRegistry::add).
    void add_type(std::unique_ptr<WidgetType> type);

    // Sources of the imports. `import "p";` is searched next to the file that imports it (on disk or in memory,
    // like that file), then in the memory tree from its root, then in each import folder in the order of the
    // calls; the first file found wins. A text of load_text without base_dir is at the root of the memory tree.
    // File of the memory tree, `path` relative to its root ("shared/doc.layout"), in UTF-8 as in the layouts, replaced if
    // already there.
    // std::invalid_argument if `path` is absolute or goes above the root.
    void add_source(const std::string& path, std::string text);
    // Import folder on disk; a relative folder is made absolute now, from the current directory.
    void add_import_dir(const std::filesystem::path& dir);

    // Text of a file on disk that its editor has not saved yet: the loadings read it in place of the file, imported or
    // not; none, the file is read again. The file may not exist yet.
    void set_unsaved_text(const std::filesystem::path& path, std::optional<std::string> text);

    // Loading: succeeds or fails as a whole. Without data, a missing variable is only reported when
    // drawing.
    bool load_file(const std::filesystem::path& path);
    bool load_text(const std::string& source, const std::string& name = "text", const std::filesystem::path& base_dir = {});

    // Loading in strict mode: a variable or field (`$track.name`) read by the layout and missing from `data`
    // is an error, except on the left of a `??`. `data` must have all the keys that are read, even null ones;
    // below an empty array or a null value, nothing is checked. It is not kept: the data to draw is still
    // that of run(), frame() or draw().
    bool load_file(const std::filesystem::path& path, const nlohmann::json& data);
    // Template: nlohmann::json accepts a string, which would be mistaken for `name`.
    template <std::same_as<nlohmann::json> Json>
    bool load_text(const std::string& source, const Json& data, const std::string& name = "text",
                   const std::filesystem::path& base_dir = {})
    {
        return load_text_strict(source, data, name, base_dir);
    }
    // Data written in place, `{{"notes", "a"}}`, which would be taken for a string.
    bool load_text(const std::string& source, nlohmann::json::initializer_list_t data, const std::string& name = "text",
                   const std::filesystem::path& base_dir = {})
    {
        return load_text_strict(source, nlohmann::json(data), name, base_dir);
    }

    // Selects the screen: the file-level node `id`, imports included, becomes the default root of run(),
    // frame() and draw() from the next draw on; if empty, the default root is again that of the layout. To be
    // called after loading, from an action or between two frames. Changing the screen drops the press, the
    // open list and the text being edited, but keeps the scroll positions and the chosen sizes. An unknown
    // identifier is rejected: false, error in the diagnostics, screen unchanged. If that node no longer
    // exists after a reload, the screen is again the root of the layout, with a warning.
    bool show(const std::string& id);

    // Diagnostics of the last load, followed by those of the last draw. The span points into the engine:
    // it is valid until the next load, show(), draw(), frame() or loop of run(); copy what must be kept.
    [[nodiscard]] std::span<const Diagnostic> diagnostics() const;

    // Files read by the last loading, even failed: the loaded layout first, then its images and its imports; those that
    // a failure left unread are missing. A layout file that cannot be opened leaves the list unchanged. The span points
    // into the engine: it is valid until the next load.
    [[nodiscard]] std::span<const LoadedFile> files() const;

    // Draws the node `id` (default root if empty) in `area`, static output: neither hover nor
    // events, the interaction state is left untouched.
    void draw(const std::string& id, const Rect& area, const nlohmann::json& data, Painter& painter, const DrawOptions& options = {});

    // Interactive Dear ImGui frame, between ImGui::NewFrame() and ImGui::Render(): input read from ImGui
    // (mouse, editing keys, typed text), drawing of the node `id` (default root if empty), then calls to the
    // actions of the events of the frame, in the order they occurred: click, right-click,
    // double-click, change of Toggle, Combo, Tabs and TreeItem, change and release of Slider, change and submit
    // of TextEdit. The press, the drag of a Slider, the open list of a Combo, the text being edited in a
    // TextEdit, the tab chosen in a Tabs without value and the open state of a TreeItem without open are kept
    // from frame to frame, found again by node path. An argument of the wrong type
    // skips the call, with a warning added to the drawing diagnostics. An action may modify the data or reload the files, but not register
    // actions again. Returns the number of actions called. The loaded fonts are added to the atlas of the current ImGui context on the
    // first frame: an ImGui backend that handles textures is required (ImGuiBackendFlags_RendererHasTextures, ImGui >= 1.92); they are
    // removed from it when the Engine is destroyed if that context is still the current one. When the engine takes the keyboard
    // (captures_keyboard), it tells ImGui: io.WantCaptureKeyboard and platform text input (SDL3: SDL_StartTextInput) on the next frame.
    std::size_t frame(const std::string& id = {}, const nlohmann::json& data = {}, const FrameOptions& options = {});

    // Dialog box that asks the user for a file to open or to save, drawn by the interactive outputs (frame(), run(),
    // render()) from their next frame on, over the layout, with its colors and its default font. Its texts are in English.
    // To be called from an action or between two frames; it returns at once. As long as the dialog is open, the layout
    // ignores the pointer and the keyboard, and captures_keyboard() is true.
    // `on_chosen` receives the absolute path, after the actions of the frame in which the user chooses it; it is not called
    // if the user cancels. A file to open exists; a file to save has the extension of the chosen filter if its name was typed
    // without one, and the user has agreed to replace it if it exists. Asked again while it is open, the dialog is replaced.
    void ask_open(const FileDialogOptions& options, std::function<void(const std::filesystem::path&)> on_chosen);
    void ask_save(const FileDialogOptions& options, std::function<void(const std::filesystem::path&)> on_chosen);
    // True from ask_open() or ask_save() until the user chooses a file or cancels.
    [[nodiscard]] bool asking_file() const;

    // Debugging shortcut in the frames of the engine (frame(), run(), render()), disabled by default: F1 shows or hides
    // the ID Stack Tool of Dear ImGui, which gives the path of the node under the pointer. A host that draws its own
    // ImGui windows can do without it: the path is also given when it calls ImGui::ShowIDStackToolWindow() itself.
    void debug_tools(bool enabled);

    // Complete application, on top of frame(): window of the selected backend, Dear ImGui context, loop until
    // the window is closed or quit() is called. A host that has its own window and its own loop calls set_window()
    // and render(), or frame() if it handles Dear ImGui itself; to select a root, read keys or add ImGui windows,
    // run_loop(); for several windows, sle::run().
    // run() draws the screen selected by show(), otherwise the first root of the layout, in the whole window,
    // over the color `background` of the engine; `data` is read again on every frame, an action may modify it.
    // Diagnostics are written to the standard error, once each. Returns EXIT_SUCCESS, or EXIT_FAILURE, with
    // an error in the diagnostics, without a backend, without a loaded layout or if the window cannot be
    // opened.
    void backend(Backend backend, WindowOptions window = {});
    int run(const nlohmann::json& data = {});
    // Same window and same loop, with the content of the frame left to the host: `on_frame` is called between
    // ImGui::NewFrame() and ImGui::Render() with the display density (DrawOptions::scale). It calls frame()
    // and whatever it wants from ImGui: keys (ImGui::IsKeyPressed, whatever the backend), windows. Opening
    // errors are those of run(); the diagnostics of the frames are for the host to write.
    int run_loop(const std::function<void(float scale)>& on_frame);
    // Title of the window: that of the open one, from an action or on_frame, or of the next one.
    void set_window_title(const std::string& title);
    // From an action or on_frame: the window of the engine is closed after the current frame; the loop ends
    // when no window is left.
    void quit();
    // From an action or on_frame of sle::run(): the window of the engine, closed by the user or by quit(), is
    // opened again after the current frame, with a new Dear ImGui context; the state of the engine (screen,
    // scroll positions, place of a Dialog…) is kept. No effect if the window is open or outside a loop.
    void reopen();

    // Window of the host, which keeps its loop, its events and its own drawing: the engine opens a Dear ImGui
    // context on it, with the ImGui backends of SDL3 (SDL_Renderer) or of GLFW (OpenGL 3, in the OpenGL context of
    // the window, which must be current). In the loop, the host gives each SDL3 event to process() (with GLFW,
    // ImGui installs its callbacks after those of the host and calls them in turn), then calls render() after its
    // own drawing, before presenting. The window is not owned: release_window() closes the ImGui backends and the
    // context, before the host destroys its window; the destructor of the engine does it too, if the window still
    // exists then. set_window() releases the previous window. Returns false, with an error in the diagnostics, if the
    // backend is not compiled (Conan options with_sdl3, with_glfw) or if ImGui cannot be initialized on the window.
    // Not from an action. The ImGui context current before each call is current again after it.
    bool set_window(SDL_Window& window, SDL_Renderer& renderer);
    bool set_window(GLFWwindow& window);
    void release_window();
    // SDL3 event given to ImGui. Returns true if the layout takes it: key or text while the engine has the keyboard
    // (captures_keyboard), pointer over an ImGui window. False without a window of SDL3.
    bool process(const SDL_Event& event);
    // ImGui frame over the drawing of the host: the screen selected by show(), otherwise the first root of the
    // layout, in the whole window, without background, at the display density, then the actions of its events (as
    // frame()). Draws without clearing nor presenting. Diagnostics are written to the standard error, once each,
    // like run(). Returns the number of actions called; 0, with an error in the diagnostics, without a window.
    std::size_t render(const nlohmann::json& data = {});

    // True if a TextEdit has the focus, or a Combo list, an Overlay or the dialog of ask_open() is open: the host does not interpret
    // its keyboard shortcuts (Escape…). With frame(), io.WantCaptureKeyboard of ImGui tells it too.
    [[nodiscard]] bool captures_keyboard() const;

    // Rectangles computed by the last draw, in traversal order. The span points into the engine: it is
    // valid until the next load, draw(), frame() or loop of run(); copy what must be kept.
    [[nodiscard]] std::span<const LayoutBox> boxes() const;

  private:
    friend int run(std::span<const EngineRun> engines);

    // Loop of run(), run_loop() and sle::run(): one window per engine, `on_frame(index, scale)` for each window
    // drawn, between ImGui::NewFrame() and ImGui::Render(), in its ImGui context.
    static int loop(std::span<Engine* const> engines, const std::function<void(std::size_t index, float scale)>& on_frame);

    bool load_text_strict(const std::string& source, const nlohmann::json& data, const std::string& name,
                          const std::filesystem::path& base_dir);

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// --------------------------------------------------------------------------
// Engine of sle::run() and the data drawn in its window, read again on every frame.
// --------------------------------------------------------------------------
struct EngineRun
{
    Engine& engine;
    const nlohmann::json& data;
};

// --------------------------------------------------------------------------
// Several engines, each like Engine::run() in a window of its own backend and its own Dear ImGui context, in
// one loop of the main thread: the events of all the windows are read, then each window draws its frame. An
// engine can modify the data of another one, or call its quit() or reopen(). A window closed by the user, or
// whose engine calls quit(), is closed alone, and can be opened again by reopen(); the loop ends when no window
// is left. Checks of Engine::run(), for every engine
// before any window is opened; an engine given twice is an error. Returns EXIT_SUCCESS, or EXIT_FAILURE, with
// the error in the diagnostics of the engine concerned.
// --------------------------------------------------------------------------
int run(std::span<const EngineRun> engines);

}   // namespace sle
