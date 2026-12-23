#pragma once

#include <filesystem>
#include <string>
#include <string_view>

// Paths written in UTF-8, the encoding of the layouts, of the diagnostics and of Dear ImGui. On Windows, the conversions
// of std::filesystem::path from and to std::string use the code page of the system instead.
namespace sle {

// --------------------------------------------------------------------------
// Text of a path, with the separators of the system, or with '/'.
// --------------------------------------------------------------------------
[[nodiscard]] std::string to_utf8(const std::filesystem::path& path);
[[nodiscard]] std::string to_generic_utf8(const std::filesystem::path& path);

// --------------------------------------------------------------------------
// Path written in a layout or given as a text; never fails: on Windows, an invalid character becomes U+FFFD.
// --------------------------------------------------------------------------
[[nodiscard]] std::filesystem::path path_from_utf8(std::string_view text);

}   // namespace sle
