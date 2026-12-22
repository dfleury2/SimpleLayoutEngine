#pragma once

#include <string>

namespace sle {

// --------------------------------------------------------------------------
// Shortcut of an engine (Engine::debug_tools), in the current ImGui context: F1 shows or hides the ID Stack Tool of
// Dear ImGui.
// --------------------------------------------------------------------------
class DebugTools
{
  public:
    void enable(const bool enabled) { enabled_ = enabled; }

    // Between ImGui::NewFrame() and ImGui::Render(): key, then the tool if it is shown.
    void frame();

  private:
    bool enabled_ = false;
    bool id_stack_shown_ = false;
};

// --------------------------------------------------------------------------
// True if the ID Stack Tool of the current ImGui context is shown, by the engine or by the host: drawn in this frame or
// in the previous one.
// --------------------------------------------------------------------------
[[nodiscard]] bool id_stack_tool_shown();

// --------------------------------------------------------------------------
// The node `path` becomes the hovered item of Dear ImGui, without behavior: one level of the ID stack per segment of
// the path ("main", "row0"…), in the current ImGui window. An empty path has no effect.
// --------------------------------------------------------------------------
void hover_imgui_node(const std::string& path);

}   // namespace sle
