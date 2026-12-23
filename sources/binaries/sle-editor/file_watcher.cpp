#include "file_watcher.hpp"

#include <system_error>
#include <utility>

namespace editor {

namespace {

// --------------------------------------------------------------------------
std::optional<std::filesystem::file_time_type> date_of(const std::filesystem::path& path)
{
    std::error_code error;
    const auto date = std::filesystem::last_write_time(path, error);

    return error ? std::nullopt : std::optional(date);
}

}   // namespace

// --------------------------------------------------------------------------
void FileWatcher::watch(const std::span<const std::filesystem::path> paths)
{
    std::map<std::filesystem::path, Date> dates;
    for (const auto& path : paths) {
        const auto known = dates_.find(path);
        dates[path] = known != dates_.end() ? known->second : date_of(path);
    }
    dates_ = std::move(dates);
}

// --------------------------------------------------------------------------
bool FileWatcher::changed()
{
    // Every file is read, for a single change to be reported once.
    bool any = false;
    for (auto& [path, known] : dates_) {
        const Date date = date_of(path);
        if (date && date != known) {
            known = date;
            any = true;
        }
    }

    return any;
}

}   // namespace editor
