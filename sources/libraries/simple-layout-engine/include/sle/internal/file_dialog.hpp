#pragma once

#include <sle/engine.hpp>
#include <sle/file_dialog.hpp>
#include <sle/internal/file_browser.hpp>
#include <sle/internal/file_places.hpp>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Dialog box of Engine::ask_open() and Engine::ask_save(): a FileBrowser shown by layouts/file-dialog.layout, in an
// engine of its own, which Engine::frame() draws over the layout of the host.
namespace sle {

// --------------------------------------------------------------------------
// Height of a row of the list, in px, and rows kept in the data on each side of the visible ones.
// --------------------------------------------------------------------------
inline constexpr float kFileRowHeight = 26;
inline constexpr std::size_t kFileRowMargin = 30;

// --------------------------------------------------------------------------
// Rows [`first`, `last`) of a list of `count` to give to the layout, for a list scrolled by `position` in a view of
// `height`, in px.
// --------------------------------------------------------------------------
struct RowRange
{
    std::size_t first = 0;
    std::size_t last = 0;

    bool operator==(const RowRange&) const = default;
};
[[nodiscard]] RowRange rows_around(float position, float height, std::size_t count);

// --------------------------------------------------------------------------
// Scroll position, in px, that shows the whole row `index`, the closest to `position`.
// --------------------------------------------------------------------------
[[nodiscard]] float reveal_row(std::size_t index, float position, float height);

// --------------------------------------------------------------------------
// Last steps of a path whose names fit in `length` characters, at least one: index of the first one.
// --------------------------------------------------------------------------
[[nodiscard]] std::size_t first_step_shown(const std::vector<std::string>& names, std::size_t length);

// --------------------------------------------------------------------------
class FileDialog
{
  public:
    // Keys of a frame that no text field takes, and state of the left button.
    struct Keys
    {
        bool accept = false;   // Enter
        bool up = false;       // Backspace
        int move = 0;          // arrows: -1 or 1
        bool button_down = false;
    };

    // Places shown at the left.
    struct Places
    {
        std::vector<FilePlace> user;
        std::vector<FilePlace> computer;
    };

    FileDialog(FileDialogMode mode, const FileDialogOptions& options, const Places& places, const ThemeOptions& colors);
    FileDialog(const FileDialog&) = delete;   // the actions refer to it
    FileDialog& operator=(const FileDialog&) = delete;

    // Icons and layout, once the fonts of the engine are loaded. std::logic_error if the layout is rejected.
    void load();
    [[nodiscard]] Engine& engine() { return engine_; }

    // Data of the next frame, for a list scrolled by `position` in a view of `height`, in px.
    const nlohmann::json& data(float position, float height);

    // Scroll position asked for since the last call, in px.
    [[nodiscard]] std::optional<float> take_scroll();

    // Before the actions of a frame: `escape` tells a `close` of the Overlay by the key from a click on its backdrop.
    void set_escape(const bool escape) { escape_ = escape; }
    // After the actions of a frame.
    void update(const Keys& keys);

    // The user has chosen a file, chosen(), or canceled: it is then empty.
    [[nodiscard]] bool ended() const { return canceled_ || !browser_.chosen().empty(); }
    [[nodiscard]] const std::filesystem::path& chosen() const { return browser_.chosen(); }

    [[nodiscard]] FileBrowser& browser() { return browser_; }

  private:
    void register_actions();
    void open_place(const std::string& path, bool open);
    void move_selection(int move);
    void reveal_selection();
    void write_state();
    void write_rows();

    FileBrowser browser_;
    Engine engine_;
    nlohmann::json data_;

    std::size_t revision_ = 0;   // of the entries last shown
    float position_ = 0;         // scroll of the list and height of its view, in px
    float height_ = 0;
    std::optional<float> scroll_;         // asked for
    std::optional<std::size_t> opened_;   // entry of a double click, opened when the button is released
    bool escape_ = false;
    bool canceled_ = false;
};

}   // namespace sle
