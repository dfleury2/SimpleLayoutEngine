#pragma once

#include <filesystem>
#include <memory>
#include <optional>

namespace editor {

// --------------------------------------------------------------------------
// Choice of a .layout file by the user, over several frames: one at a time.
// --------------------------------------------------------------------------
class FileDialog
{
  public:
    FileDialog() = default;
    virtual ~FileDialog() = default;
    FileDialog(const FileDialog&) = delete;
    FileDialog& operator=(const FileDialog&) = delete;

    // Opens the dialog; false if there is none on this computer. `directory`, `proposed`: what it shows first.
    virtual bool ask_open(const std::filesystem::path& directory) = 0;
    virtual bool ask_save(const std::filesystem::path& proposed) = 0;

    // Answer, given once: the path, empty if the user canceled; none while the dialog is open.
    virtual std::optional<std::filesystem::path> answer() = 0;
};

// --------------------------------------------------------------------------
// Dialogs of the system (portable-file-dialogs), whatever the backend of the window; on Linux, those of zenity, kdialog…
// --------------------------------------------------------------------------
class SystemFileDialog final : public FileDialog
{
  public:
    SystemFileDialog();
    ~SystemFileDialog() override;

    bool ask_open(const std::filesystem::path& directory) override;
    bool ask_save(const std::filesystem::path& proposed) override;
    std::optional<std::filesystem::path> answer() override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}   // namespace editor
