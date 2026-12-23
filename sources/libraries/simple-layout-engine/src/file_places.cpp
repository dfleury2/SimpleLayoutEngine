#include <sle/internal/file_browser.hpp>
#include <sle/internal/file_places.hpp>
#include <sle/internal/path_text.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <objbase.h>   // CoTaskMemFree
#include <shlobj.h>    // SHGetKnownFolderPath
#include <winnetwk.h>
#endif

namespace sle {

namespace {

// --------------------------------------------------------------------------
void add_directory(std::vector<FilePlace>& places, FilePlace place)
{
    std::error_code error;
    if (std::filesystem::is_directory(place.path, error)) {
        places.push_back(std::move(place));
    }
}

#ifdef _WIN32

// --------------------------------------------------------------------------
std::filesystem::path known_folder(const KNOWNFOLDERID& id)
{
    PWSTR text = nullptr;
    const HRESULT result = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &text);
    const std::filesystem::path path = SUCCEEDED(result) ? std::filesystem::path(text) : std::filesystem::path();
    CoTaskMemFree(text);

    return path;
}

// --------------------------------------------------------------------------
// Name of a drive, `letter` being "C:". The label of the volume is only asked to a fixed disk: a network drive that is
// disconnected, or an empty reader, would block the window.
// --------------------------------------------------------------------------
std::string drive_name(const std::wstring& letter)
{
    const std::wstring root = letter + L"\\";
    const std::string drive = to_utf8(letter);

    switch (GetDriveTypeW(root.c_str())) {
        case DRIVE_REMOTE: {
            // Share of the drive, known without the network: "\\server\share".
            wchar_t share[MAX_PATH] = {};
            DWORD length = MAX_PATH;
            if (WNetGetConnectionW(letter.c_str(), share, &length) != NO_ERROR) {
                return fmt::format("Network drive ({})", drive);
            }
            const std::filesystem::path path(share);
            const std::string name = to_utf8(path.relative_path());
            const std::string server = to_utf8(path.root_name());
            return name.empty() ? fmt::format("{} ({})", server, drive) : fmt::format("{} ({}) ({})", name, server, drive);
        }
        case DRIVE_CDROM:
            return fmt::format("CD drive ({})", drive);
        case DRIVE_REMOVABLE:
            return fmt::format("Removable disk ({})", drive);
        default: {
            wchar_t label[MAX_PATH + 1] = {};
            const BOOL read = GetVolumeInformationW(root.c_str(), label, MAX_PATH + 1, nullptr, nullptr, nullptr, nullptr, 0);
            const std::string name = read && label[0] ? to_utf8(label) : "Local disk";
            return fmt::format("{} ({})", name, drive);
        }
    }
}

#else

// --------------------------------------------------------------------------
std::filesystem::path environment_path(const char* name)
{
    const char* value = std::getenv(name);

    return value ? std::filesystem::path(value) : std::filesystem::path();
}

#endif

}   // namespace

// --------------------------------------------------------------------------
std::vector<FilePlace> user_places()
{
    std::vector<FilePlace> places;

#ifdef _WIN32
    const auto add = [&](const char* name, const char* icon, const KNOWNFOLDERID& id) {
        add_directory(places, {
                                  .name = name,
                                  .icon = icon,
                                  .path = known_folder(id),
                              });
    };
    add("Home", "home", FOLDERID_Profile);
    add("Desktop", "desktop", FOLDERID_Desktop);
    add("Downloads", "download", FOLDERID_Downloads);
    add("Documents", "document", FOLDERID_Documents);
    add("Pictures", "picture", FOLDERID_Pictures);
    add("Music", "music", FOLDERID_Music);
    add("Videos", "video", FOLDERID_Videos);
#else
    // Folders of the desktop environment, whose names are often translated.
    const std::filesystem::path home = environment_path("HOME");
    const std::filesystem::path written_config = environment_path("XDG_CONFIG_HOME");
    const std::filesystem::path config = written_config.empty() ? home / ".config" : written_config;
    std::ifstream in(config / "user-dirs.dirs");
    const std::string directories((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    const auto add = [&](const char* name, const char* icon, const char* key) {
        add_directory(places, {
                                  .name = name,
                                  .icon = icon,
                                  .path = xdg_directory(directories, key, home).value_or(home / name),
                              });
    };
    add_directory(places, {
                              .name = "Home",
                              .icon = "home",
                              .path = home,
                          });
    add("Desktop", "desktop", "XDG_DESKTOP_DIR");
    add("Downloads", "download", "XDG_DOWNLOAD_DIR");
    add("Documents", "document", "XDG_DOCUMENTS_DIR");
    add("Pictures", "picture", "XDG_PICTURES_DIR");
    add("Music", "music", "XDG_MUSIC_DIR");
    add("Videos", "video", "XDG_VIDEOS_DIR");
#endif

    return places;
}

// --------------------------------------------------------------------------
std::vector<FilePlace> computer_places()
{
    std::vector<FilePlace> places;

#ifdef _WIN32
    // One bit per letter, from A.
    constexpr int kLetters = 26;
    const DWORD drives = GetLogicalDrives();
    for (int index = 0; index < kLetters; ++index) {
        if ((drives & (DWORD{1} << index)) == 0) {
            continue;
        }
        const std::wstring letter = {static_cast<wchar_t>(L'A' + index), L':'};
        places.push_back({
            .name = drive_name(letter),
            .icon = "drive",
            .path = letter + L"\\",
        });
    }
#else
    places.push_back({
        .name = "File system",
        .icon = "drive",
        .path = "/",
    });

    // Folders in which the desktops mount the media.
    const std::filesystem::path user = environment_path("USER");
    for (const std::filesystem::path& mounts : {"/media" / user, "/run/media" / user, std::filesystem::path("/mnt")}) {
        std::error_code error;
        for (std::filesystem::directory_iterator it(mounts, error), end; !error && it != end; it.increment(error)) {
            add_directory(places, {
                                      .name = to_utf8(it->path().filename()),
                                      .icon = "drive",
                                      .path = it->path(),
                                  });
        }
    }

    // By name, after the file system: a directory is read in any order.
    std::sort(places.begin() + 1, places.end(),
              [](const FilePlace& left, const FilePlace& right) { return compare_names(left.name, right.name) < 0; });
#endif

    return places;
}

// --------------------------------------------------------------------------
std::optional<std::filesystem::path> xdg_directory(const std::string_view text, const std::string_view key,
                                                   const std::filesystem::path& home)
{
    // Line KEY="value", not a comment.
    const std::string start = fmt::format("{}=\"", key);
    std::size_t at = text.find(start);
    while (at != std::string_view::npos && at > 0 && text[at - 1] != '\n') {
        at = text.find(start, at + 1);
    }
    if (at == std::string_view::npos) {
        return std::nullopt;
    }
    const std::size_t first = at + start.size();
    const std::size_t last = text.find('"', first);
    if (last == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view value = text.substr(first, last - first);

    // Relative to the home folder.
    constexpr std::string_view kHome = "$HOME";
    if (value.starts_with(kHome)) {
        const std::size_t name = value.find_first_not_of('/', kHome.size());
        return name == std::string_view::npos ? home : home / path_from_utf8(value.substr(name));
    }

    return path_from_utf8(value);
}

// --------------------------------------------------------------------------
bool is_hidden_file(const std::filesystem::path& path)
{
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(path.c_str());

    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_HIDDEN) != 0;
#else
    return path.filename().native().starts_with('.');
#endif
}

}   // namespace sle
