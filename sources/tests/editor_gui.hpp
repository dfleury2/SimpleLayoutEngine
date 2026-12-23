#pragma once

// Dear ImGui context of the tests of the editor.
#include <editor.hpp>

#include <sle/geometry.hpp>

#include <imgui.h>

#include <concepts>

namespace editor::test {

inline constexpr float kDisplayWidth = 1200;
inline constexpr float kDisplayHeight = 800;

// --------------------------------------------------------------------------
// Dear ImGui context without a window or rendering, textures declared created after each frame.
// --------------------------------------------------------------------------
class Gui
{
  public:
    Gui()
    {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {kDisplayWidth, kDisplayHeight};
        io.DeltaTime = 1.0f / 60.0f;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ~Gui() { ImGui::DestroyContext(); }
    Gui(const Gui&) = delete;
    Gui& operator=(const Gui&) = delete;

    // `window`: Editor or Workspace.
    template <class Window>
        requires requires(Window& window) { window.frame(1.0f); }
    void step(Window& window)
    {
        step([&window] { window.frame(1.0f); });
    }

    template <class Body>
        requires std::invocable<Body&>
    void step(Body&& body)
    {
        ImGui::NewFrame();
        body();
        ImGui::Render();
        for (ImTextureData* texture : *ImGui::GetDrawData()->Textures) {
            if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates) {
                texture->SetStatus(ImTextureStatus_OK);
            }
        }
    }

    // Key pressed with Ctrl, and Shift, then released.
    template <class Window>
    void shortcut(Window& window, const ImGuiKey key, const bool shift = false)
    {
        ImGuiIO& io = ImGui::GetIO();
        for (const bool down : {true, false}) {
            io.AddKeyEvent(ImGuiMod_Ctrl, down);
            io.AddKeyEvent(ImGuiMod_Shift, down && shift);
            io.AddKeyEvent(key, down);
            step(window);
        }
    }

    void click(editor::Editor& editor, const sle::Rect& rect)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(rect.x + rect.w / 2, rect.y + rect.h / 2);
        step(editor);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        step(editor);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        step(editor);
    }
};

}   // namespace editor::test
