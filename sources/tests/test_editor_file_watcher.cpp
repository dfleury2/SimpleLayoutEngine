// Files watched by the editor (file_watcher.hpp).
#include <file_watcher.hpp>

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

// --------------------------------------------------------------------------
// Written with a date of its own: two writes may be closer than the precision of the dates.
// --------------------------------------------------------------------------
void write(const fs::path& path, const int second)
{
    std::ofstream(path) << second;
    fs::last_write_time(path, fs::file_time_type(std::chrono::seconds(1'000'000 + second)));
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("FileWatcher: file written, created, deleted then written again")
{
    const fs::path directory = fs::temp_directory_path() / "sle-test-editor-watcher";
    fs::remove_all(directory);
    fs::create_directories(directory);
    const fs::path layout = directory / "a.layout";
    const fs::path data = directory / "a.json";
    write(layout, 1);

    editor::FileWatcher watcher;
    const std::vector<fs::path> both{layout, data};
    watcher.watch(both);
    CHECK_FALSE(watcher.changed());

    // Written, reported once.
    write(layout, 2);
    CHECK(watcher.changed());
    CHECK_FALSE(watcher.changed());

    // Created after the start.
    write(data, 1);
    CHECK(watcher.changed());

    // Deleted: nothing until it is written again.
    fs::remove(layout);
    CHECK_FALSE(watcher.changed());
    write(layout, 3);
    CHECK(watcher.changed());

    // A change before the same file is watched again is not lost.
    write(layout, 4);
    watcher.watch(both);
    CHECK(watcher.changed());

    // No longer watched.
    watcher.watch(std::vector<fs::path>{data});
    write(layout, 5);
    CHECK_FALSE(watcher.changed());

    fs::remove_all(directory);
}
