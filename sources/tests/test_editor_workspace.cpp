// Workspace (workspace.hpp): new layouts, files opened and saved under another name, with a dialog that answers at once.
#include "editor_files.hpp"
#include "editor_gui.hpp"

#include <workspace.hpp>

#include <doctest/doctest.h>
#include <imgui.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace fs = std::filesystem;
using editor::test::Files;
using editor::test::Gui;
using editor::test::options_of;

namespace {

// --------------------------------------------------------------------------
struct FakeDialog final : editor::FileDialog
{
    std::optional<fs::path>& chosen;   // none: still open
    int& asked;
    bool available = true;

    FakeDialog(std::optional<fs::path>& path, int& count) : chosen(path), asked(count) {}

    bool ask_open(const fs::path& /*directory*/) override { return ask(); }
    bool ask_save(const fs::path& /*proposed*/) override { return ask(); }
    std::optional<fs::path> answer() override { return std::exchange(chosen, std::nullopt); }

    bool ask()
    {
        ++asked;
        return available;
    }
};

// --------------------------------------------------------------------------
// Workspace with its dialog, whose next answer is `chosen`.
// --------------------------------------------------------------------------
struct Opened
{
    Gui gui;
    std::optional<fs::path> chosen;
    int asked = 0;
    editor::Workspace workspace;

    explicit Opened(const demo::HostOptions& options)
        : workspace(options, demo::load_fonts(options, {}), std::make_unique<FakeDialog>(chosen, asked))
    {
        steps();
    }

    editor::Document& document() { return workspace.editor().document(); }

    void steps()
    {
        constexpr int kSteps = 4;   // question asked, answer, opening, drawing
        for (int index = 0; index < kSteps; ++index) {
            gui.step(workspace);
        }
    }

    void shortcut(const ImGuiKey key, const bool shift = false)
    {
        gui.shortcut(workspace, key, shift);
        steps();
    }

    void set_gap(const std::string& value)
    {
        document().select("main");
        REQUIRE_EQ(document().set_property("gap", value), "");
        steps();
    }

