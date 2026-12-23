#pragma once

#include <filesystem>
#include <string>
#include <vector>

// Dialog box that chooses a file to open or to save: Engine::ask_open(), Engine::ask_save().
namespace sle {

// --------------------------------------------------------------------------
// Files shown together, chosen in the list next to the name of the file. The extensions start with a dot (".png") and are
// compared without case; none: all the files.
// --------------------------------------------------------------------------
struct FileFilter
{
    std::string name;
    std::vector<std::string> extensions;
};

// --------------------------------------------------------------------------
// What the dialog box shows first. The texts are in UTF-8.
// --------------------------------------------------------------------------
struct FileDialogOptions
{
    std::string title;                 // empty: "Open" or "Save as"
    std::filesystem::path directory;   // empty, or not a directory: the current one
    std::string file_name;             // proposed name
    std::vector<FileFilter> filters;   // the first one is chosen at first; none: all the files
};

}   // namespace sle
