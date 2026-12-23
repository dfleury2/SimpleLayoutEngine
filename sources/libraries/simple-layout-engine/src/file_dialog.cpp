#include <sle/internal/file_dialog.hpp>

#include <sle/internal/path_text.hpp>

#include "embedded/file-dialog.layout.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <utility>

namespace sle {

namespace {

// Names of the columns in the layout, in the order of FileColumn.
constexpr std::array kColumnNames = {"name", "modified", "type", "size"};

// Characters of the path that fit in its field.
constexpr std::size_t kPathLength = 64;

// --------------------------------------------------------------------------
// Polyline on the 24 × 24 grid of the icons.
// --------------------------------------------------------------------------
IconShape polyline(const std::initializer_list<Vec2> points, const bool closed = false)
{
    IconShape shape;
    for (const Vec2& point : points) {
        shape.path.push_back({
            .kind = shape.path.empty() ? PathCmd::Kind::Move : PathCmd::Kind::Line,
            .p = point,
        });
    }
    if (closed) {
        shape.path.push_back({.kind = PathCmd::Kind::Close});
    }

    return shape;
}

// --------------------------------------------------------------------------
// Icons of the layout and of the places; their prefix leaves alone those of the host, copied in the same engine.
// --------------------------------------------------------------------------
void add_icons(Engine& engine)
{
    // Navigation and columns.
    engine.icon("sle-back", {polyline({{20, 12}, {4, 12}}), polyline({{11, 5}, {4, 12}, {11, 19}})});
    engine.icon("sle-forward", {polyline({{4, 12}, {20, 12}}), polyline({{13, 5}, {20, 12}, {13, 19}})});
    engine.icon("sle-parent", {polyline({{12, 20}, {12, 4}}), polyline({{5, 11}, {12, 4}, {19, 11}})});
    engine.icon("sle-next", {polyline({{9, 6}, {15, 12}, {9, 18}})});
    engine.icon("sle-up", {polyline({{6, 15}, {12, 9}, {18, 15}})});
    engine.icon("sle-down", {polyline({{6, 9}, {12, 15}, {18, 9}})});
    engine.icon("sle-refresh", {polyline({{19, 12}, {17, 17}, {12, 19}, {7, 17}, {5, 12}, {7, 7}, {12, 5}, {16, 6}, {19, 9}}),
                                polyline({{19, 4}, {19, 9}, {14, 9}})});
    engine.icon("sle-search",
                {polyline({{10, 4}, {14.2f, 5.8f}, {16, 10}, {14.2f, 14.2f}, {10, 16}, {5.8f, 14.2f}, {4, 10}, {5.8f, 5.8f}}, true),
                 polyline({{14.5f, 14.5f}, {20, 20}})});

    // Entries.
    const IconShape folder = polyline({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19}}, true);
    const IconShape file = polyline({{6, 3}, {14, 3}, {19, 8}, {19, 21}, {6, 21}}, true);
    engine.icon("sle-folder", {folder});
    engine.icon("sle-new-folder", {folder, polyline({{12, 10.5f}, {12, 16.5f}}), polyline({{9, 13.5f}, {15, 13.5f}})});
    engine.icon("sle-file", {file, polyline({{14, 3}, {14, 8}, {19, 8}})});

