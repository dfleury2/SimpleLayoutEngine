// GLFW backend: GLFW window, OpenGL 3 rendering.
#include <sle/internal/backend.hpp>

#include <GLFW/glfw3.h>   // includes the OpenGL header of the platform
#include <fmt/format.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <stdexcept>

namespace sle {

namespace {

// --------------------------------------------------------------------------
[[noreturn]] void fail(const char* function)
{
    const char* description = nullptr;
    glfwGetError(&description);
    throw std::runtime_error(fmt::format("{}: {}", function, description ? description : "unknown error"));
}

// --------------------------------------------------------------------------
// Library initialized by the first window, terminated after the last one: glfwTerminate() destroys all the
// windows. The windows are opened and closed in the main thread.
// --------------------------------------------------------------------------
struct GlfwLibrary
{
    GlfwLibrary()
    {
        if (users_ == 0 && !glfwInit()) {
            fail("glfwInit");
        }
        ++users_;
    }
    ~GlfwLibrary()
    {
        if (--users_ == 0) {
            glfwTerminate();
        }
    }
    GlfwLibrary(const GlfwLibrary&) = delete;
    GlfwLibrary& operator=(const GlfwLibrary&) = delete;

  private:
    static inline int users_ = 0;
};

using WindowPtr = std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)>;

// --------------------------------------------------------------------------
// ImGui backends: initialized and shut down together, in the OpenGL context of the window (made current by
// create_window()). The GLSL version is chosen by ImGui.
// --------------------------------------------------------------------------
struct ImGuiOutputs
{
    explicit ImGuiOutputs(GLFWwindow& window) : window_(window)
    {
        if (!ImGui_ImplGlfw_InitForOpenGL(&window, true)) {
            throw std::runtime_error("ImGui_ImplGlfw_InitForOpenGL failed");
        }
        if (!ImGui_ImplOpenGL3_Init()) {
            ImGui_ImplGlfw_Shutdown();
            throw std::runtime_error("ImGui_ImplOpenGL3_Init failed");
        }
    }
    ~ImGuiOutputs()
    {
        glfwMakeContextCurrent(&window_);   // OpenGL objects of this window
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
    }
    ImGuiOutputs(const ImGuiOutputs&) = delete;
    ImGuiOutputs& operator=(const ImGuiOutputs&) = delete;

  private:
    GLFWwindow& window_;
};

// --------------------------------------------------------------------------
WindowPtr create_window(const WindowOptions& options)
{
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);

    // Fullscreen: the current mode of the primary screen, so that its resolution does not change.
    int width = options.width;
    int height = options.height;
    GLFWmonitor* monitor = nullptr;
    if (options.fullscreen) {
        monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
        if (!mode) {
            fail("glfwGetVideoMode");
        }
        width = mode->width;
        height = mode->height;
        glfwWindowHint(GLFW_RED_BITS, mode->redBits);
        glfwWindowHint(GLFW_GREEN_BITS, mode->greenBits);
        glfwWindowHint(GLFW_BLUE_BITS, mode->blueBits);
        glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);
        glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE);   // stays displayed when another window takes the focus
    }

    WindowPtr window(glfwCreateWindow(width, height, options.title.c_str(), monitor, nullptr), &glfwDestroyWindow);
    if (!window) {
        fail("glfwCreateWindow");
    }
    if (!options.fullscreen && (options.x || options.y)) {
        int x = 0;
        int y = 0;
        glfwGetWindowPos(window.get(), &x, &y);
        glfwSetWindowPos(window.get(), options.x.value_or(x), options.y.value_or(y));
    }
    glfwMakeContextCurrent(window.get());
    glfwSwapInterval(1);
    return window;
}

// --------------------------------------------------------------------------
class GlfwWindow final : public BackendWindow
{
  public:
    explicit GlfwWindow(const WindowOptions& options) : window_(create_window(options)), outputs_(*window_) { backend_ = Backend::GLFW; }

    // ----------------------------------------------------------------------
    bool close_requested() const override { return glfwWindowShouldClose(window_.get()) != 0; }
    void refuse_close() override { glfwSetWindowShouldClose(window_.get(), GLFW_FALSE); }
    void set_title(const std::string& title) override { glfwSetWindowTitle(window_.get(), title.c_str()); }

    // ----------------------------------------------------------------------
    bool minimized() const override { return glfwGetWindowAttrib(window_.get(), GLFW_ICONIFIED) != 0; }

    // ----------------------------------------------------------------------
    float scale() const override
    {
        const float s = ImGui_ImplGlfw_GetContentScaleForWindow(window_.get());
        return s > 0 ? s : 1.0f;
    }

    // ----------------------------------------------------------------------
    void new_frame() override
    {
        glfwMakeContextCurrent(window_.get());   // each window has its own OpenGL context
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
    }

    // ----------------------------------------------------------------------
    void render(const Color& background) override
    {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_.get(), &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(float(background.r) / 255.0f, float(background.g) / 255.0f, float(background.b) / 255.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window_.get());
    }

  private:
    GlfwLibrary library_;
    WindowPtr window_;
    ImGuiOutputs outputs_;
};

// --------------------------------------------------------------------------
// Window of the host, in its OpenGL context: only the ImGui backends belong to the engine. The callbacks installed
// by ImGui call those of the host in turn.
// --------------------------------------------------------------------------
class GlfwHostWindow final : public HostWindow
{
  public:
    explicit GlfwHostWindow(GLFWwindow& window) : window_(window), outputs_(window) {}

    // ----------------------------------------------------------------------
    float scale() const override
    {
        const float density = ImGui_ImplGlfw_GetContentScaleForWindow(&window_);
        return density > 0 ? density : 1.0f;
    }

    // ----------------------------------------------------------------------
    void new_frame() override
    {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
    }

    // ----------------------------------------------------------------------
    void render() override { ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); }

  private:
    GLFWwindow& window_;
    ImGuiOutputs outputs_;
};

}   // namespace

// --------------------------------------------------------------------------
std::unique_ptr<HostWindow> attach_glfw(GLFWwindow& window)
{
    return std::make_unique<GlfwHostWindow>(window);
}

// --------------------------------------------------------------------------
std::unique_ptr<BackendWindow> open_glfw(const WindowOptions& options)
{
    return std::make_unique<GlfwWindow>(options);
}

// --------------------------------------------------------------------------
// The callbacks installed by ImGui_ImplGlfw_InitForOpenGL() pass the events of each window to its ImGui context,
// whatever the current one.
// --------------------------------------------------------------------------
void poll_glfw(std::span<BackendWindow* const>)
{
    glfwPollEvents();
}

}   // namespace sle
