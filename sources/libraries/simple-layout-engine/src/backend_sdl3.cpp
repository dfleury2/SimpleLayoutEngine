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

    // Without a chosen display mode, a fullscreen window of SDL is borderless, in the resolution of the desktop.
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN;
    if (options.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }

    WindowPtr window(SDL_CreateWindow(options.title.c_str(), int(float(options.width) * k), int(float(options.height) * k), flags),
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
        if (!options.fullscreen) {
            SDL_SetWindowPosition(window_.get(), options.x.value_or(int(SDL_WINDOWPOS_CENTERED)),
                                  options.y.value_or(int(SDL_WINDOWPOS_CENTERED)));
        }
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
    void refuse_close() override { close_requested_ = false; }
    void set_title(const std::string& title) override { SDL_SetWindowTitle(window_.get(), title.c_str()); }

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

// --------------------------------------------------------------------------
// Window and renderer of the host: only the ImGui backends belong to the engine.
// --------------------------------------------------------------------------
class Sdl3HostWindow final : public HostWindow
{
  public:
    Sdl3HostWindow(SDL_Window& window, SDL_Renderer& renderer) : window_(window), renderer_(renderer), outputs_(window, renderer) {}

    // ----------------------------------------------------------------------
    float scale() const override
    {
        const float density = SDL_GetWindowDisplayScale(&window_);
        return density > 0 ? density : 1.0f;
    }

    // ----------------------------------------------------------------------
    void new_frame() override
    {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
    }

    // ----------------------------------------------------------------------
    void render() override { ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), &renderer_); }

    // ----------------------------------------------------------------------
    // Event given to ImGui; taken by the kind of event: keys and text by the keyboard, pointer by the mouse.
    // ----------------------------------------------------------------------
    bool process(const SDL_Event& event) override
    {
        ImGui_ImplSDL3_ProcessEvent(&event);

        const ImGuiIO& io = ImGui::GetIO();
        switch (event.type) {
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
            case SDL_EVENT_TEXT_INPUT:
            case SDL_EVENT_TEXT_EDITING:
                return io.WantCaptureKeyboard;
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
            case SDL_EVENT_MOUSE_WHEEL:
                return io.WantCaptureMouse;
            default:
                return false;
        }
    }

  private:
    SDL_Window& window_;
    SDL_Renderer& renderer_;
    ImGuiOutputs outputs_;
};

}   // namespace

// --------------------------------------------------------------------------
std::unique_ptr<HostWindow> attach_sdl3(SDL_Window& window, SDL_Renderer& renderer)
{
    return std::make_unique<Sdl3HostWindow>(window, renderer);
}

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