    // Places (FilePlace::icon).
    engine.icon("sle-home", {polyline({{3, 11}, {12, 3}, {21, 11}}), polyline({{5.5f, 9.5f}, {5.5f, 20}, {18.5f, 20}, {18.5f, 9.5f}})});
    engine.icon("sle-desktop",
                {polyline({{3, 4}, {21, 4}, {21, 16}, {3, 16}}, true), polyline({{12, 16}, {12, 20}}), polyline({{7, 20}, {17, 20}})});
    engine.icon("sle-download", {polyline({{12, 3}, {12, 15}}), polyline({{6, 10}, {12, 16}, {18, 10}}), polyline({{4, 20}, {20, 20}})});
    engine.icon("sle-document", {file, polyline({{9, 12}, {16, 12}}), polyline({{9, 16}, {16, 16}})});
    engine.icon("sle-picture",
                {polyline({{3, 5}, {21, 5}, {21, 19}, {3, 19}}, true), polyline({{3, 17}, {9, 11}, {13, 15}, {16, 12}, {21, 17}})});
    engine.icon("sle-music", {polyline({{9, 18}, {9, 5}, {20, 3}, {20, 16}}), polyline({{4, 18}, {9, 18}, {9, 21}, {4, 21}}, true),
                              polyline({{15, 16}, {20, 16}, {20, 19}, {15, 19}}, true)});
    engine.icon("sle-video", {polyline({{3, 5}, {21, 5}, {21, 19}, {3, 19}}, true), polyline({{10, 9}, {15, 12}, {10, 15}}, true)});
    engine.icon("sle-drive", {polyline({{3, 13}, {21, 13}, {21, 19}, {3, 19}}, true), polyline({{3, 13}, {6, 6}, {18, 6}, {21, 13}}),
                              polyline({{16, 16}, {18, 16}})});
}

// --------------------------------------------------------------------------
// Item of the tree of the places; `loaded`: its sub-folders have been read.
// --------------------------------------------------------------------------
nlohmann::json place_item(const FilePlace& place, const bool loaded)
{
    return {
        {"name", place.name}, {"icon", "sle-" + place.icon},         {"path", to_utf8(place.path)}, {"open", false},
        {"loaded", loaded},   {"children", nlohmann::json::array()},
    };
}

// --------------------------------------------------------------------------
// Item of `items` or of their children at `path`, or null.
// --------------------------------------------------------------------------
nlohmann::json* find_item(nlohmann::json& items, const std::string& path)
{
    for (nlohmann::json& item : items) {
        if (item["path"] == path) {
            return &item;
        }
        if (nlohmann::json* const found = find_item(item["children"], path)) {
            return found;
        }
    }

    return nullptr;
}

// --------------------------------------------------------------------------
// Name of a directory: that of a root is the root itself.
// --------------------------------------------------------------------------
std::string directory_name(const std::filesystem::path& directory)
{
    const std::filesystem::path name = directory.has_relative_path() ? directory.filename() : directory;

    return to_utf8(name);
}

}   // namespace

// --------------------------------------------------------------------------
RowRange rows_around(const float position, const float height, const std::size_t count)
{
    const auto top = std::size_t(std::max(position, 0.0f) / kFileRowHeight);
    const auto visible = std::size_t(std::ceil(std::max(height, 0.0f) / kFileRowHeight)) + 1;
    const std::size_t last = std::min(count, top + visible + kFileRowMargin);

    return {
        .first = std::min(last, top - std::min(top, kFileRowMargin)),
        .last = last,
    };
}

// --------------------------------------------------------------------------
float reveal_row(const std::size_t index, const float position, const float height)
{
    const float top = float(index) * kFileRowHeight;
    const float lowest = std::max(top + kFileRowHeight - height, 0.0f);

    return std::max(std::min(position, top), lowest);
}

// --------------------------------------------------------------------------
std::size_t first_step_shown(const std::vector<std::string>& names, const std::size_t length)
{
    // Room of the arrow between two steps, in characters.
    constexpr std::size_t kArrow = 3;

    std::size_t first = names.size();
    std::size_t used = 0;
    while (first > 0) {
        used += names[first - 1].size() + kArrow;
        if (used > length && first < names.size()) {
            break;
        }
        --first;
    }

    return first;
}

// --------------------------------------------------------------------------
FileDialog::FileDialog(const FileDialogMode mode, const FileDialogOptions& options, const Places& places, const ThemeOptions& colors)
    : browser_(mode, options), engine_(colors)
{
    // What does not change: title, filters, places. Those of the user are shortcuts, the drives can be opened.
    const char* const default_title = mode == FileDialogMode::Open ? "Open" : "Save as";
    data_ = {
        {"title", options.title.empty() ? default_title : options.title},
        {"row_height", kFileRowHeight},
        {"filters", nlohmann::json::array()},
        {"places", nlohmann::json::array()},
        {"computer", nlohmann::json::array()},
        {"new_folder", {{"asked", false}, {"name", ""}}},
    };
    for (const FileFilter& filter : browser_.filters()) {
        data_["filters"].push_back(filter.name);
    }
    for (const FilePlace& place : places.user) {
        data_["places"].push_back(place_item(place, true));
    }
    for (const FilePlace& place : places.computer) {
        data_["computer"].push_back(place_item(place, false));
    }

    register_actions();
}

