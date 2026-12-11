#pragma once

#include <sle/backend.hpp>
#include <sle/color.hpp>

#include <memory>
#include <span>

struct ImGuiContext;

namespace sle {

// --------------------------------------------------------------------------
// Window of a backend and its Dear ImGui backends (platform and renderer), for the loop of Engine::run().
// Opened on construction, in the current ImGui context, which becomes its own; closed on destruction, before that
// of the context, which must then be the current one. Several windows of the same backend can be open at the same
// time, each with its own ImGui context: their events are read together by poll_events().
// --------------------------------------------------------------------------
class BackendWindow
{
  public:
    BackendWindow();
    virtual ~BackendWindow() = default;
    BackendWindow(const BackendWindow&) = delete;
    BackendWindow& operator=(const BackendWindow&) = delete;

    [[nodiscard]] Backend backend() const { return backend_; }
    [[nodiscard]] ImGuiContext* context() const { return context_; }   // current one at the opening

    [[nodiscard]] virtual bool close_requested() const = 0;   // by the user, read by poll_events()
    [[nodiscard]] virtual bool minimized() const = 0;         // nothing to draw
    [[nodiscard]] virtual float scale() const = 0;            // density: DrawOptions::scale
    virtual void new_frame() = 0;                             // before ImGui::NewFrame(), in its context
    virtual void render(const Color& background) = 0;         // after ImGui::Render(): clears, draws, presents

  protected:
    Backend backend_ = Backend::SDL3;

  private:
    ImGuiContext* context_ = nullptr;
};

// --------------------------------------------------------------------------
// Opens the window; throws std::runtime_error if it cannot be opened or if the backend is not compiled.
// --------------------------------------------------------------------------
std::unique_ptr<BackendWindow> open_backend(Backend backend, const WindowOptions& options);

// --------------------------------------------------------------------------
// Reads the pending events of `backend` and passes each one to the ImGui context of the window it is for, among
// `windows` (all of that backend); a close request is then given by close_requested(). The current ImGui context
// is unchanged.
// --------------------------------------------------------------------------
void poll_events(Backend backend, std::span<BackendWindow* const> windows);

std::unique_ptr<BackendWindow> open_sdl3(const WindowOptions& options);   // backend_sdl3.cpp
void poll_sdl3(std::span<BackendWindow* const> windows);
std::unique_ptr<BackendWindow> open_glfw(const WindowOptions& options);   // backend_glfw.cpp
void poll_glfw(std::span<BackendWindow* const> windows);

}   // namespace sle
