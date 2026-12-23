#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Places of the computer shown at the left of the file dialog: folders of the user, then drives. The only part of the
// dialog that depends on the system, with the hidden files.
namespace sle {

// --------------------------------------------------------------------------
struct FilePlace
{
    std::string name;
    std::string icon;   // registered by the file dialog: "home", "folder", "drive"…
    std::filesystem::path path;
};

// --------------------------------------------------------------------------
// Folders of the user that exist: home, desktop, downloads, documents, pictures, music, videos.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<FilePlace> user_places();

// --------------------------------------------------------------------------
// Drives on Windows, without waiting for a network drive that does not answer; elsewhere the root and the mounted media.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<FilePlace> computer_places();

// --------------------------------------------------------------------------
// Folder of the variable `key` ("XDG_MUSIC_DIR") in the text of a user-dirs.dirs file, whose folders are absolute or start
// with $HOME.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::filesystem::path> xdg_directory(std::string_view text, std::string_view key,
                                                                 const std::filesystem::path& home);

// --------------------------------------------------------------------------
// Hidden attribute on Windows, name that starts with a dot elsewhere.
// --------------------------------------------------------------------------
[[nodiscard]] bool is_hidden_file(const std::filesystem::path& path);

}   // namespace sle
