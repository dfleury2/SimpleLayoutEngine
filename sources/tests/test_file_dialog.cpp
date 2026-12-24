// File dialog of the engine (file_dialog.hpp, Engine::ask_open, Engine::ask_save): rows given to the layout, then the
// whole dialog with the pointer and the keyboard, in a Dear ImGui context without a window.
#include <sle/internal/file_dialog.hpp>

#include "recording_log.hpp"
#include "temporary_directory.hpp"

#include <sle/engine.hpp>
#include <sle/painter_svg.hpp>

#include <doctest/doctest.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sle;
using sle::test::TemporaryDirectory;

namespace {

constexpr float kWidth = 1000;
constexpr float kHeight = 700;

// --------------------------------------------------------------------------
FileDialogOptions options_in(const TemporaryDirectory& directory, const std::string& name = {})
{
    return {
        .title = {},
        .directory = directory.path(),
        .file_name = name,
        .filters = {},
    };
}

// --------------------------------------------------------------------------
// Dialog alone, drawn to SVG: its texts and the rectangles of its nodes.
// --------------------------------------------------------------------------
struct Drawn
{
    std::string svg;
    std::vector<LayoutBox> boxes;
};

// --------------------------------------------------------------------------
Drawn draw(FileDialog& dialog)
{
    std::ostringstream out;
    SvgPainter painter(out, {kWidth, kHeight}, {});
    Engine& engine = dialog.engine();
    engine.draw({}, {0, 0, kWidth, kHeight}, dialog.data(0, kHeight), painter);
    painter.finish();

    return {
        .svg = out.str(),
        .boxes = {engine.boxes().begin(), engine.boxes().end()},
    };
}

// --------------------------------------------------------------------------
// Host with a button that covers its window, in a Dear ImGui context without a window.
// --------------------------------------------------------------------------
class Gui
{
  public:
    Gui()
    {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {kWidth, kHeight};
        io.DeltaTime = 1.0f / 60.0f;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

        engine.on("click", [this] { ++clicks; });
        REQUIRE(engine.load_text("Button #main { on click: click(); }"));
    }
    ~Gui() { ImGui::DestroyContext(); }
    Gui(const Gui&) = delete;
    Gui& operator=(const Gui&) = delete;

    void step(const int count = 1)
    {
        for (int index = 0; index < count; ++index) {
            ImGui::NewFrame();
            engine.frame();
            ImGui::Render();
            for (ImTextureData* texture : *ImGui::GetDrawData()->Textures) {
                if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates) {
                    texture->SetStatus(ImTextureStatus_OK);
                }
            }
            CHECK_EQ(log->take_text(), "");   // of the engine and of its dialog
        }
    }

    void press_key(const ImGuiKey key)
    {
        ImGui::GetIO().AddKeyEvent(key, true);
        step();
        ImGui::GetIO().AddKeyEvent(key, false);
        step();
    }

    void click(const Vec2 point, const int count = 1)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(point.x, point.y);
        step();
        for (int index = 0; index < count; ++index) {
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
            step();
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
            step();
        }
    }

    void ask_open(const FileDialogOptions& options)
    {
        engine.ask_open(options, [this](const std::filesystem::path& path) { chosen.push_back(path); });
        step(2);
    }
    void ask_save(const FileDialogOptions& options)
    {
        engine.ask_save(options, [this](const std::filesystem::path& path) { chosen.push_back(path); });
        step(2);
    }

    std::shared_ptr<test::RecordingLog> log = std::make_shared<test::RecordingLog>();
    Engine engine{{}, log};
    int clicks = 0;
    std::vector<std::filesystem::path> chosen;
};

