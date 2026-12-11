#include <sle/internal/backend.hpp>

#include <imgui.h>

#include <stdexcept>

namespace sle {

// --------------------------------------------------------------------------
BackendWindow::BackendWindow() : context_(ImGui::GetCurrentContext())
{
}

// --------------------------------------------------------------------------
std::unique_ptr<BackendWindow> open_backend(const Backend backend, [[maybe_unused]] const WindowOptions& options)
{
    switch (backend) {
        case Backend::SDL3:
#ifdef SIMPLE_LAYOUT_WITH_SDL3
            return open_sdl3(options);
#else
            throw std::runtime_error("SDL3 backend not built (Conan option with_sdl3)");
#endif
        case Backend::GLFW:
#ifdef SIMPLE_LAYOUT_WITH_GLFW
            return open_glfw(options);
#else
            throw std::runtime_error("GLFW backend not built (Conan option with_glfw)");
#endif
    }
    throw std::runtime_error("unknown backend");
}

// --------------------------------------------------------------------------
void poll_events(const Backend backend, [[maybe_unused]] const std::span<BackendWindow* const> windows)
{
    switch (backend) {
        case Backend::SDL3:
#ifdef SIMPLE_LAYOUT_WITH_SDL3
            poll_sdl3(windows);
#endif
            return;
        case Backend::GLFW:
#ifdef SIMPLE_LAYOUT_WITH_GLFW
            poll_glfw(windows);
#endif
            return;
    }
}

}   // namespace sle
