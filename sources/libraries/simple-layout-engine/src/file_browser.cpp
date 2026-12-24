#include <sle/internal/file_browser.hpp>

#include <sle/internal/file_places.hpp>
#include <sle/internal/path_text.hpp>

#include <fmt/chrono.h>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <system_error>
#include <utility>

namespace sle {

namespace {

// --------------------------------------------------------------------------
bool is_digit(const char character)
{
    return character >= '0' && character <= '9';
}

// --------------------------------------------------------------------------
template <class Number>
int compare_numbers(const Number& left, const Number& right)
{
    return int(right < left) - int(left < right);
}

// --------------------------------------------------------------------------
// Digits at the start of `text`, removed from it, without their leading zeros.
// --------------------------------------------------------------------------
std::string_view take_digits(std::string_view& text)
{
    const auto end = std::ranges::find_if_not(text, is_digit);
    std::string_view digits = text.substr(0, std::size_t(end - text.begin()));
    text.remove_prefix(digits.size());
    digits.remove_prefix(std::min(digits.find_first_not_of('0'), digits.size()));

    return digits;
}

// --------------------------------------------------------------------------
int compare_entries(const FileEntry& left, const FileEntry& right, const FileColumn column)
{
    switch (column) {
        case FileColumn::Name:
            return compare_names(left.name, right.name);
        case FileColumn::Modified:
            return compare_numbers(left.modified, right.modified);
        case FileColumn::Type:
            return compare_names(type_text(left), type_text(right));
        case FileColumn::Size:
            return compare_numbers(left.size, right.size);
    }

    return 0;
}

}   // namespace

// --------------------------------------------------------------------------
std::string fold_case(const std::string_view text)
{
    // In UTF-8, the uppercase letters of Latin-1 (U+00C0 to U+00DE, but the sign U+00D7) are the byte C3, then 80 to 9E.
    constexpr char kLatinLead = '\xC3';
    constexpr char kLatinFirst = '\x80';
    constexpr char kLatinLast = '\x9E';
    constexpr char kMultiplication = '\x97';
    constexpr char kToLower = 'a' - 'A';

    std::string folded(text);
    char previous = 0;
    for (char& character : folded) {
        const bool ascii = character >= 'A' && character <= 'Z';
        const bool latin = previous == kLatinLead && character >= kLatinFirst && character <= kLatinLast && character != kMultiplication;
        previous = character;
        if (ascii || latin) {
            character = static_cast<char>(character + kToLower);
        }
    }

    return folded;
}

// --------------------------------------------------------------------------
int compare_names(const std::string_view left, const std::string_view right)
{
    const std::string folded_left = fold_case(left);
    const std::string folded_right = fold_case(right);
    std::string_view left_rest = folded_left;
    std::string_view right_rest = folded_right;

    while (!left_rest.empty() && !right_rest.empty()) {
        // Two numbers: the longest one is the largest.
        if (is_digit(left_rest.front()) && is_digit(right_rest.front())) {
            const std::string_view left_digits = take_digits(left_rest);
            const std::string_view right_digits = take_digits(right_rest);
            if (left_digits.size() != right_digits.size()) {
                return compare_numbers(left_digits.size(), right_digits.size());
            }
            if (const int order = left_digits.compare(right_digits); order != 0) {
                return order;
            }
            continue;
        }

        // Two characters, by their code: std::string_view compares the bytes as unsigned.
        if (const int order = left_rest.substr(0, 1).compare(right_rest.substr(0, 1)); order != 0) {
            return order;
        }
        left_rest.remove_prefix(1);
        right_rest.remove_prefix(1);
    }

    return compare_numbers(left_rest.size(), right_rest.size());
}

// --------------------------------------------------------------------------
std::string type_text(const FileEntry& entry)
{
    if (entry.directory) {
        return "Folder";
    }
    std::string extension = to_utf8(entry.path.extension());
    if (extension.size() <= 1) {
        return "File";
    }

    // Extension without its dot, in uppercase.
    extension.erase(0, 1);
    for (char& character : extension) {
        if (character >= 'a' && character <= 'z') {
            character = static_cast<char>(character - 'a' + 'A');
        }
    }

    return fmt::format("{} file", extension);
}

// --------------------------------------------------------------------------
std::string size_text(const FileEntry& entry)
{
    constexpr double kUnit = 1024;
    if (entry.directory) {
        return {};
    }
    if (double(entry.size) < kUnit) {
        return fmt::format("{} B", entry.size);
    }

    // Largest unit that leaves at least 1.
    constexpr std::array kNames = {"KB", "MB", "GB", "TB"};
    double size = double(entry.size) / kUnit;
    std::size_t unit = 0;
    while (size >= kUnit && unit + 1 < kNames.size()) {
        size /= kUnit;
        ++unit;
    }

    // Three digits.
    constexpr double kTwoDigits = 10;
    constexpr double kThreeDigits = 100;
    int decimals = 0;
    if (size < kTwoDigits) {
        decimals = 2;
    }
    else if (size < kThreeDigits) {
        decimals = 1;
    }

    return fmt::format("{:.{}f} {}", size, decimals, kNames[unit]);
}

// --------------------------------------------------------------------------
std::string modified_text(const FileEntry& entry)
{
    if (entry.modified == std::time_t{}) {
        return {};
    }
    std::tm local = {};
#ifdef _WIN32
    const bool converted = localtime_s(&local, &entry.modified) == 0;
#else
    const bool converted = localtime_r(&entry.modified, &local) != nullptr;
#endif

    return converted ? fmt::format("{:%Y-%m-%d %H:%M}", local) : std::string();
}

// --------------------------------------------------------------------------
bool matches_filter(const std::string_view name, const FileFilter& filter)
{
    if (filter.extensions.empty()) {
        return true;
    }
    const std::string folded = fold_case(name);

    return std::ranges::any_of(filter.extensions, [&](const std::string& extension) { return folded.ends_with(fold_case(extension)); });
}

// --------------------------------------------------------------------------
std::vector<std::filesystem::path> path_steps(const std::filesystem::path& directory)
{
    std::vector<std::filesystem::path> steps = {directory};
    while (steps.back().has_relative_path()) {
        steps.push_back(steps.back().parent_path());
    }
    std::ranges::reverse(steps);

    return steps;
}

// --------------------------------------------------------------------------
FileListing list_directory(const std::filesystem::path& directory)
{
    FileListing listing;
    std::error_code error;
    std::filesystem::directory_iterator it(directory, error);
    if (error) {
        listing.error = fmt::format("{} cannot be read", to_utf8(directory));
        return listing;
    }

    // The clock of the files has no portable conversion to that of the system: both are read now.
    const auto file_now = std::filesystem::file_time_type::clock::now();
    const auto system_now = std::chrono::system_clock::now();
    const auto to_time = [&](const std::filesystem::file_time_type time) {
        const auto age = std::chrono::duration_cast<std::chrono::system_clock::duration>(time - file_now);
        return std::chrono::system_clock::to_time_t(std::chrono::round<std::chrono::seconds>(system_now + age));
    };

    // An entry whose size or date cannot be read is listed without it.
    for (const std::filesystem::directory_iterator end; !error && it != end; it.increment(error)) {
        std::error_code unknown;
        FileEntry entry = {
            .path = it->path(),
            .name = to_utf8(it->path().filename()),
            .directory = it->is_directory(unknown),
            .hidden = is_hidden_file(it->path()),
        };
        if (!entry.directory) {
            const std::uintmax_t size = it->file_size(unknown);
            entry.size = unknown ? 0 : size;
        }
        const auto modified = it->last_write_time(unknown);
        entry.modified = unknown ? std::time_t{} : to_time(modified);
        listing.entries.push_back(std::move(entry));
    }

    // Reading stopped before the last entry: the list is not complete.
    if (error) {
        listing.error = fmt::format("{} cannot be read entirely", to_utf8(directory));
    }

    return listing;
}

// --------------------------------------------------------------------------
FileBrowser::FileBrowser(const FileDialogMode mode, const FileDialogOptions& options)
    : mode_(mode), filters_(options.filters), name_(options.file_name)
{
    if (filters_.empty()) {
        filters_.push_back({
            .name = "All files",
            .extensions = {},
        });
    }

    // Directory asked for, otherwise the current one.
    std::error_code error;
    const std::filesystem::path current = std::filesystem::current_path(error);
    if (options.directory.empty() || !read(options.directory)) {
        read(current);
    }
}

// --------------------------------------------------------------------------
bool FileBrowser::go_to(const std::filesystem::path& directory)
{
    const std::filesystem::path previous = directory_;
    if (!read(directory)) {
        return false;
    }
    if (directory_ != previous) {
        back_.push_back(previous);
        forward_.clear();
    }

    return true;
}

// --------------------------------------------------------------------------
// Last directory of `from`, the one shown going to `to`.
// --------------------------------------------------------------------------
void FileBrowser::go_through(History& from, History& to)
{
    if (from.empty()) {
        return;
    }
    const std::filesystem::path previous = directory_;
    const std::filesystem::path next = std::move(from.back());
    from.pop_back();

    // A directory deleted since then leaves the history.
    if (read(next)) {
        to.push_back(previous);
    }
}

// --------------------------------------------------------------------------
void FileBrowser::refresh()
{
    const std::filesystem::path selected = selected_;
    const std::string searched = search_;
    if (read(directory_)) {
        selected_ = selected;
        search(searched);
    }
}

// --------------------------------------------------------------------------
bool FileBrowser::read(const std::filesystem::path& directory)
{
    // Absolute path, without "..", nor a separator at the end except for a root.
    std::error_code error;
    std::filesystem::path path = std::filesystem::absolute(directory, error).lexically_normal();
    if (path.has_relative_path() && !path.has_filename()) {
        path = path.parent_path();
    }

    FileListing listing = list_directory(path);
    message_ = listing.error;
    if (!listing.error.empty()) {
        return false;
    }

    // Another directory: neither its search nor its selection.
    directory_ = path;
    read_ = std::move(listing.entries);
    search_.clear();
    selected_.clear();
    update_shown();

    return true;
}

// --------------------------------------------------------------------------
void FileBrowser::update_shown()
{
    // Hidden files, search in all the names, filter on the files only.
    const std::string searched = fold_case(search_);
    const FileFilter& filter = filters_[filter_];
    shown_.clear();
    std::ranges::copy_if(read_, std::back_inserter(shown_), [&](const FileEntry& entry) {
        const bool visible = show_hidden_ || !entry.hidden;
        const bool found = fold_case(entry.name).find(searched) != std::string::npos;
        return visible && found && (entry.directory || matches_filter(entry.name, filter));
    });

    // Directories first in both orders; the same values by name.
    std::ranges::sort(shown_, [&](const FileEntry& left, const FileEntry& right) {
        if (left.directory != right.directory) {
            return left.directory;
        }
        const int order = compare_entries(left, right, column_);
        if (order != 0) {
            return descending_ ? order > 0 : order < 0;
        }
        const int by_name = compare_names(left.name, right.name);
        return by_name != 0 ? by_name < 0 : left.name < right.name;
    });
    ++revision_;
}

// --------------------------------------------------------------------------
void FileBrowser::sort_by(const FileColumn column)
{
    descending_ = column == column_ && !descending_;
    column_ = column;
    update_shown();
}

// --------------------------------------------------------------------------
void FileBrowser::search(const std::string& text)
{
    search_ = text;
    update_shown();
}

// --------------------------------------------------------------------------
void FileBrowser::show_hidden(const bool shown)
{
    show_hidden_ = shown;
    update_shown();
}

// --------------------------------------------------------------------------
void FileBrowser::choose_filter(const std::size_t index)
{
    if (index < filters_.size()) {
        filter_ = index;
        update_shown();
    }
}

// --------------------------------------------------------------------------
void FileBrowser::select(const std::size_t index)
{
    if (index >= shown_.size()) {
        return;
    }
    const FileEntry& entry = shown_[index];
    selected_ = entry.path;
    message_.clear();
    if (!entry.directory) {
        name_ = entry.name;
    }
}

// --------------------------------------------------------------------------
std::optional<std::size_t> FileBrowser::selected() const
{
    const auto it = std::ranges::find(shown_, selected_, &FileEntry::path);
    if (selected_.empty() || it == shown_.end()) {
        return std::nullopt;
    }

    return std::size_t(it - shown_.begin());
}

// --------------------------------------------------------------------------
bool FileBrowser::directory_selected() const
{
    const std::optional<std::size_t> index = selected();

    return index && shown_[*index].directory;
}

// --------------------------------------------------------------------------
void FileBrowser::type_name(const std::string& name)
{
    name_ = name;
    selected_.clear();
    message_.clear();
}

// --------------------------------------------------------------------------
bool FileBrowser::create_directory(const std::string& name)
{
    // A name, not a path.
    const std::filesystem::path path = path_from_utf8(name);
    if (name.empty() || path != path.filename() || name == "." || name == "..") {
        message_ = "Give the name of the new folder";
        return false;
    }

    // False without an error if it already exists.
    const std::filesystem::path created = directory_ / path;
    std::error_code error;
    if (!std::filesystem::create_directory(created, error)) {
        message_ = error ? fmt::format("The folder {} cannot be created", name) : fmt::format("{} already exists", name);
        return false;
    }

    refresh();
    selected_ = created;

    return true;
}

// --------------------------------------------------------------------------
void FileBrowser::accept()
{
    message_.clear();
    if (directory_selected()) {
        go_to(std::filesystem::path(selected_));
        return;
    }
    if (name_.empty()) {
        return;
    }

    // Path of a directory: it is shown.
    std::filesystem::path path = (directory_ / path_from_utf8(name_)).lexically_normal();
    std::error_code error;
    if (std::filesystem::is_directory(path, error)) {
        if (go_to(path)) {
            name_.clear();
        }
        return;
    }

    if (mode_ == FileDialogMode::Open) {
        if (!std::filesystem::is_regular_file(path, error)) {
            message_ = fmt::format("{} does not exist", name_);
            return;
        }
        chosen_ = std::move(path);
        return;
    }

    // To save: extension of the filter, directory that exists, confirmation.
    const std::vector<std::string>& extensions = filters_[filter_].extensions;
    if (!path.has_extension() && !extensions.empty()) {
        path += path_from_utf8(extensions.front());
    }
    if (!std::filesystem::is_directory(path.parent_path(), error)) {
        message_ = fmt::format("The folder {} does not exist", to_utf8(path.parent_path()));
        return;
    }
    if (std::filesystem::is_directory(path, error)) {
        message_ = fmt::format("{} is a folder", to_utf8(path.filename()));
        return;
    }
    if (std::filesystem::exists(path, error)) {
        to_replace_ = std::move(path);
        return;
    }
    chosen_ = std::move(path);
}

// --------------------------------------------------------------------------
void FileBrowser::confirm_replace(const bool replaced)
{
    const std::filesystem::path path = std::exchange(to_replace_, {});
    if (replaced) {
        chosen_ = path;
    }
}

}   // namespace sle
