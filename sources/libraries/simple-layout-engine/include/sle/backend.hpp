#pragma once

#include <functional>
#include <optional>
#include <string>

namespace sle {

// --------------------------------------------------------------------------
// Window opened by Engine::run(). A backend is only usable if it was compiled (Conan options with_sdl3 and
// with_glfw): otherwise Engine::run() fails with a message.
// --------------------------------------------------------------------------
enum class Backend {
    SDL3,   // SDL3, drawing with SDL_Renderer
    GLFW,   // GLFW, drawing with OpenGL 3
};

// --------------------------------------------------------------------------
// Window to open; size in pixels at 96 dpi, multiplied by the display density. Position of the top-left corner
// in screen coordinates of the backend; without it, the window is centered (SDL3) or placed by the system (GLFW).
// `fullscreen`: borderless, over the whole primary screen in its current resolution; size and position are then ignored.
// `can_close`: called between two frames when the user closes the window; false keeps it open, for a host that asks to
// save first. Without it, the window closes.
// --------------------------------------------------------------------------
struct WindowOptions
{
    std::string title;
    int width = 800;
    int height = 600;
    std::optional<int> x;
    std::optional<int> y;
    bool fullscreen = false;
    std::function<bool()> can_close;
};

}   // namespace sle
