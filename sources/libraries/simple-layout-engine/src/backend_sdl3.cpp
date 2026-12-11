// SDL3 backend: SDL window, SDL_Renderer rendering.
#include <sle/internal/backend.hpp>

#include <SDL3/SDL.h>
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <stdexcept>

namespace sle {

namespace {

// --------------------------------------------------------------------------
[[noreturn]] void fail(const char* function)
{
    throw std::runtime_error(fmt::format("{}: {}", function, SDL_GetError()));
}

// --------------------------------------------------------------------------
// Video subsystem: counted by SDL, the host can use it too.
// --------------------------------------------------------------------------
struct SdlVideo
{
    SdlVideo()
    {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            fail("SDL_InitSubSystem");
        }
    }
    ~SdlVideo() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    SdlVideo(const SdlVideo&) = delete;
    SdlVideo& operator=(const SdlVideo&) = delete;
};

using WindowPtr = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using RendererPtr = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;

// --------------------------------------------------------------------------
// ImGui backends: initialized and shut down together.
// --------------------------------------------------------------------------
struct ImGuiOutputs
{
    ImGuiOutputs(SDL_Window& window, SDL_Renderer& renderer)
    {
        if (!ImGui_ImplSDL3_InitForSDLRenderer(&window, &renderer)) {
            throw std::runtime_error("ImGui_ImplSDL3_InitForSDLRenderer failed");
        }
        if (!ImGui_ImplSDLRenderer3_Init(&renderer)) {
            ImGui_ImplSDL3_Shutdown();
            throw std::runtime_error("ImGui_ImplSDLRenderer3_Init failed");
        }
    }
    ~ImGuiOutputs()
    {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
    }
    ImGuiOutputs(const ImGuiOutputs&) = delete;
    ImGuiOutputs& operator=(const ImGuiOutputs&) = delete;
};

// --------------------------------------------------------------------------
WindowPtr create_window(const WindowOptions& options)
{
    const float density = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    const float k = density > 0 ? density : 1.0f;
    WindowPtr window(SDL_CreateWindow(options.title.c_str(), int(float(options.width) * k), int(float(options.height) * k),
                                      SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN),
                     &SDL_DestroyWindow);
    if (!window) {
        fail("SDL_CreateWindow");
    }
    return window;
}

// --------------------------------------------------------------------------
RendererPtr create_renderer(SDL_Window& window)
{
    RendererPtr renderer(SDL_CreateRenderer(&window, nullptr), &SDL_DestroyRenderer);
    if (!renderer) {
        fail("SDL_CreateRenderer");
    }
    SDL_SetRenderVSync(renderer.get(), 1);
    return renderer;
}

// --------------------------------------------------------------------------
class Sdl3Window final : public BackendWindow
{
  public:
    explicit Sdl3Window(const WindowOptions& options)
        : window_(create_window(options)), renderer_(create_renderer(*window_)), outputs_(*window_, *renderer_)
    {
        backend_ = Backend::SDL3;
        SDL_SetWindowPosition(window_.get(), options.x.value_or(int(SDL_WINDOWPOS_CENTERED)),
                              options.y.value_or(int(SDL_WINDOWPOS_CENTERED)));
        SDL_ShowWindow(window_.get());
    }

    // ----------------------------------------------------------------------
    // Event of the queue: to ImGui in the context of the window (the ImGui backend ignores those of the other
    // windows), then close request. SDL_EVENT_QUIT closes all the windows.
    // ----------------------------------------------------------------------
    void process(const SDL_Event& event)
    {
        ImGui::SetCurrentContext(context());
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) {
            close_requested_ = true;
        }
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window_.get())) {
            close_requested_ = true;
        }
    }

    // ----------------------------------------------------------------------
    bool close_requested() const override { return close_requested_; }

    // ----------------------------------------------------------------------
    bool minimized() const override { return (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MINIMIZED) != 0; }

    // ----------------------------------------------------------------------
    float scale() const override
    {
        const float s = SDL_GetWindowDisplayScale(window_.get());
        return s > 0 ? s : 1.0f;
    }

    // ----------------------------------------------------------------------
    void new_frame() override
    {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
    }

    // ----------------------------------------------------------------------
    void render(const Color& background) override
    {
        const ImVec2 k = ImGui::GetIO().DisplayFramebufferScale;
        SDL_SetRenderScale(renderer_.get(), k.x, k.y);
        SDL_SetRenderDrawColor(renderer_.get(), background.r, background.g, background.b, 255);
        SDL_RenderClear(renderer_.get());
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_.get());
        SDL_RenderPresent(renderer_.get());
    }

  private:
    SdlVideo video_;
    WindowPtr window_;
    RendererPtr renderer_;
    ImGuiOutputs outputs_;
    bool close_requested_ = false;
};

}   // namespace

// --------------------------------------------------------------------------
std::unique_ptr<BackendWindow> open_sdl3(const WindowOptions& options)
{
    return std::make_unique<Sdl3Window>(options);
}

// --------------------------------------------------------------------------
// The queue of SDL is common to all the windows: read once, each event given to each window.
// --------------------------------------------------------------------------
void poll_sdl3(const std::span<BackendWindow* const> windows)
{
    ImGuiContext* const current = ImGui::GetCurrentContext();
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        for (BackendWindow* window : windows) {
            static_cast<Sdl3Window*>(window)->process(event);
        }
    }
    ImGui::SetCurrentContext(current);
}

}   // namespace sle
