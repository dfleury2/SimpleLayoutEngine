#pragma once

#include <demo_theme.hpp>

#include <sle/engine.hpp>

#include <filesystem>
#include <optional>
#include <vector>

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

    // Opens the dialog. `directory`, `proposed`: what it shows first.
    virtual void ask_open(const std::filesystem::path& directory) = 0;
    virtual void ask_save(const std::filesystem::path& proposed) = 0;

    // Drawing over the editor, after its own windows; nothing while the dialog is closed.
    virtual void frame(float scale) = 0;

    // Answer, given once: the path, empty if the user canceled; none while the dialog is open.
    virtual std::optional<std::filesystem::path> answer() = 0;
};

// --------------------------------------------------------------------------
// Dialog of SimpleLayout (Engine::ask_open, Engine::ask_save), in a popup of Dear ImGui over the whole display: the
// windows of the editor take neither the pointer nor the keys.
// --------------------------------------------------------------------------
class EngineFileDialog final : public FileDialog
{
  public:
    explicit EngineFileDialog(const std::vector<demo::LoadedFont>& fonts);

    void ask_open(const std::filesystem::path& directory) override;
    void ask_save(const std::filesystem::path& proposed) override;
    void frame(float scale) override;
    std::optional<std::filesystem::path> answer() override;

  private:
    sle::Engine engine_;   // its layout is empty
    bool open_ = false;
    std::filesystem::path chosen_;   // empty: canceled
};

}   // namespace editor
