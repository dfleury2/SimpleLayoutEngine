// Debugging tools (debug_tools.hpp): ID Stack Tool of Dear ImGui shown by F1, path of the node under the pointer.
#include "recording_log.hpp"

#include <sle/internal/debug_tools.hpp>

#include <sle/engine.hpp>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_internal.h>   // DebugItemPathQuery: result of the ID Stack Tool

#include <memory>
#include <string>

using namespace sle;

namespace {

// Frames needed by the ID Stack Tool to find every level of a path.
constexpr int kQueryFrames = 30;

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
        io.DisplaySize = {800, 600};
        io.DeltaTime = 1.0f / 60.0f;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ~Gui() { ImGui::DestroyContext(); }
    Gui(const Gui&) = delete;
    Gui& operator=(const Gui&) = delete;

    template <class Body>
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

    // F1 pressed, then released.
    template <class Body>
    void press_f1(Body&& body)
    {
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F1, true);
        step(body);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_F1, false);
        step(body);
    }
};

// --------------------------------------------------------------------------
bool tool_shown()
{
    const ImGuiWindow* window = ImGui::FindWindowByName("Dear ImGui ID Stack Tool");

    return window && window->Active;
}

// --------------------------------------------------------------------------
// Path found by the ID Stack Tool, without its first level (the ImGui window).
// --------------------------------------------------------------------------
std::string tool_path()
{
    const std::string path = ImGui::GetCurrentContext()->DebugItemPathQuery.ResultPathBuf.c_str();
    const std::size_t slash = path.find('/', 2);

    return slash == std::string::npos ? std::string() : path.substr(slash + 1);
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("hover_imgui_node: one level per segment, stack restored")
{
    Gui gui;
    gui.step([] {
        ImGui::PushID("main");
        ImGui::PushID("row0");
        const ImGuiID expected = ImGui::GetID("button0");
        ImGui::PopID();
        ImGui::PopID();

        const int stack_size = ImGui::GetCurrentWindowRead()->IDStack.Size;
        hover_imgui_node("");
        CHECK_EQ(ImGui::GetHoveredID(), 0);
        hover_imgui_node("main/row0/button0");
        CHECK_EQ(ImGui::GetHoveredID(), expected);
        CHECK_EQ(ImGui::GetCurrentWindowRead()->IDStack.Size, stack_size);
    });
}

// --------------------------------------------------------------------------
TEST_CASE("ID Stack Tool: shown by F1 or by the host, path of the node under the pointer, the layout stays interactive")
{
    Gui gui;
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    int clicks = 0;
    engine.on("click", [&clicks] { ++clicks; });
    REQUIRE(engine.load_text("Column #main { Row { Button { width: 100px; height: 40px; on click: click(); } Label #name { text: \"abc\"; "
                             "width: 100px; height: 40px; } } }"));

    bool in_window = false;
    bool host_tool = false;   // tool shown by the host, without the shortcut
    bool expected = true;
    const auto body = [&] {
        if (in_window) {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({800, 600});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
            ImGui::Begin("host", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBringToFrontOnFocus);
            ImGui::PopStyleVar();
        }
        engine.frame("main", {}, {.in_window = in_window});
        if (in_window) {
            ImGui::End();
        }
        if (host_tool) {
            ImGui::ShowIDStackToolWindow();
        }
    };
    ImGui::GetIO().AddMousePosEvent(50, 20);

    SUBCASE("disabled by default")
    {
        expected = false;
    }
    SUBCASE("tool shown by the host")
    {
        host_tool = true;
    }
    SUBCASE("whole display")
    {
        engine.debug_tools(true);
    }
    SUBCASE("in a window of the host")
    {
        in_window = true;
        engine.debug_tools(true);
    }

    // Tool shown, away from the button.
    gui.press_f1(body);
    REQUIRE_EQ(tool_shown(), expected);
    if (!expected) {
        CHECK_EQ(ImGui::GetCurrentContext()->HoveredIdPreviousFrame, 0);   // no node declared
    }
    else {
        ImGui::SetWindowPos("Dear ImGui ID Stack Tool", {200, 200});
        for (int frame = 0; frame < kQueryFrames; ++frame) {
            gui.step(body);
        }
        CHECK_EQ(tool_path(), "main/row0/button0");

        // A node that does not react to the pointer.
        ImGui::GetIO().AddMousePosEvent(150, 20);
        for (int frame = 0; frame < kQueryFrames; ++frame) {
            gui.step(body);
        }
        CHECK_EQ(tool_path(), "main/row0/name");

        // Click on the button, then F1 again.
        ImGui::GetIO().AddMousePosEvent(50, 20);
        gui.step(body);

        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        gui.step(body);
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        gui.step(body);
        CHECK_EQ(clicks, 1);

        gui.press_f1(body);
        CHECK_EQ(tool_shown(), host_tool);
    }
    CHECK_EQ(log->take_text(), "");
}
