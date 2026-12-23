// File dialog of the editor (file_dialog.hpp): that of the engine, opened over the editor and answered with the keyboard.
#include "editor_files.hpp"
#include "editor_gui.hpp"

#include <file_dialog.hpp>
#include <workspace.hpp>

#include <doctest/doctest.h>
#include <imgui.h>

#include <filesystem>
#include <memory>
#include <optional>

namespace fs = std::filesystem;
using editor::test::Files;
using editor::test::Gui;
using editor::test::options_of;

namespace {

// --------------------------------------------------------------------------
template <class Window>
void press_key(Gui& gui, Window& window, const ImGuiKey key)
{
    for (const bool down : {true, false}) {
        ImGui::GetIO().AddKeyEvent(key, down);
        gui.step(window);
    }
    gui.step(window);
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("EngineFileDialog: answer given once, empty if canceled")
{
    Files files("sle-test-editor-file-dialog");
    const fs::path directory = fs::canonical(files.write("main.layout", "Row #main {}\n").parent_path());
    Gui gui;
    editor::EngineFileDialog dialog(demo::load_fonts({}, {}));
    CHECK_FALSE(dialog.answer().has_value());

    dialog.ask_save(directory / "new.layout");
    gui.step(dialog);
    gui.step(dialog);
    CHECK_FALSE(dialog.answer().has_value());
    press_key(gui, dialog, ImGuiKey_Enter);
    CHECK_EQ(dialog.answer(), directory / "new.layout");
    CHECK_FALSE(dialog.answer().has_value());

    dialog.ask_open(directory);
    gui.step(dialog);
    press_key(gui, dialog, ImGuiKey_Escape);
    CHECK_EQ(dialog.answer(), fs::path());
    CHECK_FALSE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
}

// --------------------------------------------------------------------------
TEST_CASE("Workspace with the dialog of the engine: open another layout, the editor is inert meanwhile")
{
    Files files("sle-test-editor-file-dialog-workspace");
    const fs::path first = fs::canonical(files.write("a.layout", "Row #main {}\n"));
    const fs::path second = fs::canonical(files.write("b.layout", "Column #main {}\n"));
    Gui gui;
    const demo::HostOptions options = options_of(first);
    const auto fonts = demo::load_fonts(options, {});
    editor::Workspace workspace(options, fonts, std::make_unique<editor::EngineFileDialog>(fonts));
    gui.step(workspace);
    workspace.editor().document().select("main");
    REQUIRE_EQ(workspace.editor().document().set_property("gap", "4px"), "");
    REQUIRE(workspace.editor().document().save());
    gui.step(workspace);

    gui.shortcut(workspace, ImGuiKey_O);
    gui.step(workspace);
    gui.step(workspace);
    CHECK_FALSE(workspace.can_close());

    // The keys of the editor do nothing under the dialog.
    gui.shortcut(workspace, ImGuiKey_Z);
    CHECK_FALSE(workspace.editor().document().unsaved());

    // Folder "shared", a.layout, b.layout.
    for (int index = 0; index < 3; ++index) {
        press_key(gui, workspace, ImGuiKey_DownArrow);
    }
    press_key(gui, workspace, ImGuiKey_Enter);
    gui.step(workspace);
    CHECK_EQ(workspace.file(), second);
    CHECK(workspace.can_close());
}