// --------------------------------------------------------------------------
void FileDialog::load()
{
    add_icons(engine_);
    if (!engine_.load_text(kFileDialogLayout, data(0, 0), "file-dialog.layout")) {
        std::string message = "layout of the file dialog rejected";
        for (const Diagnostic& diagnostic : engine_.diagnostics()) {
            message += "\n" + diagnostic.to_string();
        }
        throw std::logic_error(message);
    }
}

// --------------------------------------------------------------------------
void FileDialog::register_actions()
{
    // Navigation.
    engine_.on("go_to", [this](const std::string& path) { browser_.go_to(path_from_utf8(path)); });
    engine_.on("open_place", [this](const std::string& path, const bool open) { open_place(path, open); });
    engine_.on("back", [this] { browser_.go_back(); });
    engine_.on("forward", [this] { browser_.go_forward(); });
    engine_.on("up", [this] { browser_.go_up(); });
    engine_.on("refresh", [this] { browser_.refresh(); });

    // List.
    engine_.on("search", [this](const std::string& text) { browser_.search(text); });
    engine_.on("show_hidden", [this](const bool shown) { browser_.show_hidden(shown); });
    engine_.on("choose_filter", [this](const std::size_t index) { browser_.choose_filter(index); });
    engine_.on("sort", [this](const std::string& name) {
        const auto it = std::ranges::find(kColumnNames, name);
        browser_.sort_by(FileColumn(it - kColumnNames.begin()));
    });
    engine_.on("select", [this](const std::size_t index) { browser_.select(index); });
    // Opened when the button is released: the release is a click on the row, which would select one of the new list.
    engine_.on("open_entry", [this](const std::size_t index) { opened_ = index; });

    // New folder.
    engine_.on("ask_folder", [this](const bool asked) { data_["new_folder"] = {{"asked", asked}, {"name", "New folder"}}; });
    engine_.on("name_folder", [this](const std::string& name) { data_["new_folder"]["name"] = name; });
    engine_.on("create_folder", [this] {
        if (browser_.create_directory(data_["new_folder"]["name"].get<std::string>())) {
            data_["new_folder"]["asked"] = false;
        }
    });

    // End.
    engine_.on("type_name", [this](const std::string& name) { browser_.type_name(name); });
    engine_.on("accept", [this] { browser_.accept(); });
    engine_.on("replace", [this](const bool replaced) { browser_.confirm_replace(replaced); });
    engine_.on("cancel", [this] { canceled_ = true; });
    engine_.on("dismiss", [this] { canceled_ = canceled_ || escape_; });
}

// --------------------------------------------------------------------------
// Item of the tree opened or closed; its sub-folders are read each time it is opened.
// --------------------------------------------------------------------------
void FileDialog::open_place(const std::string& path, const bool open)
{
    nlohmann::json* const item = find_item(data_["computer"], path);
    if (!item) {
        return;
    }
    (*item)["open"] = open;
    if (!open) {
        return;
    }

    // Sub-folders by name, without the hidden ones.
    std::vector<FileEntry> entries = list_directory(path_from_utf8(path)).entries;
    std::erase_if(entries, [&](const FileEntry& entry) { return !entry.directory || (entry.hidden && !browser_.hidden_shown()); });
    std::ranges::sort(entries, [](const FileEntry& left, const FileEntry& right) { return compare_names(left.name, right.name) < 0; });

    nlohmann::json children = nlohmann::json::array();
    for (const FileEntry& entry : entries) {
        const FilePlace place = {
            .name = entry.name,
            .icon = "folder",
            .path = entry.path,
        };
        children.push_back(place_item(place, false));
    }
    (*item)["children"] = std::move(children);
    (*item)["loaded"] = true;
}

// --------------------------------------------------------------------------
void FileDialog::update(const Keys& keys)
{
    // Double click: a folder is shown, a file ends the dialog.
    if (opened_ && !keys.button_down) {
        browser_.select(*opened_);
        opened_.reset();
        browser_.accept();
    }

    // The question on the file to replace is answered by its buttons.
    if (!browser_.to_replace().empty()) {
        return;
    }
    if (keys.accept) {
        browser_.accept();
    }
    if (keys.up) {
        browser_.go_up();
    }
    if (keys.move != 0) {
        move_selection(keys.move);
    }
}