// --------------------------------------------------------------------------
// Center of the node of the dialog whose path ends with `end`, `position` being the one among them. The boxes of the dialog
// drawn by Engine::frame() are not public: the same dialog is laid out apart, in the same area.
// --------------------------------------------------------------------------
Vec2 center_of(const FileDialogMode mode, const FileDialogOptions& options, const std::string& type, const std::size_t position)
{
    FileDialog dialog(mode, options, {.user = user_places(), .computer = computer_places()}, {});
    dialog.load();
    std::size_t index = 0;
    for (const LayoutBox& box : draw(dialog).boxes) {
        if (box.type == type && box.path.find("/list/") != std::string::npos && index++ == position) {
            return {
                .x = box.rect.x + box.rect.w / 2,
                .y = box.rect.y + box.rect.h / 2,
            };
        }
    }
    FAIL("node not found in the list");

    return {};
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("rows_around: visible rows and their margins")
{
    CHECK_EQ(rows_around(0, 10 * kFileRowHeight, 5), RowRange{0, 5});
    CHECK_EQ(rows_around(0, 10 * kFileRowHeight, 1000), RowRange{0, 11 + kFileRowMargin});
    CHECK_EQ(rows_around(100 * kFileRowHeight, 10 * kFileRowHeight, 1000), RowRange{100 - kFileRowMargin, 111 + kFileRowMargin});
    // Scrolled beyond the end of a list that is now shorter.
    CHECK_EQ(rows_around(100 * kFileRowHeight, 10 * kFileRowHeight, 5), RowRange{5, 5});
    CHECK_EQ(rows_around(0, 0, 0), RowRange{0, 0});
}

// --------------------------------------------------------------------------
TEST_CASE("reveal_row: moves as little as possible")
{
    const float height = 10 * kFileRowHeight;
    CHECK_EQ(reveal_row(3, 0, height), 0);
    CHECK_EQ(reveal_row(10, 0, height), kFileRowHeight);
    CHECK_EQ(reveal_row(3, 5 * kFileRowHeight, height), 3 * kFileRowHeight);
}

// --------------------------------------------------------------------------
TEST_CASE("first_step_shown: last steps of a long path, one at least")
{
    CHECK_EQ(first_step_shown({"C:", "a", "b"}, 20), 0);
    CHECK_EQ(first_step_shown({"C:", "aaaaaaaa", "bbbbbbbb"}, 20), 2);
    CHECK_EQ(first_step_shown({"C:", "a very long name"}, 5), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("layout of the dialog: loaded and drawn without a diagnostic")
{
    const TemporaryDirectory directory;
    directory.add_directory("folder");
    directory.add_file("notes.txt", "12345");

    for (const FileDialogMode mode : {FileDialogMode::Open, FileDialogMode::Save}) {
        FileDialog dialog(mode, options_in(directory), {.user = user_places(), .computer = computer_places()}, {});
        const auto log = std::make_shared<test::RecordingLog>();
        dialog.engine().log_reporter(log);
        dialog.load();
        const Drawn drawn = draw(dialog);
        CHECK_EQ(log->take_text(), "");
        CHECK_NE(drawn.svg.find("notes.txt"), std::string::npos);
        CHECK_NE(drawn.svg.find("TXT file"), std::string::npos);
        CHECK_NE(drawn.svg.find(mode == FileDialogMode::Open ? "Open" : "Save as"), std::string::npos);

        // Question on the file to replace.
        if (mode == FileDialogMode::Save) {
            dialog.browser().type_name("notes.txt");
            dialog.browser().accept();
            const Drawn question = draw(dialog);
            CHECK_EQ(log->take_text(), "");
            CHECK_NE(question.svg.find("already exists"), std::string::npos);
        }
    }
}

// --------------------------------------------------------------------------
TEST_CASE("large directory: only the rows around the visible ones are drawn")
{
    constexpr int kFiles = 500;
    const TemporaryDirectory directory;
    for (int index = 0; index < kFiles; ++index) {
        directory.add_file("file " + std::to_string(index));
    }
    FileDialog dialog(FileDialogMode::Open, options_in(directory), {}, {});
    dialog.load();

    const float height = 10 * kFileRowHeight;
    (void)dialog.data(0, height);   // the first call shows the list from its start
    const nlohmann::json& data = dialog.data(200 * kFileRowHeight, height);
    CHECK_EQ(data["entries"].size(), 11 + 2 * kFileRowMargin);
    const float rows = float(data["entries"].size()) * kFileRowHeight;
    CHECK_EQ(data["above"].get<float>() + rows + data["below"].get<float>(), doctest::Approx(kFiles * kFileRowHeight));
    CHECK_EQ(data["entries"][0]["index"], 200 - kFileRowMargin);
}

// --------------------------------------------------------------------------
TEST_CASE("ask_open: the layout of the host is inert, Escape cancels, not the backdrop")
{
    const TemporaryDirectory directory;
    Gui gui;
    gui.step();
    CHECK_FALSE(gui.engine.captures_keyboard());

    gui.ask_open(options_in(directory));
    CHECK(gui.engine.asking_file());
    CHECK(gui.engine.captures_keyboard());
    gui.click({2, 2});
    CHECK(gui.engine.asking_file());
    CHECK_EQ(gui.clicks, 0);

    gui.press_key(ImGuiKey_Escape);
    CHECK_FALSE(gui.engine.asking_file());
    CHECK(gui.chosen.empty());
    gui.click({2, 2});
    CHECK_EQ(gui.clicks, 1);
}

// --------------------------------------------------------------------------
TEST_CASE("ask_open: double click on a folder, then on a file")
{
    const TemporaryDirectory directory;
    directory.add_directory("folder");
    directory.add_file(std::filesystem::path("folder") / "a.txt");
    directory.add_file(std::filesystem::path("folder") / "b.txt");
    const FileDialogOptions options = options_in(directory);
    Gui gui;
    gui.ask_open(options);

    // The release of the double click on the folder selects nothing in it: Enter does not choose a file.
    const Vec2 first = center_of(FileDialogMode::Open, options, "Row", 0);
    gui.click(first, 2);
    CHECK(gui.engine.asking_file());
    CHECK(gui.chosen.empty());
    gui.press_key(ImGuiKey_Enter);
    CHECK(gui.engine.asking_file());

    ImGui::GetIO().DeltaTime = 1;   // not a triple click
    gui.step(2);
    ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
    gui.click(first, 2);
    CHECK_FALSE(gui.engine.asking_file());
    REQUIRE_EQ(gui.chosen.size(), 1);
    CHECK_EQ(gui.chosen[0], directory.path() / "folder" / "a.txt");
    CHECK_EQ(gui.clicks, 0);
}

// --------------------------------------------------------------------------
TEST_CASE("ask_open: arrows, Enter, Backspace")
{
    const TemporaryDirectory directory;
    directory.add_directory("folder");
    directory.add_file("a.txt");
    directory.add_file("b.txt");
    Gui gui;
    gui.ask_open(options_in(directory));

    // Folder opened, then its parent again.
    gui.press_key(ImGuiKey_DownArrow);
    gui.press_key(ImGuiKey_Enter);
    gui.press_key(ImGuiKey_Backspace);
    CHECK(gui.engine.asking_file());

    // Third row, then the one above.
    for (int index = 0; index < 5; ++index) {
        gui.press_key(ImGuiKey_DownArrow);
    }
    gui.press_key(ImGuiKey_UpArrow);
    gui.press_key(ImGuiKey_Enter);
    REQUIRE_EQ(gui.chosen.size(), 1);
    CHECK_EQ(gui.chosen[0], directory.path() / "a.txt");
}

// --------------------------------------------------------------------------
TEST_CASE("ask_save: proposed name, question before a file is replaced")
{
    const TemporaryDirectory directory;
    directory.add_file("old.txt");
    Gui gui;
    gui.ask_save(options_in(directory, "new.txt"));
    gui.press_key(ImGuiKey_Enter);
    REQUIRE_EQ(gui.chosen.size(), 1);
    CHECK_EQ(gui.chosen[0], directory.path() / "new.txt");

    // Enter does not answer the question; Escape closes it, then the dialog.
    gui.ask_save(options_in(directory, "old.txt"));
    gui.press_key(ImGuiKey_Enter);
    gui.press_key(ImGuiKey_Enter);
    CHECK(gui.engine.asking_file());
    gui.press_key(ImGuiKey_Escape);
    CHECK(gui.engine.asking_file());
    gui.press_key(ImGuiKey_Escape);
    CHECK_FALSE(gui.engine.asking_file());
    CHECK_EQ(gui.chosen.size(), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("ask_open: another dialog asked by on_chosen")
{
    const TemporaryDirectory directory;
    directory.add_file("a.txt");
    Gui gui;
    gui.engine.ask_open(options_in(directory, "a.txt"), [&](const std::filesystem::path& path) {
        gui.engine.ask_save(options_in(directory, "b.txt"), [&, path](const std::filesystem::path& saved) { gui.chosen = {path, saved}; });
    });
    gui.step(2);
    gui.press_key(ImGuiKey_Enter);
    CHECK(gui.engine.asking_file());
    gui.press_key(ImGuiKey_Enter);
    CHECK_FALSE(gui.engine.asking_file());
    CHECK_EQ(gui.chosen, std::vector{directory.path() / "a.txt", directory.path() / "b.txt"});
}
