#include "workspace.hpp"

#include <sle/internal/path_text.hpp>

#include <fmt/format.h>
#include <imgui.h>

#include <optional>
#include <utility>

namespace editor {

// --------------------------------------------------------------------------
std::filesystem::path untitled_path(const std::filesystem::path& directory)
{
    std::filesystem::path path = directory / "untitled.layout";
    const auto taken = [&path] {
        std::filesystem::path data = path;
        data.replace_extension(".json");
        return std::filesystem::exists(path) || std::filesystem::exists(data);
    };
    for (int number = 2; taken(); ++number) {
        path = directory / fmt::format("untitled-{}.layout", number);
    }

    return path;
}

// --------------------------------------------------------------------------
Workspace::Workspace(const demo::HostOptions& options, std::vector<demo::LoadedFont> fonts, std::unique_ptr<FileDialog> dialog)
    : fonts_(std::move(fonts)), dialog_(std::move(dialog))
{
    demo::HostOptions opened = options;
    const bool untitled = opened.input.empty();
    if (untitled) {
        opened.input = untitled_path(std::filesystem::current_path());
    }
    open(opened, untitled);
}

// --------------------------------------------------------------------------
void Workspace::frame(const float scale)
{
    // Before the drawing: the frame must not refer to a layout that is closed.
    if (asked_.request != FileRequest::None) {
        if (const auto chosen = dialog_->answer()) {
            finish(*chosen);
        }
    }
    else {
        start(session_->editor.take_file_action());
    }

    session_->editor.frame(scale);
    draw_wait();
}

// --------------------------------------------------------------------------
std::string Workspace::title() const
{
    return fmt::format("{} - SimpleLayout editor", sle::to_utf8(file().filename()));
}

// --------------------------------------------------------------------------
bool Workspace::can_close()
{
    return asked_.request == FileRequest::None && session_->editor.can_close();
}

// --------------------------------------------------------------------------
void Workspace::open(const demo::HostOptions& options, const bool untitled)
{
    // The fonts of the previous one leave the atlas before those of the new one are added.
    session_.reset();
    session_ = std::make_unique<Session>(options, fonts_, untitled);
}

// --------------------------------------------------------------------------
// The data document and the root of the command line are those of the first layout.
// --------------------------------------------------------------------------
void Workspace::open_new(const std::filesystem::path& directory)
{
    demo::HostOptions options = session_->options;
    options.input = untitled_path(directory);
    options.data.clear();
    options.root.clear();
    open(options, true);
}

// --------------------------------------------------------------------------
void Workspace::start(const FileAction& action)
{
    const std::filesystem::path directory = std::filesystem::absolute(file()).parent_path();
    bool shown = true;
    switch (action.request) {
        case FileRequest::None:
            return;
        case FileRequest::Close:
            closed_ = true;
            return;
        case FileRequest::New:
            open_new(directory);
            return;
        case FileRequest::Open:
            shown = dialog_->ask_open(directory);
            break;
        case FileRequest::SaveAs:
            shown = dialog_->ask_save(std::filesystem::absolute(file()));
            break;
    }

    if (shown) {
        asked_ = action;
    }
    else {
        session_->editor.document().report("No file dialog here (zenity or kdialog): give the file on the command line");
    }
}

// --------------------------------------------------------------------------
// Answer of the dialog: nothing changes if it was canceled.
// --------------------------------------------------------------------------
void Workspace::finish(const std::filesystem::path& chosen)
{
    const FileAction action = std::exchange(asked_, {});
    if (chosen.empty()) {
        return;
    }
    if (action.request == FileRequest::SaveAs) {
        save_as(chosen);
        // Saved under its name: what was asked before it goes on.
        if (!session_->editor.untitled()) {
            start({.request = action.then});
        }
        return;
    }

    if (!std::filesystem::is_regular_file(chosen)) {
        session_->editor.document().report(fmt::format("{} is not a file", sle::to_utf8(chosen)));
        return;
    }
    demo::HostOptions options = session_->options;
    options.input = chosen;
    options.data.clear();
    options.root.clear();
    open(options, false);
}

// --------------------------------------------------------------------------
void Workspace::save_as(std::filesystem::path path)
{
    // The dialog only asked to replace the file with the name that was typed.
    Document& document = session_->editor.document();
    if (path.extension().empty()) {
        path += ".layout";
        if (std::filesystem::exists(path)) {
            document.report(fmt::format("{} already exists: choose it to replace it", sle::to_utf8(path.filename())));
            return;
        }
    }
    if (!document.save_as(path)) {
        return;
    }

    demo::HostOptions options = session_->options;
    options.input = path;
    open(options, false);
}

// --------------------------------------------------------------------------
// While the dialog of the system is open, the editor takes neither the pointer nor the keys.
// --------------------------------------------------------------------------
void Workspace::draw_wait() const
{
    constexpr const char* kTitle = "Choose a file";
    const bool waiting = asked_.request != FileRequest::None;
    if (waiting && !ImGui::IsPopupOpen(kTitle)) {
        ImGui::OpenPopup(kTitle);
    }
    if (ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("In the dialog that is open.");
        if (!waiting) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

}   // namespace editor
