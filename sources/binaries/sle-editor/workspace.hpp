#pragma once

#include "editor.hpp"
#include "file_dialog.hpp"

#include <demo_host.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace editor {

// --------------------------------------------------------------------------
// Path of a new layout in `directory`, until the user names it: neither it nor its data document exist.
// --------------------------------------------------------------------------
std::filesystem::path untitled_path(const std::filesystem::path& directory);

// --------------------------------------------------------------------------
// Layout opened in the editor, one at a time, replaced by New, Open and Save as: each one has its own host and its own
// history.
// --------------------------------------------------------------------------
class Workspace
{
  public:
    // Opens `options.input`: a new layout, without a name, if it is empty.
    Workspace(const demo::HostOptions& options, std::vector<demo::LoadedFont> fonts, std::unique_ptr<FileDialog> dialog);

    // One frame, between ImGui::NewFrame() and ImGui::Render(); `scale`: density of the display.
    void frame(float scale);

    [[nodiscard]] Editor& editor() { return session_->editor; }
    [[nodiscard]] const std::filesystem::path& file() const { return session_->options.input; }
    [[nodiscard]] std::string title() const;

    // Same as those of the editor; the window stays open while a dialog is.
    bool can_close();
    [[nodiscard]] bool closed() const { return closed_; }

  private:
    // The host and the editor refer to the options.
    struct Session
    {
        demo::HostOptions options;
        demo::Host host;
        Editor editor;

        Session(const demo::HostOptions& host_options, const std::vector<demo::LoadedFont>& fonts, bool untitled)
            : options(host_options), host(options, fonts), editor(host, options, untitled)
        {
        }
    };

    void open(const demo::HostOptions& options, bool untitled);
    void open_new(const std::filesystem::path& directory);
    void start(const FileAction& action);
    void finish(const std::filesystem::path& chosen);
    void save_as(std::filesystem::path path);
    void draw_wait() const;

    std::vector<demo::LoadedFont> fonts_;
    std::unique_ptr<FileDialog> dialog_;
    std::unique_ptr<Session> session_;
    FileAction asked_;   // waits for the answer of the dialog
    bool closed_ = false;
};

}   // namespace editor
