#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <span>

namespace editor {

// --------------------------------------------------------------------------
// Files whose changes are looked for by asking, without a thread: the date of each one is compared with the last one
// seen.
// --------------------------------------------------------------------------
class FileWatcher
{
  public:
    // Files to watch from now on, in place of the previous ones; one already watched keeps its date, so that a change
    // made in the meantime is not missed. A file may not exist yet.
    void watch(std::span<const std::filesystem::path> paths);

    // True if a file was written or created since the last call. A file that is gone is not a change: many programs
    // save by deleting the file, then writing it again.
    bool changed();

  private:
    using Date = std::optional<std::filesystem::file_time_type>;

    std::map<std::filesystem::path, Date> dates_;
};

}   // namespace editor