    // Button of the question on the files not saved, by its rank: the keyboard goes from one to the next.
    void answer_question(const int rank)
    {
        ImGuiIO& io = ImGui::GetIO();
        const auto press = [&](const ImGuiKey key) {
            io.AddKeyEvent(key, true);
            gui.step(workspace);
            io.AddKeyEvent(key, false);
            gui.step(workspace);
        };
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        steps();
        press(ImGuiKey_LeftArrow);   // shows the focus, on the first button
        for (int index = 0; index < rank; ++index) {
            press(ImGuiKey_RightArrow);
        }
        press(ImGuiKey_Space);
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
        steps();
    }
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("untitled_path: neither a layout nor a data document is taken")
{
    Files files("sle-test-editor-workspace");
    const fs::path directory = files.write("other.layout", "").parent_path();
    CHECK_EQ(editor::untitled_path(directory).filename(), "untitled.layout");
    files.write("untitled.layout", "");
    files.write("untitled-2.json", "{}");
    CHECK_EQ(editor::untitled_path(directory).filename(), "untitled-3.layout");
}

// --------------------------------------------------------------------------
TEST_CASE("Workspace: file that does not exist, written by the first save")
{
    Files files("sle-test-editor-workspace");
    const fs::path directory = files.write("other.layout", "").parent_path();
    Opened opened(options_of(directory / "new.layout"));
    CHECK(opened.document().drawable());
    CHECK(opened.document().is_new());
    CHECK_FALSE(opened.document().unsaved());
    CHECK_FALSE(fs::exists(directory / "new.layout"));

    // An edit undone is still a new file.
    opened.set_gap("4px");
    opened.document().undo();
    opened.steps();
    CHECK(opened.document().drawable());
    CHECK(opened.document().is_new());

    opened.shortcut(ImGuiKey_S);
    CHECK_EQ(opened.asked, 0);
    CHECK_FALSE(opened.document().is_new());
    CHECK_EQ(files.read("new.layout"), "Column #main {\n}\n");
    CHECK(opened.workspace.can_close());
}

// --------------------------------------------------------------------------
TEST_CASE("Document: new file written by another program before the first save, not overwritten")
{
    Files files("sle-test-editor-workspace");
    const fs::path directory = files.write("other.layout", "").parent_path();
    Opened opened(options_of(directory / "new.layout"));
    opened.set_gap("4px");
    files.write("new.layout", "Row #main {}\n");
    CHECK_FALSE(opened.document().save());
    CHECK_FALSE(opened.document().message().empty());
    CHECK_EQ(files.read("new.layout"), "Row #main {}\n");
    CHECK_EQ(opened.document().sources()[0].text(), "Row #main {}\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Workspace: New, whose first save asks a name, then Open")
{
    Files files("sle-test-editor-workspace");
    const fs::path layout = files.write("main.layout", "Column #main {}\n");
    const fs::path directory = layout.parent_path();
    Opened opened(options_of(layout));
    CHECK_EQ(opened.workspace.title(), "main.layout - SimpleLayout editor");

    opened.shortcut(ImGuiKey_N);
    CHECK(opened.workspace.editor().untitled());
    CHECK_EQ(opened.workspace.title(), "untitled.layout - SimpleLayout editor");
    CHECK_FALSE(opened.document().history().can_undo());
    opened.set_gap("4px");

    // Canceled: nothing changes.
    opened.chosen = fs::path();
    opened.shortcut(ImGuiKey_S);
    CHECK_EQ(opened.asked, 1);
    CHECK(opened.document().unsaved());

    // The extension is added; a file that exists is then not replaced without a question.
    opened.chosen = directory / "main";
    opened.shortcut(ImGuiKey_S);
    CHECK(opened.workspace.editor().untitled());
    CHECK_EQ(files.read("main.layout"), "Column #main {}\n");
    opened.chosen = directory / "named";
    opened.shortcut(ImGuiKey_S);
    CHECK_FALSE(opened.workspace.editor().untitled());
    CHECK_FALSE(opened.document().unsaved());
    CHECK_EQ(opened.workspace.file().filename(), "named.layout");
    CHECK_EQ(files.read("named.layout"), "Column #main {\n    gap: 4px;\n}\n");
    CHECK_FALSE(fs::exists(directory / "untitled.layout"));

    // Name with an accent, in UTF-8 in the title.
    opened.chosen = directory / fs::path(u8"\u00e9cran.layout");
    opened.shortcut(ImGuiKey_S, true);
    CHECK_EQ(opened.workspace.title(), "\xc3\xa9"
                                       "cran.layout - SimpleLayout editor");
    CHECK_EQ(opened.document().sources()[0].name(), "\xc3\xa9"
                                                    "cran.layout");
    CHECK(opened.document().drawable());

    // Another file, then one that does not exist.
    opened.chosen = layout;
    opened.shortcut(ImGuiKey_O);
    CHECK_EQ(opened.workspace.file(), layout);
    CHECK(opened.document().drawable());
    opened.chosen = directory / "missing.layout";
    opened.shortcut(ImGuiKey_O);
    CHECK_EQ(opened.workspace.file(), layout);
    CHECK_FALSE(opened.document().message().empty());
}

// --------------------------------------------------------------------------
TEST_CASE("Workspace: edits not saved, question before another file")
{
    Files files("sle-test-editor-workspace");
    const fs::path layout = files.write("main.layout", "Column #main {}\n");
    const fs::path other = files.write("other.layout", "Row #main {}\n");
    Opened opened(options_of(layout));
    opened.set_gap("4px");

    // Cancel, then given up, then saved.
    opened.shortcut(ImGuiKey_O);
    CHECK_EQ(opened.asked, 0);
    opened.answer_question(2);
    CHECK_EQ(opened.asked, 0);
    CHECK(opened.document().unsaved());
    opened.chosen = other;
    opened.shortcut(ImGuiKey_O);
    opened.answer_question(1);
    CHECK_EQ(opened.workspace.file(), other);
    CHECK_EQ(files.read("main.layout"), "Column #main {}\n");
    opened.set_gap("8px");
    opened.shortcut(ImGuiKey_N);
    opened.answer_question(0);
    CHECK(opened.workspace.editor().untitled());
    CHECK_EQ(files.read("other.layout"), "Row #main { gap: 8px; }\n");

    // A new layout is named, then the window closes; it stays open while the dialog is.
    opened.set_gap("2px");
    CHECK_FALSE(opened.workspace.can_close());
    opened.answer_question(0);
    CHECK_EQ(opened.asked, 2);
    CHECK_FALSE(opened.workspace.can_close());
    CHECK_FALSE(opened.workspace.closed());
    opened.chosen = layout.parent_path() / "last.layout";
    opened.steps();
    CHECK(opened.workspace.closed());
    CHECK_EQ(files.read("last.layout"), "Column #main {\n    gap: 2px;\n}\n");
}

// --------------------------------------------------------------------------
TEST_CASE("Workspace: Save as, with the data and without changing the first file")
{
    Files files("sle-test-editor-workspace");
    const std::string text = "import \"shared/common.layout\";\nColumn #main { Label { text: $title; } Row #bar; }\n";
    const fs::path layout = files.write("main.layout", text);
    files.write("main.json", "{ \"title\": \"a\" }\n");
    files.write("shared/common.layout", "Row #bar {}\n");
    const fs::path directory = layout.parent_path();
    Opened opened(options_of(layout));
    REQUIRE(opened.document().drawable());
    REQUIRE_EQ(opened.document().set_data("{ \"title\": \"b\" }\n", "data"), "");
    opened.set_gap("4px");
    opened.document().select("main/bar");
    REQUIRE_EQ(opened.document().set_property("gap", "6px"), "");
    opened.steps();

    // The data of another layout is not replaced: nothing is written.
    files.write("taken.json", "{}");
    opened.chosen = directory / "taken.layout";
    opened.shortcut(ImGuiKey_S, true);
    CHECK_EQ(opened.workspace.file(), layout);
    CHECK_FALSE(opened.document().message().empty());
    CHECK_FALSE(fs::exists(directory / "taken.layout"));
    CHECK_EQ(files.read("shared/common.layout"), "Row #bar {}\n");

    opened.chosen = directory / "copy.layout";
    opened.shortcut(ImGuiKey_S, true);
    CHECK_EQ(opened.workspace.file().filename(), "copy.layout");
    CHECK(opened.document().drawable());
    CHECK_FALSE(opened.document().unsaved());
    CHECK_EQ(files.read("main.layout"), text);
    CHECK_EQ(files.read("main.json"), "{ \"title\": \"a\" }\n");
    CHECK_NE(files.read("copy.layout"), text);
    CHECK_EQ(files.read("copy.json"), "{ \"title\": \"b\" }\n");
    CHECK_EQ(files.read("shared/common.layout"), "Row #bar { gap: 6px; }\n");
}
