// Places of the file dialog (file_places.hpp).
#include <sle/internal/file_browser.hpp>
#include <sle/internal/file_places.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>

using namespace sle;

// --------------------------------------------------------------------------
TEST_CASE("xdg_directory: relative to the home folder, absolute, missing, commented")
{
    const std::filesystem::path home = "/home/ann";
    const char* const text = "# XDG_VIDEOS_DIR=\"$HOME/No\"\n"
                             "XDG_DESKTOP_DIR=\"$HOME/Bureau\"\n"
                             "XDG_MUSIC_DIR=\"/data/music\"\n"
                             "XDG_TEMPLATES_DIR=\"$HOME/\"\n"
                             "XDG_PICTURES_DIR=\"$HOME/cut";

    CHECK_EQ(xdg_directory(text, "XDG_DESKTOP_DIR", home), home / "Bureau");
    CHECK_EQ(xdg_directory(text, "XDG_MUSIC_DIR", home), std::filesystem::path("/data/music"));
    CHECK_EQ(xdg_directory(text, "XDG_TEMPLATES_DIR", home), home);
    CHECK_FALSE(xdg_directory(text, "XDG_VIDEOS_DIR", home).has_value());
    CHECK_FALSE(xdg_directory(text, "XDG_PICTURES_DIR", home).has_value());
    CHECK_FALSE(xdg_directory(text, "XDG_DOWNLOAD_DIR", home).has_value());
}

// --------------------------------------------------------------------------
TEST_CASE("places: directories of the user that exist, at least one drive")
{
    CHECK(std::ranges::all_of(user_places(), [](const FilePlace& place) { return std::filesystem::is_directory(place.path); }));

    const auto computer = computer_places();
    REQUIRE_FALSE(computer.empty());
    CHECK(std::ranges::all_of(computer, [](const FilePlace& place) { return !place.name.empty() && place.path.is_absolute(); }));

#ifndef _WIN32
    // The file system, then the media by name.
    CHECK_EQ(computer.front().path, std::filesystem::path("/"));
    CHECK(std::is_sorted(computer.begin() + 1, computer.end(),
                         [](const FilePlace& left, const FilePlace& right) { return compare_names(left.name, right.name) < 0; }));
#endif
}