// --------------------------------------------------------------------------
void FileDialog::move_selection(const int move)
{
    const std::size_t count = browser_.entries().size();
    if (count == 0) {
        return;
    }

    // Without a selection, the first row.
    std::size_t index = 0;
    if (const auto selected = browser_.selected()) {
        index = move < 0 ? *selected - std::min<std::size_t>(*selected, 1) : std::min(*selected + 1, count - 1);
    }
    browser_.select(index);
    reveal_selection();
}

// --------------------------------------------------------------------------
void FileDialog::reveal_selection()
{
    if (const auto selected = browser_.selected()) {
        position_ = reveal_row(*selected, position_, height_);
        scroll_ = position_;
    }
}

// --------------------------------------------------------------------------
std::optional<float> FileDialog::take_scroll()
{
    return std::exchange(scroll_, std::nullopt);
}

// --------------------------------------------------------------------------
const nlohmann::json& FileDialog::data(const float position, const float height)
{
    position_ = position;
    height_ = height;

    // New list: from its start, or at its selected entry.
    if (revision_ != browser_.revision()) {
        revision_ = browser_.revision();
        position_ = 0;
        scroll_ = position_;
        reveal_selection();
    }

    write_state();
    write_rows();

    return data_;
}

// --------------------------------------------------------------------------
// Everything but the list.
// --------------------------------------------------------------------------
void FileDialog::write_state()
{
    // Path: its last steps.
    const std::vector<std::filesystem::path> steps = path_steps(browser_.directory());
    std::vector<std::string> names;
    std::ranges::transform(steps, std::back_inserter(names), directory_name);
    data_["steps"] = nlohmann::json::array();
    for (std::size_t index = first_step_shown(names, kPathLength); index < steps.size(); ++index) {
        data_["steps"].push_back({{"name", names[index]}, {"path", to_utf8(steps[index])}});
    }
    data_["directory"] = to_utf8(browser_.directory());
    data_["directory_name"] = names.back();

    // Choices of the user.
    data_["search"] = browser_.searched();
    data_["hidden"] = browser_.hidden_shown();
    data_["filter"] = browser_.filter();
    data_["sort"] = {{"column", kColumnNames[std::size_t(browser_.sort_column())]}, {"descending", browser_.descending()}};
    data_["name"] = browser_.name();
    data_["message"] = browser_.message();
    data_["replaced"] = to_utf8(browser_.to_replace().filename());

    // Buttons; a selected folder is opened, even to save.
    const bool opens = browser_.mode() == FileDialogMode::Open || browser_.directory_selected();
    data_["accept"] = opens ? "Open" : "Save";
    data_["can"] = {
        {"back", browser_.can_go_back()},
        {"forward", browser_.can_go_forward()},
        {"up", browser_.can_go_up()},
        {"accept", browser_.directory_selected() || !browser_.name().empty()},
    };
}

// --------------------------------------------------------------------------
// Rows of the list around the visible ones, and heights of the others.
// --------------------------------------------------------------------------
void FileDialog::write_rows()
{
    const std::span<const FileEntry> entries = browser_.entries();
    const auto selected = browser_.selected();
    const RowRange range = rows_around(position_, height_, entries.size());

    nlohmann::json rows = nlohmann::json::array();
    for (std::size_t index = range.first; index < range.last; ++index) {
        const FileEntry& entry = entries[index];
        rows.push_back({
            {"index", index},
            {"name", entry.name},
            {"directory", entry.directory},
            {"modified", modified_text(entry)},
            {"type", type_text(entry)},
            {"size", size_text(entry)},
            {"selected", selected == index},
        });
    }
    data_["entries"] = std::move(rows);
    data_["above"] = float(range.first) * kFileRowHeight;
    data_["below"] = float(entries.size() - range.last) * kFileRowHeight;
    data_["scrolled"] = height_ > 0 && float(entries.size()) * kFileRowHeight > height_;

    // Text shown in place of the rows.
    const char* const reason = browser_.searched().empty() ? "No file to show in this folder" : "No file has this name";
    data_["empty"] = entries.empty() ? reason : "";
}

}   // namespace sle
