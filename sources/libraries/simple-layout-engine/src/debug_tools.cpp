#include <sle/internal/debug_tools.hpp>

#include <imgui.h>
#include <imgui_internal.h>   // DebugIDStackTool, SetHoveredID: hovered item without a widget

#include <cstddef>

namespace sle {

namespace {

// Initial size of the ID Stack Tool, in font sizes.
constexpr float kIdStackWidth = 40.0f;
constexpr float kIdStackHeight = 24.0f;

}   // namespace

// --------------------------------------------------------------------------
void DebugTools::frame()
{
    if (!enabled_) {
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
        id_stack_shown_ = !id_stack_shown_;
    }
    if (!id_stack_shown_) {
        return;
    }

    // Initial size, then the one chosen with the mouse.
    const float font_size = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({font_size * kIdStackWidth, font_size * kIdStackHeight}, ImGuiCond_FirstUseEver);
    ImGui::ShowIDStackToolWindow(&id_stack_shown_);
}

// --------------------------------------------------------------------------
bool id_stack_tool_shown()
{
    const ImGuiContext& context = *ImGui::GetCurrentContext();

    return context.DebugIDStackTool.LastActiveFrame + 1 >= context.FrameCount;
}

// --------------------------------------------------------------------------
void hover_imgui_node(const std::string& path)
{
    if (path.empty()) {
        return;
    }

    // A level per parent segment, null-terminated: the ID Stack Tool of ImGui 1.93 shows a string given by its two ends
    // up to its null character, the rest of the path included.
    int level_count = 0;
    std::size_t start = 0;
    for (std::size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', start)) {
        ImGui::PushID(path.substr(start, slash - start).c_str());
        ++level_count;
        start = slash + 1;
    }

    // The last segment is the item.
    ImGui::SetHoveredID(ImGui::GetID(path.c_str() + start));

    for (; level_count > 0; --level_count) {
        ImGui::PopID();
    }
}

}   // namespace sle
