#include "file_dialog.hpp"

#include <sle/internal/path_text.hpp>

#include <imgui.h>

#include <stdexcept>
#include <string>
#include <utility>

namespace editor {

namespace {

// --------------------------------------------------------------------------
sle::FileDialogOptions dialog_options(std::string title, const std::filesystem::path& directory, std::string file_name)
{
    return {
        .title = std::move(title),
        .directory = directory,
        .file_name = std::move(file_name),
        .filters =
            {
                {.name = "SimpleLayout files (*.layout)", .extensions = {".layout"}},
                {.name = "All files", .extensions = {}},
            },
    };
}

}   // namespace

// --------------------------------------------------------------------------
EngineFileDialog::EngineFileDialog(const std::vector<demo::LoadedFont>& fonts) : engine_(demo::colors())
{
    demo::register_theme(engine_, fonts);
    if (!engine_.load_text("Row #main {}")) {
        throw std::logic_error("layout under the file dialog rejected");
    }
}

// --------------------------------------------------------------------------
void EngineFileDialog::ask_open(const std::filesystem::path& directory)
{
    open_ = true;
    chosen_.clear();
    engine_.ask_open(dialog_options("Open a layout", directory, {}), [this](const std::filesystem::path& path) { chosen_ = path; });
}

// --------------------------------------------------------------------------
void EngineFileDialog::ask_save(const std::filesystem::path& proposed)
{
    open_ = true;
    chosen_.clear();
    engine_.ask_save(dialog_options("Save the layout as", proposed.parent_path(), sle::to_utf8(proposed.filename())),
                     [this](const std::filesystem::path& path) { chosen_ = path; });
}

// --------------------------------------------------------------------------
void EngineFileDialog::frame(const float scale)
{
    // Opened again if ImGui closed the popup, when the window loses the focus for example.
    constexpr const char* kPopup = "##file_dialog";
    if (engine_.asking_file() && !ImGui::IsPopupOpen(kPopup)) {
        ImGui::OpenPopup(kPopup);
    }

    // Transparent popup over the whole display: the dialog dims the editor itself.
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0);
    const bool shown = ImGui::BeginPopup(kPopup, kFlags);
    ImGui::PopStyleVar(2);
    if (!shown) {
        return;
    }

    if (engine_.asking_file()) {
        sle::FrameOptions options;
        options.draw.scale = scale;
        options.in_window = true;
        engine_.frame({}, {}, options);
    }
    if (!engine_.asking_file()) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// --------------------------------------------------------------------------
std::optional<std::filesystem::path> EngineFileDialog::answer()
{
    if (!open_ || engine_.asking_file()) {
        return std::nullopt;
    }
    open_ = false;

    return std::exchange(chosen_, {});
}

}   // namespace editor
