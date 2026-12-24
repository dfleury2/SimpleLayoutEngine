#pragma once

#include <sle/file_dialog.hpp>

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Content of the file dialog, without its drawing: directory shown, history, sort, search, filter, name of the file, and
// what the button that ends the dialog does. The errors of the disk are messages, never exceptions.
namespace sle {

// --------------------------------------------------------------------------
enum class FileDialogMode { Open, Save };

// --------------------------------------------------------------------------
enum class FileColumn { Name, Modified, Type, Size };

// --------------------------------------------------------------------------
struct FileEntry
{
    std::filesystem::path path;
    std::string name;   // in UTF-8
    bool directory = false;
    bool hidden = false;
    std::uintmax_t size = 0;     // 0 for a directory
    std::time_t modified = {};   // 0 if it is not known

    bool operator==(const FileEntry&) const = default;
};

// --------------------------------------------------------------------------
// Lowercase text, for a comparison without case: ASCII and Latin-1 letters, the others are unchanged.
// --------------------------------------------------------------------------
[[nodiscard]] std::string fold_case(std::string_view text);

// --------------------------------------------------------------------------
// Order of the names for a reader: without case, the numbers by their value ("take 2" before "take 10"). Negative if
// `left` comes first, 0 if they are the same.
// --------------------------------------------------------------------------
[[nodiscard]] int compare_names(std::string_view left, std::string_view right);

// --------------------------------------------------------------------------
// Texts of the columns: "Folder", "PNG file"; "2.01 KB", empty for a directory; "2026-12-20 13:14" in local time, empty
// if it is not known.
// --------------------------------------------------------------------------
[[nodiscard]] std::string type_text(const FileEntry& entry);
[[nodiscard]] std::string size_text(const FileEntry& entry);
[[nodiscard]] std::string modified_text(const FileEntry& entry);

// --------------------------------------------------------------------------
// True if the file `name` has one of the extensions of `filter`, or if it has none.
// --------------------------------------------------------------------------
[[nodiscard]] bool matches_filter(std::string_view name, const FileFilter& filter);

// --------------------------------------------------------------------------
// Directories from the root to `directory`, itself included.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<std::filesystem::path> path_steps(const std::filesystem::path& directory);

// --------------------------------------------------------------------------
// Entries of a directory, in the order of the disk; `error` is empty if all of them are read.
// --------------------------------------------------------------------------
struct FileListing
{
    std::vector<FileEntry> entries;
    std::string error;
};
[[nodiscard]] FileListing list_directory(const std::filesystem::path& directory);

// --------------------------------------------------------------------------
class FileBrowser
{
  public:
    // Reads the first directory.
    FileBrowser(FileDialogMode mode, const FileDialogOptions& options);

    [[nodiscard]] FileDialogMode mode() const { return mode_; }

    // Directory shown. One that cannot be read leaves the previous one, with a message.
    [[nodiscard]] const std::filesystem::path& directory() const { return directory_; }
    bool go_to(const std::filesystem::path& directory);
    void go_back() { go_through(back_, forward_); }
    void go_forward() { go_through(forward_, back_); }
    void go_up() { go_to(directory_.parent_path()); }
    void refresh();
    [[nodiscard]] bool can_go_back() const { return !back_.empty(); }
    [[nodiscard]] bool can_go_forward() const { return !forward_.empty(); }
    [[nodiscard]] bool can_go_up() const { return directory_.has_relative_path(); }

    // Entries shown: filtered, searched, sorted, the directories first.
    [[nodiscard]] std::span<const FileEntry> entries() const { return shown_; }

    // Same column again: opposite order.
    void sort_by(FileColumn column);
    [[nodiscard]] FileColumn sort_column() const { return column_; }
    [[nodiscard]] bool descending() const { return descending_; }

    void search(const std::string& text);
    [[nodiscard]] const std::string& searched() const { return search_; }
    void show_hidden(bool shown);
    [[nodiscard]] bool hidden_shown() const { return show_hidden_; }

    // At least one filter.
    [[nodiscard]] std::span<const FileFilter> filters() const { return filters_; }
    [[nodiscard]] std::size_t filter() const { return filter_; }
    void choose_filter(std::size_t index);

    // Selected entry, by its index in entries(); the name of the file is that of a selected file.
    void select(std::size_t index);
    [[nodiscard]] std::optional<std::size_t> selected() const;
    [[nodiscard]] bool directory_selected() const;

    // Name of the file, typed: a name, a relative path or an absolute one.
    void type_name(const std::string& name);
    [[nodiscard]] const std::string& name() const { return name_; }

    // New directory in the one shown, then selected; false, with a message, if it cannot be created.
    bool create_directory(const std::string& name);

    // End of the dialog asked for. A selected directory, or the path of one, is shown instead. To open, the file must
    // exist; to save, the extension of the filter is added to a name without one, and a file that exists is to be
    // confirmed (to_replace()).
    void accept();
    void confirm_replace(bool replaced);
    [[nodiscard]] const std::filesystem::path& to_replace() const { return to_replace_; }

    // Path chosen, empty until then.
    [[nodiscard]] const std::filesystem::path& chosen() const { return chosen_; }

    // What went wrong in the last action, or empty.
    [[nodiscard]] const std::string& message() const { return message_; }

    // Changes with each new list of entries.
    [[nodiscard]] std::size_t revision() const { return revision_; }

  private:
    using History = std::vector<std::filesystem::path>;

    bool read(const std::filesystem::path& directory);
    void go_through(History& from, History& to);
    void update_shown();

    FileDialogMode mode_;
    std::filesystem::path directory_;
    History back_;
    History forward_;
    std::vector<FileEntry> read_;    // all the entries of the directory
    std::vector<FileEntry> shown_;   // entries()
    std::size_t revision_ = 0;

    FileColumn column_ = FileColumn::Name;
    bool descending_ = false;
    std::string search_;
    bool show_hidden_ = false;
    std::vector<FileFilter> filters_;
    std::size_t filter_ = 0;

    std::filesystem::path selected_;   // found again after a sort or a filter
    std::string name_;
    std::filesystem::path to_replace_;
    std::filesystem::path chosen_;
    std::string message_;
};

}   // namespace sle
