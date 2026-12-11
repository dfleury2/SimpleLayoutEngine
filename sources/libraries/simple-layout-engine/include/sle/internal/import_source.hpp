#pragma once

#include <filesystem>
#include <optional>
#include <string>

// Places of the loaded files: memory tree (Engine::add_source) or disk (engine.cpp).
namespace sle {

// --------------------------------------------------------------------------
// Key of a file of the memory tree: path relative to its root, normalized, with '/'; none if `path` is empty,
// absolute or goes above the root.
// --------------------------------------------------------------------------
std::optional<std::string> memory_key(const std::filesystem::path& path);

// --------------------------------------------------------------------------
// Place of a file of the memory tree in the diagnostics: "memory:" then its key.
// --------------------------------------------------------------------------
inline std::string memory_place(const std::string& key)
{
    return "memory:" + key;
}

// --------------------------------------------------------------------------
// Place of a loaded file: in the memory tree (key) or on disk (canonical path).
// --------------------------------------------------------------------------
struct SourceLocation
{
    bool memory = false;
    std::filesystem::path path;

    // Key of the file among those already read: its memory place, or its path.
    [[nodiscard]] std::string key() const;
};

}   // namespace sle
