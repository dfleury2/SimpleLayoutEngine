// SimpleLayout: parsing, checks on loading, flex, components, conditions and repetitions.
#include "recording_log.hpp"

#include <sle/engine.hpp>
#include <sle/internal/path_text.hpp>
#include <sle/internal/widget_type.hpp>

#include <doctest/doctest.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace sle;

namespace {

// --------------------------------------------------------------------------
// Painter that records the drawn texts and paths.
// --------------------------------------------------------------------------
class RecordingPainter final : public Painter
{
  public:
    std::vector<std::string> texts;
    std::vector<Font> fonts;                   // font of each text
    std::vector<Vec2> positions;               // baseline of each text
    std::vector<Color> colors;                 // color of each text
    std::vector<std::vector<PathCmd>> paths;   // commands of each path
    std::vector<Rect> rects;
    std::vector<Fill> fills;   // fill of each rectangle

    void rect(const Rect& r, const Fill& fill, const Stroke&, const Corners&) override
    {
        rects.push_back(r);
        fills.push_back(fill);
    }
    void circle(Vec2, float, const Fill&, const Stroke&) override {}
    void path(std::span<const PathCmd> cmds, const Fill&, const Stroke&) override { paths.emplace_back(cmds.begin(), cmds.end()); }
    void text(Vec2 baseline, const Font& f, Color color, std::string_view t) override
    {
        texts.emplace_back(t);
        colors.push_back(color);
        fonts.push_back(f);
        positions.push_back(baseline);
    }
    void image(const ImageFile&, const ImageFill&) override {}
    void push_clip(const Rect&) override {}
    void pop_clip() override {}
};

// --------------------------------------------------------------------------
// Dear ImGui context without a window or rendering, like the "null" backend of ImGui: atlas textures declared
// created after each frame. One frame per call of step(), input applied without trickling.
// --------------------------------------------------------------------------
class ImGuiHeadless
{
  public:
    ImGuiHeadless(float width, float height)
    {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {width, height};
        io.DeltaTime = 1.0f / 60.0f;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    }
    ~ImGuiHeadless() { ImGui::DestroyContext(); }
    ImGuiHeadless(const ImGuiHeadless&) = delete;
    ImGuiHeadless& operator=(const ImGuiHeadless&) = delete;

    // Frame with the pointer at (x, y), the left button held down or not and `text` typed; `body` is called
    // between ImGui::NewFrame() and ImGui::Render().
    template <class F>
    void step(float x, float y, bool down, F&& body, const char* text = nullptr)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
        if (text) {
            io.AddInputCharactersUTF8(text);
        }
        ImGui::NewFrame();
        body();
        ImGui::Render();
        const ImDrawData* draw_data = ImGui::GetDrawData();
        if (draw_data->Textures) {
            for (ImTextureData* tex : *draw_data->Textures) {
                if (tex->Status == ImTextureStatus_WantCreate || tex->Status == ImTextureStatus_WantUpdates) {
                    tex->SetStatus(ImTextureStatus_OK);
                }
                else if (tex->Status == ImTextureStatus_WantDestroy) {
                    tex->SetTexID(ImTextureID_Invalid);
                    tex->SetStatus(ImTextureStatus_Destroyed);
                }
            }
        }
    }
};

// --------------------------------------------------------------------------
// True if a vertex of the draw list has the (opaque) color `c`.
// --------------------------------------------------------------------------
bool has_vertex_color(const ImDrawList& list, Color c)
{
    const ImU32 col = IM_COL32(c.r, c.g, c.b, 255);
    return std::any_of(list.VtxBuffer.begin(), list.VtxBuffer.end(), [&](const ImDrawVert& v) { return v.col == col; });
}

// --------------------------------------------------------------------------
// Temporary folder specific to the test, erased at the end.
// --------------------------------------------------------------------------
class TempDir
{
  public:
    explicit TempDir(const std::string& name) : path_(std::filesystem::temp_directory_path() / name)
    {
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    // Path of the written file.
    std::filesystem::path write(const std::string& name, const std::string& text) const
    {
        const auto file = path_ / path_from_utf8(name);
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << text;
        return file;
    }

  private:
    std::filesystem::path path_;
};

// --------------------------------------------------------------------------
// Engine with a few symbols and a font; by default, transparent `control` and `border`.
// --------------------------------------------------------------------------
struct Fixture
{
    std::shared_ptr<test::RecordingLog> log = std::make_shared<test::RecordingLog>();
    Engine engine;

    explicit Fixture(const ThemeOptions& colors = {.control = {}, .border = {}}) : engine(colors, log)
    {
        engine.load_font_file(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf", {.family = "ui"});
        engine.default_font("ui", 12);
        engine.icon("play", {});
        engine.on("play", [] {});
        engine.on("pick", [](int) {});
        engine.on("open", [](const std::string&) {});
    }

    // ----------------------------------------------------------------------
    // Diagnostics since the previous call, one per line.
    // ----------------------------------------------------------------------
    std::string errors() const { return log->take_text(); }

    // ----------------------------------------------------------------------
    const LayoutBox& box(const std::string& path) const
    {
        for (const auto& b : engine.boxes())
            if (b.path == path)
                return b;
        FAIL("missing path: " << path);
        static LayoutBox none;
        return none;
    }
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("parsing: syntax error with line and column")
{
    Fixture f;
    CHECK_FALSE(f.engine.load_text("Row #main {\n    gap: 4\n}\n", "bad.layout"));
    const std::vector<Diagnostic> diagnostics = f.log->take();
    REQUIRE_FALSE(diagnostics.empty());
    CHECK_EQ(diagnostics[0].file, "bad.layout");
    CHECK_EQ(diagnostics[0].line, 3);
}

// --------------------------------------------------------------------------
TEST_CASE("parsing: use applies a style")
{
    Fixture f;
    const char* src = R"L(
style big { height: 40px; }
Row #main {
    Button { use big; text: "Go"; on click: play(); }
}
)L";
    CHECK_MESSAGE(f.engine.load_text(src, "style.layout"), f.errors());
}

// --------------------------------------------------------------------------
TEST_CASE("checking: symbols, properties, actions, references, variables")
{
    Fixture f;
    const char* src = R"L(
Row #main {
    color: ambr;
    icon-size: 3;
    Button { on click: play(1); }
    Button { on click: stop(); }
    Label { text: $tempo; }
    Label { text: $tmepo; }
    Column #side;
}
Row #side { }
)L";
    CHECK_FALSE(f.engine.load_text(src, {{"tempo", 120}}, "check.layout"));
    const std::string e = f.errors();
    CHECK_NE(e.find("invalid color 'ambr'"), std::string::npos);
    CHECK_NE(e.find("unknown property for Row: icon-size"), std::string::npos);
    CHECK_NE(e.find("action play: 0 argument(s) expected, 1 given"), std::string::npos);
    CHECK_NE(e.find("unregistered action: stop"), std::string::npos);
    CHECK_NE(e.find("unknown variable $tmepo"), std::string::npos);
    CHECK_EQ(e.find("unknown variable $tempo"), std::string::npos);
    CHECK_NE(e.find("the definition has type Row"), std::string::npos);
    CHECK_NE(e.find("check.layout:3:12:"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("strict loading: load_text and load_file with data")
{
    Fixture f;
    const std::string src = "Row #main { Label { text: $tempo; } }";
    const nlohmann::json data = {{"tempo", 120}};
    const nlohmann::json other = {{"tmepo", 120}};
    CHECK(f.engine.load_text(src));
    CHECK(f.engine.load_text(src, "a.layout"));
    CHECK(f.engine.load_text(src, std::string("a.layout")));
    CHECK(f.engine.load_text(src, data));
    CHECK(f.engine.load_text(src, data, "a.layout"));
    CHECK(f.engine.load_text(src, {{"tempo", 120}}));
    CHECK(f.engine.load_text(src, {{"tempo", "fast"}}, "a.layout"));   // two strings: not a pair of iterators

    CHECK_FALSE(f.engine.load_text(src, {{"tmepo", "fast"}}));
    CHECK_FALSE(f.engine.load_text(src, nlohmann::json::object()));
    CHECK_EQ(f.log->take().size(), 2);
    CHECK_FALSE(f.engine.load_text(src, other, "a.layout"));
    CHECK_EQ(f.errors(), "a.layout:1:27: error: unknown variable $tempo (neither declared nor in the data)\n");

    // The already loaded tree remains, and the draw still reports missing data.
    RecordingPainter p;
    f.engine.draw("", {0, 0, 100, 20}, other, p);
    CHECK_NE(f.errors().find("warning: variable not found: $tempo"), std::string::npos);

    const TempDir dir("sle-test-strict");
    const auto file = dir.write("main.layout", "import \"shared.layout\";\nRow #main { Row #foot; }\n");
    dir.write("shared.layout", "$s = $status ?? \"-\";\nRow #foot { Label { text: $s; } Label { text: $song.title; } }\n");
    CHECK(f.engine.load_file(file));
    CHECK(f.engine.load_file(file, {{"song", {{"title", "t"}}}}));
    CHECK_FALSE(f.engine.load_file(file, {{"song", {{"titel", "t"}}}}));
    CHECK_EQ(f.errors(), "shared.layout:2:52: error: missing field in the data: $song.title\n");
    CHECK_FALSE(f.engine.load_file(dir.write("none.layout", "Row #main {"), data));
}

// --------------------------------------------------------------------------
TEST_CASE("import: variables, styles, components and nodes of another file")
{
    // Same shape as examples/09-import.layout: subfolder, leading comment, reference to an imported node.
    const TempDir dir("sle-test-import");
    dir.write("shared/common.layout", R"L(// commun
import "more.layout";
$pad = 12px;
style Label { color: #f2a541; }
style panel { padding: $pad; gap: $gap; }
component Section($title) { Row { Label { text: $title; } } }
Row #footer { height: 28px; Label { text: "foot"; } }
)L");
    dir.write("shared/more.layout", "$gap = 8px;\n");   // relative to the file that imports it
    const auto main = dir.write("main.layout", R"L(// Import
import "shared/common.layout";
import "shared/common.layout";   // no further effect

Column #main {
    Column #side;
    Row #footer;
}
Column #side { use panel; Section { title: "title"; } }
)L");

    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_file(main), f.errors());
    RecordingPainter painter;
    f.engine.draw("", Rect{0, 0, 200, 100}, nlohmann::json::object(), painter, {});
    CHECK_EQ(f.errors(), "");
    CHECK_EQ(painter.texts, (std::vector<std::string>{"title", "foot"}));
}

// --------------------------------------------------------------------------
TEST_CASE("files: those read by the last loading, each layout with its own name")
{
    const TempDir dir("sle-test-files");
    dir.write("shared/main.layout", "Row #foot {\n    Label { text: $missing; }\n}\n");
    const auto main = dir.write("main.layout", "import \"shared/main.layout\";\nColumn #main { Row #foot; }\n");

    Fixture f;
    CHECK(f.engine.files().empty());
    REQUIRE_MESSAGE(f.engine.load_file(main), f.errors());
    REQUIRE_EQ(f.engine.files().size(), 2);
    const LoadedFile first = f.engine.files()[0];
    const LoadedFile imported = f.engine.files()[1];
    CHECK_EQ(first.name, "main.layout");
    CHECK(first.text.starts_with("import"));
    CHECK(std::filesystem::equivalent(first.path, main));
    CHECK_EQ(imported.name, imported.path.generic_string());   // its file name is taken

    // The diagnostics use this name.
    RecordingPainter painter;
    f.engine.draw("main", {0, 0, 100, 20}, {}, painter);
    CHECK_NE(f.errors().find("shared/main.layout:2:"), std::string::npos);

    // Failed loading: what was read. File not found: list unchanged.
    dir.write("shared/main.layout", "Row #foot {");
    CHECK_FALSE(f.engine.load_file(main));
    REQUIRE_EQ(f.engine.files().size(), 2);
    CHECK_EQ(f.engine.files()[1].text, "Row #foot {");
    CHECK_FALSE(f.engine.load_file("none.layout"));
    CHECK_EQ(f.engine.files().size(), 2);

    // Memory tree: no path.
    f.engine.add_source("shared/doc.layout", "Row #doc {}\n");
    REQUIRE_MESSAGE(f.engine.load_text("import \"shared/doc.layout\";\nColumn #main { Row #doc; }\n"), f.errors());
    REQUIRE_EQ(f.engine.files().size(), 2);
    CHECK_EQ(f.engine.files()[1].name, "shared/doc.layout");
    CHECK(f.engine.files()[1].path.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("preview: a node drawn in a state, without interaction")
{
    Fixture f;
    REQUIRE_MESSAGE(
        f.engine.load_text("Column #main { width: 10px; :hover { padding: 1px; }\n"
                           "Row #a { height: 10px; :hover { height: 20px; } :pressed { width: 30px; } :disabled { height: 40px; } }\n"
                           "Toggle #t { text: \"t\"; value: false; height: 10px; :checked { height: 50px; } }\n"
                           "TextEdit #e { value: \"\"; height: 10px; :focus { height: 60px; } }\n"
                           "Tabs #tabs { Tab #one { title: \"1\"; Row {} } Tab #two { title: \"2\"; Row #shown {} } } }"),
        f.errors());
    const auto height = [&](const std::string& path, const NodeState state) {
        RecordingPainter painter;
        f.engine.draw("main", {0, 0, 300, 300}, {}, painter, {.preview = {.path = path, .state = state}});
        return f.box(path).rect.h;
    };
    CHECK_EQ(height("main/a", NodeState::None), 10);
    CHECK_EQ(height("main/a", NodeState::Hover), 20);
    CHECK_EQ(f.box("main/a").rect.x, 1);   // the nodes that contain it are hovered too
    CHECK_EQ(height("main/a", NodeState::Pressed), 20);
    CHECK_EQ(f.box("main/a").rect.w, 30);
    CHECK_EQ(height("main/a", NodeState::Disabled), 40);
    CHECK_EQ(height("main/t", NodeState::Checked), 50);
    CHECK_EQ(height("main/e", NodeState::Focus), 60);

    // Its Tabs shows a checked Tab.
    RecordingPainter painter;
    f.engine.draw("main", {0, 0, 300, 300}, {}, painter, {.preview = {.path = "main/tabs/two", .state = NodeState::Checked}});
    const auto shown = std::ranges::find(f.engine.boxes(), "main/tabs/two/shown", &LayoutBox::path);
    CHECK(shown != f.engine.boxes().end());
    CHECK_EQ(height("main/a", NodeState::None), 10);
}

// --------------------------------------------------------------------------
TEST_CASE("boxes: scale of the output and zoom of the nodes around")
{
    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_text("Column #main { zoom: 2; Row { zoom: 1.5; width: 10px; } }"), f.errors());
    RecordingPainter painter;
    f.engine.draw("main", {0, 0, 300, 300}, {}, painter, {.scale = 2});
    REQUIRE_EQ(f.engine.boxes().size(), 2);
    CHECK_EQ(f.engine.boxes()[0].scale, 4);
    CHECK_EQ(f.engine.boxes()[1].scale, 6);
}

// --------------------------------------------------------------------------
TEST_CASE("set_unsaved_text: read in place of the file, imported or not")
{
    const TempDir dir("sle-test-unsaved");
    const auto shared = dir.write("shared/foot.layout", "Row #foot {}\n");
    const auto main = dir.write("main.layout", "import \"shared/foot.layout\";\nColumn #main { Row #foot; }\n");

    Fixture f;
    const std::string text = "Row #foot { gap: 1px; }\n";
    f.engine.set_unsaved_text(shared, text);
    f.engine.set_unsaved_text(main, "import \"shared/foot.layout\";\nRow #main { Row #foot; }\n");
    REQUIRE_MESSAGE(f.engine.load_file(main), f.errors());
    REQUIRE_EQ(f.engine.files().size(), 2);
    CHECK_NE(f.engine.files()[0].text.find("Row #main"), std::string::npos);
    CHECK_EQ(f.engine.files()[1].text, text);

    // The files again.
    f.engine.set_unsaved_text(shared, std::nullopt);
    f.engine.set_unsaved_text(main, std::nullopt);
    REQUIRE_MESSAGE(f.engine.load_file(main), f.errors());
    CHECK_NE(f.engine.files()[0].text.find("Column #main"), std::string::npos);
    CHECK_EQ(f.engine.files()[1].text, "Row #foot {}\n");
}

// --------------------------------------------------------------------------
TEST_CASE("import: missing, circular or incorrect file")
{
    const TempDir dir("sle-test-import-errors");
    const auto missing = dir.write("missing.layout", "\n  import \"nope.layout\";\nRow #main {}\n");
    const auto circular = dir.write("circular.layout", "import \"back.layout\";\nRow #main {}\n");
    dir.write("back.layout", "import \"circular.layout\";\n");
    const auto incorrect = dir.write("incorrect.layout", "import \"bad.layout\";\nRow #main {}\n");
    dir.write("bad.layout", "$pad = 1px;\nstyle s { if $pad { gap: 1px; } }\n");

    Fixture f;
    CHECK_FALSE(f.engine.load_file(missing));
    CHECK_NE(f.errors().find("missing.layout:2:3: error: imported file not found"), std::string::npos);
    CHECK_FALSE(f.engine.load_file(circular));
    CHECK_NE(f.errors().find("back.layout:1:1: error: circular import: circular.layout"), std::string::npos);
    CHECK_FALSE(f.engine.load_file(incorrect));
    CHECK_NE(f.errors().find("bad.layout:2:"), std::string::npos);   // error in the imported file
}

namespace {

// --------------------------------------------------------------------------
// Texts drawn by the root of the loaded layout.
// --------------------------------------------------------------------------
std::vector<std::string> drawn_texts(Fixture& f)
{
    RecordingPainter painter;
    f.engine.draw("", Rect{0, 0, 200, 100}, nlohmann::json::object(), painter, {});
    return painter.texts;
}

// --------------------------------------------------------------------------
std::string labelled(const std::string& id, const std::string& text)
{
    return "Row #" + id + " { Label { text: \"" + text + "\"; } }\n";
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("import: memory tree, next to the importing file then from the root")
{
    Fixture f;
    f.engine.add_source("shared/doc.layout", "import \"more.layout\";\nimport \"top.layout\";\n" + labelled("doc", "doc"));
    f.engine.add_source("shared/more.layout", labelled("more", "more"));   // next to shared/doc.layout
    f.engine.add_source("top.layout", labelled("top", "top"));             // from the root
    f.engine.add_source("./more.layout", labelled("more", "root more"));   // hidden by shared/more.layout

    REQUIRE_MESSAGE(f.engine.load_text("import \"shared/doc.layout\";\nColumn #main { Row #doc; Row #more; Row #top; }\n"), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"doc", "more", "top"}));

    // A text named in a folder of the tree is in that folder.
    REQUIRE_MESSAGE(f.engine.load_text("import \"more.layout\";\nColumn #main { Row #more; }\n", "shared/main.layout"), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"more"}));

    // Replaced by a second add_source.
    f.engine.add_source("top.layout", labelled("top", "top 2"));
    REQUIRE_MESSAGE(f.engine.load_text("import \"top.layout\";\nColumn #main { Row #top; }\n"), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"top 2"}));

    CHECK_THROWS_AS(f.engine.add_source("/abs.layout", ""), std::invalid_argument);
    CHECK_THROWS_AS(f.engine.add_source("../up.layout", ""), std::invalid_argument);
    CHECK_THROWS_AS(f.engine.add_source("", ""), std::invalid_argument);
}

// --------------------------------------------------------------------------
TEST_CASE("load_file, import: names in UTF-8, on disk and in the memory tree")
{
    // Accents, and characters that no Western code page has.
    const std::string accents = "\xC3\xA9"
                                "cran.layout";
    const std::string kanji = "\xE6\x97\xA5\xE6\x9C\xAC.layout";
    const TempDir dir("sle-test-utf8");
    dir.write("shared/" + kanji, labelled("foot", "foot"));
    const std::string imports = "import \"shared/" + kanji + "\";\nimport \"" + accents + "\";\n";
    const auto main = dir.write(accents, imports + "Column #main { Row #foot; }\n");

    // The file imports itself: found on disk, then rejected.
    Fixture f;
    CHECK_FALSE(f.engine.load_file(main));
    const std::vector<Diagnostic> circular = f.log->take();
    REQUIRE_EQ(circular.size(), 1);
    CHECK_EQ(circular[0].file, accents);
    CHECK_NE(circular[0].message.find("circular import: " + accents), std::string::npos);
    REQUIRE_EQ(f.engine.files().size(), 2);
    CHECK_EQ(f.engine.files()[0].name, accents);
    CHECK_EQ(f.engine.files()[1].name, kanji);

    // Missing files, named in the diagnostics.
    CHECK_FALSE(f.engine.load_text("import \"" + kanji + "\";\nRow #main {}\n"));
    CHECK_NE(f.errors().find("searched: memory:" + kanji), std::string::npos);
    CHECK_FALSE(f.engine.load_file(path_from_utf8(kanji)));
    CHECK_NE(f.errors().find(kanji), std::string::npos);

    // Memory tree.
    f.engine.add_source("shared/" + kanji, labelled("foot", "memory"));
    REQUIRE_MESSAGE(f.engine.load_text("import \"" + kanji + "\";\nColumn #main { Row #foot; }\n", "shared/" + accents), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"memory"}));
}

// --------------------------------------------------------------------------
TEST_CASE("import: order next to the file, memory tree, import folders")
{
    const TempDir dir("sle-test-import-order");
    const auto app = dir.write("app/main.layout", "import \"a.layout\";\nimport \"b.layout\";\nimport \"c.layout\";\n"
                                                  "Column #main { Row #a; Row #b; Row #c; }\n")
                         .parent_path();
    dir.write("app/a.layout", labelled("a", "app a"));
    const auto lib1 = dir.write("lib1/b.layout", labelled("b", "lib1 b")).parent_path();
    dir.write("lib1/c.layout", "import \"d.layout\";\n" + labelled("c", "lib1 c"));
    dir.write("lib1/d.layout", labelled("d", "lib1 d"));   // next to lib1/c.layout
    const auto lib2 = dir.write("lib2/c.layout", labelled("c", "lib2 c")).parent_path();
    dir.write("lib2/a.layout", labelled("a", "lib2 a"));

    Fixture f;
    f.engine.add_import_dir(lib1);
    f.engine.add_import_dir(lib2);
    f.engine.add_source("a.layout", labelled("a", "memory a"));
    f.engine.add_source("b.layout", labelled("b", "memory b"));

    // a: next to main; b: memory before the folders; c: first folder.
    REQUIRE_MESSAGE(f.engine.load_file(app / "main.layout"), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"app a", "memory b", "lib1 c"}));

    // A text without base_dir: memory, then the folders.
    REQUIRE_MESSAGE(f.engine.load_text("import \"c.layout\";\nimport \"d.layout\";\nColumn #main { Row #c; Row #d; }\n"), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"lib1 c", "lib1 d"}));

    // With base_dir: next to base_dir / name first.
    REQUIRE_MESSAGE(f.engine.load_text("import \"c.layout\";\nColumn #main { Row #c; }\n", "main.layout", lib2), f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"lib2 c"}));

    // The same file reached by two paths is read once.
    dir.write("app/sub/e.layout", "import \"../a.layout\";\n" + labelled("e", "e"));
    REQUIRE_MESSAGE(f.engine.load_file(dir.write("app/twice.layout", "import \"a.layout\";\nimport \"sub/e.layout\";\n"
                                                                     "Column #main { Row #a; Row #e; }\n")),
                    f.errors());
    CHECK_EQ(drawn_texts(f), (std::vector<std::string>{"app a", "e"}));
}

// --------------------------------------------------------------------------
TEST_CASE("import: absolute path, above the memory root, places searched")
{
    const TempDir dir("sle-test-import-search");
    const auto lib = dir.write("lib/x.layout", "").parent_path();

    Fixture f;
    f.engine.add_import_dir(lib);

    CHECK_FALSE(f.engine.load_text("import \"/abs.layout\";\nRow #main {}\n"));
    CHECK_EQ(f.errors(), "text:1:1: error: absolute path in an import: /abs.layout\n");

    CHECK_FALSE(f.engine.load_text("import \"none.layout\";\nRow #main {}\n"));
    CHECK_EQ(f.errors(), "text:1:1: error: imported file not found: none.layout (searched: memory:none.layout, " +
                             (lib / "none.layout").lexically_normal().string() + ")\n");

    // Above the root of the memory tree: only the folders are searched.
    CHECK_FALSE(f.engine.load_text("import \"../none.layout\";\nRow #main {}\n"));
    CHECK_EQ(f.errors(), "text:1:1: error: imported file not found: ../none.layout (searched: " +
                             (lib / "../none.layout").lexically_normal().string() + ")\n");

    // Circular in memory.
    f.engine.add_source("a.layout", "import \"b.layout\";\n");
    f.engine.add_source("b.layout", "import \"a.layout\";\n");
    CHECK_FALSE(f.engine.load_text("import \"a.layout\";\nRow #main {}\n"));
    CHECK_EQ(f.errors(), "b.layout:1:1: error: circular import: a.layout\n");
}

// --------------------------------------------------------------------------
TEST_CASE("flex: grow, bounds and margins")
{
    Fixture f;
    const char* src = R"L(
Row #main {
    padding: 0 10px;
    gap: 4px;
    align: center;
    Spacer { width: 50px; height: 20px; }
    Spacer #song { flex: 1 1 120px; min-width: 40px; max-width: 120px; height: 10px; margin-left: 6px; }
    Spacer #fill { grow: 1; min-width: 10px; }
    Spacer { width: 30px; height: 30px; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "flex.layout"), f.errors());
    RecordingPainter p;
    const nlohmann::json data = nlohmann::json::object();

    SUBCASE("extra space: the track stops at 120, the spring takes the rest")
    {
        f.engine.draw("", {0, 0, 400, 40}, data, p);
        CHECK_EQ(f.box("main/song").rect.x, doctest::Approx(10 + 50 + 4 + 6));
        CHECK_EQ(f.box("main/song").rect.w, doctest::Approx(120));
        CHECK_EQ(f.box("main/song").rect.y, doctest::Approx(15));   // centered
        CHECK_EQ(f.box("main/spacer1").rect.x, doctest::Approx(400 - 10 - 30));
    }
    SUBCASE("flex-grow, flex-shrink and flex-basis override the shorthands")
    {
        REQUIRE_MESSAGE(f.engine.load_text(R"L(
Row #main {
    Spacer #a { flex: 1 1 100px; flex-shrink: 3; }
    Spacer #b { grow: 1; flex-shrink: 1; flex-basis: 50%; }
}
)L",
                                           "flex.layout"),
                        f.errors());
        f.engine.draw("", {0, 0, 400, 40}, data, p);   // bases 100 + 200, 100 to share out
        CHECK_EQ(f.box("main/a").rect.w, doctest::Approx(150));
        CHECK_EQ(f.box("main/b").rect.w, doctest::Approx(250));
        f.engine.draw("", {0, 0, 160, 40}, data, p);   // bases 100 + 80, 20 to take back: 300 for 80
        CHECK_EQ(f.box("main/a").rect.w, doctest::Approx(100 - 20.0 * 300 / 380));
        CHECK_EQ(f.box("main/b").rect.w, doctest::Approx(80 - 20.0 * 80 / 380));
    }
    SUBCASE("flex-*: units checked")
    {
        CHECK_FALSE(f.engine.load_text("Row #main { flex-grow: 1px; flex-shrink: auto; flex-basis: 10; }", "flex.layout"));
        const std::string e = f.errors();
        CHECK_NE(e.find("flex-grow: unitless number expected, not px"), std::string::npos);
        CHECK_NE(e.find("flex-shrink: invalid number"), std::string::npos);
        CHECK_NE(e.find("flex-basis: unitless length"), std::string::npos);
    }
    SUBCASE("missing space: the track shrinks down to 40")
    {
        f.engine.draw("", {0, 0, 200, 40}, data, p);
        CHECK_EQ(f.box("main/song").rect.w, doctest::Approx(200 - 20 - 50 - 30 - 10 - 3 * 4 - 6));
        f.engine.draw("", {0, 0, 100, 40}, data, p);
        CHECK_EQ(f.box("main/song").rect.w, doctest::Approx(40));
    }
}

// --------------------------------------------------------------------------
TEST_CASE("building: component, condition, repetition, interpolation, global default setting")
{
    Fixture f;
    const char* src = R"L(
$zoom = $zoom ?? 2;
component Caption($caption, event pick) {
    Label { text: "{$caption} ({($zoom * 10)})"; }
}
Column #main {
    for $item, $i in $items {
        Caption { caption: $item; on pick: pick($i); }
    }
    if $playing {
        Label { text: "stop"; }
    } else {
        Label { text: "play"; }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "build.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 300, 200}, {{"items", {"a", "b"}}, {"playing", false}}, p);
    CHECK_EQ(p.texts, (std::vector<std::string>{"a (20)", "b (20)", "play"}));
    CHECK_EQ(f.box("main/caption0[1]").rect.y, doctest::Approx(f.box("main/caption0[0]").rect.h));

    p.texts.clear();
    f.engine.draw("main", {0, 0, 300, 200}, {{"items", nlohmann::json::array()}, {"playing", true}, {"zoom", 1}}, p);
    CHECK_EQ(p.texts, std::vector<std::string>{"stop"});
}

// --------------------------------------------------------------------------
TEST_CASE("handlers: evaluated arguments, `$value` left to the host, `trigger` followed up to the instance")
{
    Fixture f;
    f.engine.on("set", [](const std::string&, double) {});
    const char* src = R"L(
component Picker($items, event pick) {
    Combo { items: $items; value: 0; on change: trigger pick($value); }
}
component Named($name, event pick) {
    Button { text: $name; on click: trigger pick($name); }
}
Column #main {
    for $item, $i in $items {
        Button { text: $item; on click: pick($i); on right-click: play(); }
    }
    Slider { min: 0; max: 10; value: 3; on change: set("tempo", $value); }
    Picker { items: $items; on pick: set("key", $value); }
    Named { name: "x"; on pick: open($value); }
    Named { name: "without handler"; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "handlers.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 300, 400}, {{"items", {"a", "b"}}}, p);

    const auto& b1 = f.box("main/button0[1]").handlers;
    REQUIRE_EQ(b1.size(), 2);
    CHECK_EQ(b1[0].event, "click");
    CHECK_EQ(b1[0].action, "pick");
    CHECK_EQ(b1[0].args, std::vector<nlohmann::json>{1});
    CHECK(b1[0].value_args.empty());
    CHECK_EQ(b1[1].event, "right-click");
    CHECK(b1[0].source.starts_with("handlers.layout:10:"));

    const auto& slider = f.box("main/slider0");
    REQUIRE_EQ(slider.handlers.size(), 1);
    CHECK_EQ(slider.handlers[0].args, (std::vector<nlohmann::json>{"tempo", nullptr}));
    CHECK_EQ(slider.handlers[0].value_args, std::vector<std::size_t>{1});

    // Combo of the component: the change event calls the action of the instance, `$value` still to be
    // provided.
    const auto& combo = f.box("main/picker0").handlers;
    REQUIRE_EQ(combo.size(), 1);
    CHECK_EQ(combo[0].event, "change");
    CHECK_EQ(combo[0].action, "set");
    CHECK_EQ(combo[0].args, (std::vector<nlohmann::json>{"key", nullptr}));
    CHECK_EQ(combo[0].value_args, std::vector<std::size_t>{1});

    // `trigger pick($name)`: `$value` known when drawing.
    const auto& named = f.box("main/named0").handlers;
    REQUIRE_EQ(named.size(), 1);
    CHECK_EQ(named[0].action, "open");
    CHECK_EQ(named[0].args, std::vector<nlohmann::json>{"x"});
    CHECK(named[0].value_args.empty());
    CHECK(f.box("main/named1").handlers.empty());
}

// --------------------------------------------------------------------------
TEST_CASE("box: the border is drawn over the padding without taking space")
{
    Fixture f;
    const char* src = R"L(
Row #main {
    padding: 0 10px;
    border: 2px border;
    Spacer #a { width: 5px; height: 5px; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "border.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 100, 20}, nlohmann::json::object(), p);
    CHECK_EQ(f.box("main/a").rect.x, doctest::Approx(10));

    DrawOptions css;
    css.border_takes_space = true;
    f.engine.draw("", {0, 0, 100, 20}, nlohmann::json::object(), p, css);
    CHECK_EQ(f.box("main/a").rect.x, doctest::Approx(12));
}

// --------------------------------------------------------------------------
TEST_CASE("Button: a border side replaces that side of the default border, the others keep it")
{
    const Color line = Color::rgb(0x2E333C), amber = Color::rgb(0xF2A541);
    Fixture f({.control = {0, 0, 0, 0}, .border = line});
    const auto draw = [&](RecordingPainter& p, const std::string& props) {
        REQUIRE_MESSAGE(f.engine.load_text("Column #main { Button { height: 20px; " + props + " } }", "button.layout"), f.errors());
        f.engine.draw("main", {0, 0, 100, 20}, {}, p);
        CHECK_EQ(f.errors(), "");
    };

    // Top, right, bottom, left.
    RecordingPainter top;
    draw(top, "border-top: 3px #f2a541;");
    REQUIRE_EQ(top.rects.size(), 4);
    CHECK_EQ(top.rects[0].h, doctest::Approx(3));
    CHECK_EQ(top.fills[0].color, amber);
    CHECK_EQ(top.rects[1].w, doctest::Approx(1));
    CHECK_EQ(top.fills[1].color, line);
    CHECK_EQ(top.fills[2].color, line);
    CHECK_EQ(top.fills[3].color, line);

    RecordingPainter removed;   // side removed
    draw(removed, "border-left: 0;");
    CHECK_EQ(removed.rects.size(), 3);

    RecordingPainter none;   // `border` replaces the four sides
    draw(none, "border: 0;");
    CHECK(none.rects.empty());

    RecordingPainter uniform;   // default border
    draw(uniform, "");
    CHECK_EQ(uniform.rects.size(), 1);
}

// --------------------------------------------------------------------------
TEST_CASE("color read from the data: hexadecimal or name of a color of the engine, otherwise a warning")
{
    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_text("Row #main { background: $c; }", "color.layout"), f.errors());
    const auto draw = [&](RecordingPainter& p, const std::string& color) { f.engine.draw("main", {0, 0, 10, 10}, {{"c", color}}, p); };

    RecordingPainter valid;
    draw(valid, "#123456");
    draw(valid, "#12345678");
    draw(valid, "primary");
    REQUIRE_EQ(valid.fills.size(), 3);
    CHECK_EQ(valid.fills[0].color, Color::rgb(0x123456));
    CHECK_EQ(valid.fills[1].color, Color::rgb(0x123456, 0x78));
    CHECK_EQ(valid.fills[2].color, ThemeOptions{}.primary);
    CHECK_EQ(f.errors(), "");

    for (const std::string text : {"#zzzzzz", "#12345g", "#12345", "magenta"}) {
        RecordingPainter p;
        draw(p, text);
        CHECK_MESSAGE(f.errors().find("invalid color: " + text) != std::string::npos, text);
    }
}

// --------------------------------------------------------------------------
TEST_CASE("lighten, darken, mix and contrast: colors of the engine, of the data or written, amount clamped with a warning")
{
    const Color control = Color::rgb(0x336699), border = Color::rgb(0x102030);
    Fixture f({.control = control, .border = border});
    const char* src = R"L(
$accent = #4c8df6;
Column #main {
    Row { height: 1px; background: lighten($accent, 20%); }
    Row { height: 1px; background: darken(control, 20%); }
    Row { height: 1px; background: mix(border, $c, 25%); }
    Row { height: 1px; background: lighten(darken($accent, 10%), 0%); }
    Row { height: 1px; background: darken(#ffffff, $k); }
    Row { height: 1px; background: contrast(#ffff00); }
    Row { height: 1px; background: contrast(control); }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "functions.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 10, 5}, {{"c", "#ff0000"}, {"k", 0}}, p);
    CHECK_NE(f.errors().find("darken(): amount in % expected: 0"), std::string::npos);   // the last Row
    REQUIRE_EQ(p.fills.size(), 6);
    CHECK_EQ(p.fills[0].color, Color::rgb(0x4C8DF6).lighten(0.2f));
    CHECK_EQ(p.fills[1].color, control.darken(0.2f));
    CHECK_EQ(p.fills[2].color, border.mix(Color::rgb(0xFF0000), 25));
    CHECK_EQ(p.fills[3].color, Color::rgb(0x4C8DF6).darken(0.1f));
    CHECK_EQ(p.fills[4].color, Colors::Black);   // contrast: black on yellow, white on a dark blue
    CHECK_EQ(p.fills[5].color, Colors::White);

    // Amount read from the data in %, clamped; color of the data that is not one.
    Fixture g;
    REQUIRE_MESSAGE(g.engine.load_text("Row #main { background: darken(#ffffff, ($k * 1%)); }", "k.layout"), g.errors());
    RecordingPainter clamped;
    g.engine.draw("main", {0, 0, 10, 5}, {{"k", 150}}, clamped);
    REQUIRE_EQ(clamped.fills.size(), 1);
    CHECK_EQ(clamped.fills[0].color, Colors::Black);
    CHECK_NE(g.errors().find("darken(): amount out of range, clamped"), std::string::npos);

    Fixture h;
    REQUIRE_MESSAGE(h.engine.load_text("Row #main { background: lighten($c, 10%); }", "c.layout"), h.errors());
    RecordingPainter invalid;
    h.engine.draw("main", {0, 0, 10, 5}, {{"c", "magenta"}}, invalid);
    CHECK(invalid.fills.empty());   // default color: transparent
    CHECK_NE(h.errors().find("lighten(): invalid color: magenta"), std::string::npos);

    // rgb() of the data out of range, in a function: clamped, with a warning.
    RecordingPainter out_of_range;
    h.engine.draw("main", {0, 0, 10, 5}, {{"c", "rgb(300, 0, 0)"}}, out_of_range);
    REQUIRE_EQ(out_of_range.fills.size(), 1);
    CHECK_EQ(out_of_range.fills[0].color, Color::rgb(0xFF0000).lighten(0.1f));
    CHECK_NE(h.errors().find("rgb(): value out of range, clamped: rgb(300, 0, 0)"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("color read from the data: rgb(r, g, b) and rgb(r, g, b, a), clamped with a warning")
{
    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_text("Row #main { background: $c; }", "color.layout"), f.errors());
    const auto draw = [&](RecordingPainter& p, const std::string& color) { f.engine.draw("main", {0, 0, 10, 10}, {{"c", color}}, p); };

    RecordingPainter valid;
    draw(valid, "rgb(242, 165, 65)");
    draw(valid, "rgb(242,165,65,0.5)");
    REQUIRE_EQ(valid.fills.size(), 2);
    CHECK_EQ(valid.fills[0].color, Color::rgb(242, 165, 65));
    CHECK_EQ(valid.fills[1].color, Color::rgb(242, 165, 65, 128));
    CHECK_EQ(f.errors(), "");

    RecordingPainter clamped;
    draw(clamped, "rgb(300, -5, 65)");
    REQUIRE_EQ(clamped.fills.size(), 1);
    CHECK_EQ(clamped.fills[0].color, Color::rgb(255, 0, 65));
    CHECK_NE(f.errors().find("rgb(): value out of range, clamped: rgb(300, -5, 65)"), std::string::npos);

    for (const std::string text : {"rgb(1, 2)", "rgb(1, 2, 3, 4, 5)", "rgb(1, 2, x)", "RGB(1, 2, 3)"}) {
        RecordingPainter p;
        draw(p, text);
        CHECK_MESSAGE(f.errors().find("invalid color: " + text) != std::string::npos, text);
    }
}

// --------------------------------------------------------------------------
TEST_CASE("Button: background `control` unless set, text color `foreground` and not of its parent, appearance given "
          "by a style")
{
    const Color button = Color::rgb(0x23456D), amber = Color::rgb(0xF2A541), text = Color::rgb(0xE8E9EC);
    const Color foreground = Color::rgb(0x112233);   // text color of the engine
    Fixture f({.foreground = foreground, .control = button, .border = {0, 0, 0, 0}});
    const char* src = R"L(
style primary { background: #f2a541; color: #e8e9ec; }
Column #main {
    color: #f2a541;
    Button { text: "a"; }
    Button { text: "b"; use primary; }
    Button { Label { text: "c"; } }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "button.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 100, 100}, {}, p);
    REQUIRE_EQ(p.fills.size(), 3);
    CHECK_EQ(p.fills[0].color, button);
    CHECK_EQ(p.fills[1].color, amber);
    CHECK_EQ(p.fills[2].color, button);
    CHECK_EQ(p.colors, (std::vector<Color>{foreground, text, foreground}));   // the Label inherits the color of its Button
    CHECK_EQ(f.errors(), "");

    CHECK_FALSE(f.engine.load_text("Column #main { Button { tone: primary; } }", "tone.layout"));
    CHECK_FALSE(f.engine.load_text("Column #main { Button { background-hover: #f2a541; } }", "hover.layout"));
}

// --------------------------------------------------------------------------
TEST_CASE("Slider: a triangle on each side, value aligned between them by text-align")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    Slider { height: 20px; value: 50; }
    Slider { height: 20px; value: 50; text-align: center; }
    Slider { height: 20px; value: 50; text-align: right; }
    Column {
        text-align: center;
        Slider { height: 20px; value: 50; }
    }
    TextEdit { height: 20px; value: "50"; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "slider.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 200, 200}, {}, p);
    REQUIRE_EQ(p.positions.size(), 5);
    CHECK_EQ(p.texts, std::vector<std::string>(5, "50"));
    const float left = p.positions[0].x, center = p.positions[1].x, right = p.positions[2].x;
    CHECK_LT(left, center);
    CHECK_LT(center, right);
    CHECK_EQ(center, doctest::Approx((left + right) / 2));
    CHECK_EQ(p.positions[3].x, doctest::Approx(center));   // inherited

    // Two triangles per Slider, none for the TextEdit; tips outwards, outside the text.
    REQUIRE_EQ(p.paths.size(), 8);
    REQUIRE_EQ(p.paths[0].size(), 4);
    REQUIRE_EQ(p.paths[1].size(), 4);
    CHECK_LT(p.paths[0][0].p.x, p.paths[0][1].p.x);
    CHECK_LT(p.paths[0][1].p.x, left);
    CHECK_GT(p.paths[1][0].p.x, p.paths[1][1].p.x);
    CHECK_GT(p.paths[1][1].p.x, right);
    CHECK_EQ(p.paths[0][0].p.x, doctest::Approx(200 - p.paths[1][0].p.x));
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("text-align: Toggle, Combo, TextEdit and Button")
{
    // Abscissas of the text "50": left, center, right, inherited (center).
    const auto positions = [](const std::string& type, const std::string& props) {
        Fixture f;
        std::string src = "Column #main {\n";
        for (const std::string align : {"left", "center", "right"}) {
            src += type + " { " + props + " text-align: " + align + "; }\n";
        }
        src += "Column { text-align: center; " + type + " { " + props + " } }\n";
        src += type + " { " + props + " }\n}\n";
        REQUIRE_MESSAGE(f.engine.load_text(src, "align.layout"), f.errors());
        RecordingPainter p;
        f.engine.draw("main", {0, 0, 200, 300}, {{"items", {"50"}}}, p);
        REQUIRE_EQ(p.texts, std::vector<std::string>(5, "50"));
        std::vector<float> xs;
        for (const Vec2 pos : p.positions) {
            xs.push_back(pos.x);
        }
        CHECK_LT(xs[0], xs[1]);
        CHECK_LT(xs[1], xs[2]);
        CHECK_EQ(xs[1], doctest::Approx((xs[0] + xs[2]) / 2));
        CHECK_LT(xs[2], 200);
        CHECK_EQ(xs[3], doctest::Approx(xs[1]));
        return xs;
    };
    for (const auto& [type, props] : std::vector<std::pair<std::string, std::string>>{{"Toggle", "text: \"50\";"},
                                                                                      {"Combo", "items: $items;"},
                                                                                      {"TextEdit", "value: \"50\";"},
                                                                                      {"TextEdit", "multiline: true; value: \"50\";"}}) {
        CAPTURE(type);
        const auto xs = positions(type, props);
        CHECK_EQ(xs[4], doctest::Approx(xs[0]));   // left by default
    }

    // Button: centered by default, the inherited alignment has no effect; text-align wins over content-align.
    auto xs = positions("Button", "text: \"50\";");
    CHECK_EQ(xs[4], doctest::Approx(xs[1]));
    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_text("Column #main { text-align: right;\n"
                                       "Button { text: \"50\"; content-align: left; }\n"
                                       "Button { text: \"50\"; content-align: left; text-align: right; } }",
                                       "button.layout"),
                    f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 200, 100}, {}, p);
    REQUIRE_EQ(p.positions.size(), 2);
    CHECK_EQ(p.positions[0].x, doctest::Approx(xs[0]));
    CHECK_EQ(p.positions[1].x, doctest::Approx(xs[2]));
}

// --------------------------------------------------------------------------
TEST_CASE("padding: Toggle, Combo, Slider and TextEdit")
{
    // `auto` size and position of the text "50" of a control, alone in a Row.
    struct Result
    {
        Rect rect;
        Vec2 text;
    };
    const auto draw = [](const std::string& type, const std::string& props) {
        Fixture f;
        REQUIRE_MESSAGE(f.engine.load_text("Row #main { align: start; " + type + " #c { " + props + " } }", "padding.layout"), f.errors());
        RecordingPainter p;
        f.engine.draw("main", {0, 0, 400, 200}, {{"items", {"50"}}}, p);
        REQUIRE_EQ(p.texts, std::vector<std::string>{"50"});   // never truncated at auto size
        REQUIRE_EQ(f.engine.boxes().size(), 2);
        CHECK_EQ(f.errors(), "");
        return Result{f.engine.boxes()[1].rect, p.positions[0]};
    };
    for (const auto& [type, props, vertical] : std::vector<std::tuple<std::string, std::string, float>>{
             {"Toggle", "text: \"50\";", 0.0f},
             {"Combo", "items: $items; height: auto;", 0.0f},
             {"Slider", "value: 50;", 0.0f},
             {"TextEdit", "value: \"50\";", 3.0f},   // `3px 5px` on one line as on several
             {"TextEdit", "multiline: true; value: \"50\";", 3.0f},
         }) {
        CAPTURE(type);
        CAPTURE(props);
        const Result none = draw(type, props + " padding: 0;");
        const Result def = draw(type, props);
        CHECK_EQ(def.rect.w, doctest::Approx(none.rect.w + 10));
        CHECK_EQ(def.rect.h, doctest::Approx(none.rect.h + 2 * vertical));
        CHECK_EQ(def.text.x, doctest::Approx(none.text.x + 5));
        CHECK_EQ(def.text.y, doctest::Approx(none.text.y + vertical));

        const Result sides = draw(type, props + " padding: 4px 6px 8px 20px;");
        CHECK_EQ(sides.rect.w, doctest::Approx(none.rect.w + 26));
        CHECK_EQ(sides.rect.h, doctest::Approx(none.rect.h + 12));
        CHECK_EQ(sides.text.x, doctest::Approx(none.text.x + 20));
        CHECK_EQ(sides.text.y, doctest::Approx(none.text.y + 4));

        // Only one side written: the others keep their default.
        const Result left = draw(type, props + " padding-left: 20px;");
        CHECK_EQ(left.rect.w, doctest::Approx(none.rect.w + 25));
        CHECK_EQ(left.rect.h, doctest::Approx(def.rect.h));
    }
}

// --------------------------------------------------------------------------
TEST_CASE("Toggle: box on the left, filled when the value is true")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    align: start;
    Toggle { text: "a"; value: $on; padding: 4px; }
    Toggle { text: "a"; value: $off; padding: 4px; }
    Toggle { text: "a"; padding: 4px; }
    Toggle { value: $on; padding: 0; }
    Toggle { value: $on; padding: 0; height: 8px; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "toggle.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 200, 200}, {{"on", true}, {"off", false}}, p);
    CHECK_EQ(f.errors(), "");
    REQUIRE_EQ(p.rects.size(), 5);   // one box per Toggle, no frame
    CHECK(p.fills[0].color.visible());
    CHECK_FALSE(p.fills[1].color.visible());
    CHECK_FALSE(p.fills[2].color.visible());   // without a value: false
    CHECK_EQ(p.rects[0].x, doctest::Approx(4));
    CHECK_EQ(p.rects[0].y, doctest::Approx(4));
    CHECK_EQ(p.rects[0].w, doctest::Approx(13));
    CHECK_EQ(p.rects[0].h, doctest::Approx(13));
    REQUIRE_EQ(p.positions.size(), 3);
    CHECK_EQ(p.positions[0].x, doctest::Approx(4 + 13 + 5));
    CHECK_EQ(p.positions[1].x, doctest::Approx(p.positions[0].x));   // the value does not move the text

    // Without text, the box alone; it shrinks with the height.
    CHECK_EQ(f.engine.boxes()[4].rect.w, doctest::Approx(13));
    CHECK_EQ(p.rects[4].w, doctest::Approx(8));
    CHECK_EQ(p.rects[4].h, doctest::Approx(8));
}

// --------------------------------------------------------------------------
TEST_CASE("units: unitless length rejected, literal 0 tolerated, plain number without unit")
{
    Fixture f;
    const char* src = R"L(
$padding = 8;
$zero = 0;
$wide = 0 8px;
Row #main {
    padding: $padding;
    gap: 5;
    margin: 0;
    rounding: $zero;
    grow: 1px;
    width: 50%;
    min-height: 10%;
    Column { padding: $wide; gap: 4%; border: 0; }
    Label { text: "x"; font: ui 11; }
}
)L";
    CHECK_FALSE(f.engine.load_text(src, "units.layout"));
    const std::string e = f.errors();
    CHECK_NE(e.find("units.layout:6:14: error: padding: unitless length"), std::string::npos);
    CHECK_NE(e.find("units.layout:7:10: error: gap: unitless length"), std::string::npos);
    CHECK_NE(e.find("units.layout:9:15: error: rounding: unitless length"), std::string::npos);
    CHECK_NE(e.find("grow: unitless number expected, not px"), std::string::npos);
    CHECK_NE(e.find("gap: % not allowed here"), std::string::npos);
    CHECK_NE(e.find("font: unitless length"), std::string::npos);
    CHECK_EQ(e.find("margin"), std::string::npos);
    CHECK_EQ(e.find("width"), std::string::npos);
    CHECK_EQ(e.find("border"), std::string::npos);
    CHECK_EQ(e.find("padding: unitless length", e.find("padding") + 1), std::string::npos);   // $wide accepted
}

// --------------------------------------------------------------------------
TEST_CASE("font-size: size only, inherited, priority against font")
{
    Fixture f;
    f.engine.load_font_file(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Regular.ttf", {.family = "mono"});
    const char* src = R"L(
style big { font-size: 30px; }
component Box() { Label { text: "box"; font-size: 40px; } }
Column #main {
    font: mono 20px;
    Column { Label { text: "inherited"; } }
    Column { font-size: 14px; Label { text: "nested"; } }
    Label { text: "first"; font-size: 15px; font: ui 16px; }
    Label { text: "style"; use big; }
    Label { text: "font wins"; use big; font: ui 17px; }
    Label { text: "family only"; use big; font: ui; }
    Label { text: "if"; font: ui 18px; if $n == 1 { font-size: 19px; } }
    Box { font: ui 21px; }
    Label { text: "device"; font-size: 10dpx; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "font-size.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 400, 800}, {{"n", 1}}, p, {.scale = 2});
    REQUIRE_EQ(p.texts.size(), 9);
    const auto font = [&](const std::string& text) {
        const auto it = std::ranges::find(p.texts, text);
        REQUIRE_NE(it, p.texts.end());
        return p.fonts[std::size_t(it - p.texts.begin())];
    };
    CHECK_EQ(font("inherited").size, 40);
    CHECK_EQ(font("nested").size, 28);
    CHECK_EQ(font("nested").family, "mono");
    CHECK_EQ(font("first").size, 32);   // writing order
    CHECK_EQ(font("first").family, "ui");
    CHECK_EQ(font("style").size, 60);
    CHECK_EQ(font("style").family, "mono");
    CHECK_EQ(font("font wins").size, 34);
    CHECK_EQ(font("family only").size, 60);
    CHECK_EQ(font("family only").family, "ui");
    CHECK_EQ(font("if").size, 38);
    CHECK_EQ(font("box").size, 42);   // font of the instance, over the root of the component
    CHECK_EQ(font("device").size, 10);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("font-size: rejected values")
{
    Fixture f;
    CHECK_FALSE(f.engine.load_text(R"L(
Column #main {
    Label { text: "x"; font-size: 11; }
    Label { text: "x"; font-size: 50%; }
    Label { text: "x"; font-size: auto; }
    Label { text: "x"; font-size: ui 11px; }
}
)L",
                                   "bad.layout"));
    const std::string e = f.errors();
    CHECK_NE(e.find("bad.layout:3:35: error: font-size: unitless length"), std::string::npos);
    CHECK_NE(e.find("bad.layout:4:35: error: font-size: % not allowed here"), std::string::npos);
    CHECK_NE(e.find("bad.layout:5:35: error: font-size: invalid font size 'auto'"), std::string::npos);
    CHECK_NE(e.find("font-size: one value expected"), std::string::npos);

    // Zero size known when drawing: inherited size, with a warning.
    REQUIRE_MESSAGE(f.engine.load_text(R"L(Label #main { text: "x"; font-size: ($n * 1px); })L", "zero.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 100, 20}, {{"n", 0}}, p);
    REQUIRE_EQ(p.fonts.size(), 1);
    CHECK_EQ(p.fonts[0].size, 12);
    CHECK_NE(f.errors().find("warning: invalid font size"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("Label: one line per \\n, block centered, lines aligned and cut one by one")
{
    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_text(R"L(
Column #main {
    align: start;
    Label #two { text: "ab\ncdefgh"; }
    Label #tall { text: "ab\ncd"; height: 60px; text-align: right; width: 100px; }
    Label #narrow { text: "ab\ncdefghijklmnop"; width: 40px; }
    Label #last { text: "ab\n"; }
}
)L",
                                       "lines.layout"),
                    f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 400, 400}, {}, p);
    CHECK_EQ(f.errors(), "");

    // Width of the longest line, height of two lines (font of 12 px).
    const Rect two = f.box("main/two").rect;
    CHECK_EQ(two.h, 24);
    REQUIRE_GE(p.texts.size(), 2);
    CHECK_EQ(p.texts[0], "ab");
    CHECK_EQ(p.texts[1], "cdefgh");
    CHECK_EQ(p.positions[1].y - p.positions[0].y, 12);
    CHECK_GT(two.w, 0);

    // Block of 24 px centered in 60 px, each line on the right.
    const Rect tall = f.box("main/tall").rect;
    const auto at = [&](const std::string& text) {
        const auto it = std::ranges::find(p.texts, text);
        REQUIRE_NE(it, p.texts.end());
        return std::size_t(it - p.texts.begin());
    };
    const std::size_t cd = at("cd");
    CHECK_EQ(p.texts[cd - 1], "ab");
    CHECK_EQ(p.positions[cd - 1].y - tall.y, 18 + (p.positions[cd].y - tall.y - 30));   // block from 18 to 42
    CHECK_GT(p.positions[cd].y, tall.y + 30);
    CHECK_GT(p.positions[cd].x, tall.x + 60);   // on the right

    // Only the line that does not fit is cut.
    const auto narrow = std::ranges::find_if(p.texts, [](const std::string& s) { return s.starts_with("cdef") && s.ends_with("…"); });
    CHECK_NE(narrow, p.texts.end());

    // A final line feed: an empty last line, which counts in the height.
    CHECK_EQ(f.box("main/last").rect.h, 24);
}

namespace {

// --------------------------------------------------------------------------
// Faces of Inter loaded in the family `ui`, besides its regular face.
// --------------------------------------------------------------------------
void load_inter_faces(Engine& engine)
{
    const std::string dir = SIMPLE_LAYOUT_FONT_DIR;
    REQUIRE(engine.load_font_file(dir + "/Inter-Bold.ttf", {.family = "ui", .weight = FontWeight::Bold}));
    REQUIRE(engine.load_font_file(dir + "/Inter-Italic.ttf", {.family = "ui", .style = FontStyle::Italic}));
    REQUIRE(engine.load_font_file(dir + "/Inter-BoldItalic.ttf", {.family = "ui", .weight = FontWeight::Bold, .style = FontStyle::Italic}));
}

// --------------------------------------------------------------------------
// A diagnostic of `errors` at the line `line` of `file` contains `message`.
// --------------------------------------------------------------------------
bool has_diagnostic(const std::string& errors, const std::string& file, int line, const std::string& message)
{
    std::istringstream in(errors);
    const std::string prefix = file + ":" + std::to_string(line) + ":";
    for (std::string s; std::getline(in, s);) {
        if (s.starts_with(prefix) && s.find(message) != std::string::npos) {
            return true;
        }
    }
    return false;
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("font: weight and style set back when not written, family and size kept")
{
    Fixture f;
    load_inter_faces(f.engine);
    const char* src = R"L(
$small = ui bold 9px;
Column #main {
    font: ui italic 20px;
    Label { text: "bold"; font: bold; }
    Label { text: "weight"; font-weight: bold; }
    Label { text: "inherited"; }
    Label { text: "em"; font: 1.5em; }
    Label { text: "all"; font: ui bold italic 10px; }
    Label { text: "variable"; font: $small; }
    Label { text: "after"; font-weight: bold; font: ui; }
    Label { text: "before"; font: ui; font-style: italic; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "faces.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 400, 800}, {}, p);
    const auto font = [&](const std::string& text) {
        const auto it = std::ranges::find(p.texts, text);
        REQUIRE_NE(it, p.texts.end());
        return p.fonts[std::size_t(it - p.texts.begin())];
    };
    const auto face = [&](const std::string& text) { return std::pair(font(text).weight, font(text).style); };
    CHECK_EQ(face("bold"), std::pair(FontWeight::Bold, FontStyle::Normal));   // style set back
    CHECK_EQ(font("bold").family, "ui");
    CHECK_EQ(font("bold").size, 20);
    CHECK_EQ(face("weight"), std::pair(FontWeight::Bold, FontStyle::Italic));
    CHECK_EQ(face("inherited"), std::pair(FontWeight::Regular, FontStyle::Italic));
    CHECK_EQ(face("em"), std::pair(FontWeight::Regular, FontStyle::Normal));
    CHECK_EQ(font("em").size, 30);
    CHECK_EQ(face("all"), std::pair(FontWeight::Bold, FontStyle::Italic));
    CHECK_EQ(font("all").size, 10);
    CHECK_EQ(face("variable"), std::pair(FontWeight::Bold, FontStyle::Normal));
    CHECK_EQ(font("variable").size, 9);
    CHECK_EQ(face("after"), std::pair(FontWeight::Regular, FontStyle::Normal));   // the shorthand written after it wins
    CHECK_EQ(face("before"), std::pair(FontWeight::Regular, FontStyle::Italic));
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("font: bold text measured with its face, wider than the regular one")
{
    Fixture f;
    load_inter_faces(f.engine);
    REQUIRE_MESSAGE(f.engine.load_text(R"L(
Row #main {
    Label #regular { text: "Wide text"; }
    Label #bold { text: "Wide text"; font-weight: bold; }
}
)L",
                                       "measure.layout"),
                    f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 400, 40}, {}, p);
    CHECK_GT(f.box("main/bold").rect.w, f.box("main/regular").rect.w);
}

// --------------------------------------------------------------------------
TEST_CASE("font: a face that the family does not have is its regular face, with a warning")
{
    Fixture f;   // `ui`: regular face only
    REQUIRE_MESSAGE(f.engine.load_text(R"L(
Column #main {
    Label { text: "bold"; font-weight: bold; }
    Label { text: "italic"; font: ui italic; }
    Column { font-weight: bold; Label { text: "inherited"; } }
}
)L",
                                       "missing.layout"),
                    f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 400, 200}, {}, p);
    REQUIRE_EQ(p.fonts.size(), 3);
    for (const Font& font : p.fonts) {
        CHECK_EQ(font.weight, FontWeight::Regular);
        CHECK_EQ(font.style, FontStyle::Normal);
    }
    const std::string e = f.errors();
    CHECK(has_diagnostic(e, "missing.layout", 3, "warning: font family ui has no bold face: regular face used"));
    CHECK(has_diagnostic(e, "missing.layout", 4, "warning: font family ui has no italic face: regular face used"));
    CHECK(has_diagnostic(e, "missing.layout", 5, "warning: font family ui has no bold face"));
    // Once on line 5: the Label that inherits the weight says nothing.
    CHECK_EQ(e.find("missing.layout:5:", e.find("missing.layout:5:") + 1), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("font: order of the parts, families and faces checked on loading")
{
    Fixture f;
    REQUIRE(
        f.engine.load_font_file(std::string(SIMPLE_LAYOUT_FONT_DIR) + "/Inter-Bold.ttf", {.family = "heavy", .weight = FontWeight::Bold}));
    CHECK_FALSE(f.engine.load_text(R"L(
Column #main {
    Label { text: "a"; font: 12px ui; }
    Label { text: "b"; font: ui italic bold; }
    Label { text: "c"; font: ui ui; }
    Label { text: "d"; font: nope bold; }
    Label { text: "e"; font: heavy; }
    Label { text: "f"; font-weight: heavy; }
    Label { text: "g"; font-style: oblique; }
    Label { text: "h"; font-name: heavy; }
}
)L",
                                   "bad.layout"));
    const std::string e = f.errors();
    const std::string order = "error: font: '[family] [weight] [style] [size]' expected, in this order";
    CHECK_MESSAGE(has_diagnostic(e, "bad.layout", 3, order), e);
    CHECK(has_diagnostic(e, "bad.layout", 4, order));
    CHECK(has_diagnostic(e, "bad.layout", 5, order));
    CHECK(has_diagnostic(e, "bad.layout", 6, "error: font: invalid font family 'nope'"));
    CHECK(has_diagnostic(e, "bad.layout", 7, "error: font: font family without a regular face 'heavy'"));
    CHECK(has_diagnostic(e, "bad.layout", 8, "error: font-weight: invalid value (expected: regular, bold) 'heavy'"));
    CHECK(has_diagnostic(e, "bad.layout", 9, "error: font-style: invalid value (expected: normal, italic) 'oblique'"));
    CHECK(has_diagnostic(e, "bad.layout", 10, "error: font-name: font family without a regular face 'heavy'"));

    // Each part alone, and a part that comes from a variable, not counted in the order.
    CHECK_MESSAGE(f.engine.load_text(R"L(
Column #main {
    Label { text: "a"; font: bold; }
    Label { text: "b"; font: italic 9px; }
    Label { text: "c"; font: 1.5em; }
    Label { text: "d"; font: ui regular normal 12px; }
    Label { text: "e"; font: ($n > 1 ? bold : regular) 12px; }
    Label { text: "f"; font: ui $style; }
}
)L",
                                     "good.layout"),
                  f.errors());
}

// --------------------------------------------------------------------------
TEST_CASE("Engine: faces loaded from a file, from memory or from a FontFile; refusals")
{
    const std::string dir = SIMPLE_LAYOUT_FONT_DIR;
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    const auto last_error = [&] {
        const std::vector<Diagnostic> diagnostics = log->take();
        REQUIRE_EQ(diagnostics.size(), 1);
        return diagnostics[0].to_string();
    };
    CHECK_FALSE(engine.load_font_file(dir + "/missing.ttf", {.family = "x"}));
    CHECK_NE(last_error().find("font file not found"), std::string::npos);
    CHECK_FALSE(engine.load_font_data({1, 2, 3}, {.family = "x"}, "junk.ttf"));
    CHECK_NE(last_error().find("junk.ttf: error: not a TrueType font"), std::string::npos);
    CHECK_FALSE(engine.load_font_file(dir + "/Inter-Regular.ttf", {.family = "bold"}));
    CHECK_NE(last_error().find("'bold' is not a font family name"), std::string::npos);
    CHECK_FALSE(engine.load_font_file(dir + "/Inter-Regular.ttf", {.family = ""}));
    CHECK_NE(last_error().find("font without a family"), std::string::npos);
    CHECK_FALSE(engine.load_font(nullptr, {.family = "x"}));

    std::ifstream in(dir + "/JetBrainsMono-Regular.ttf", std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(engine.load_font_data(std::move(bytes), {.family = "mono"}, "JetBrainsMono-Regular.ttf"));
    CHECK(engine.load_font(FontFile::load(dir + "/JetBrainsMono-Bold.ttf"), {.family = "mono", .weight = FontWeight::Bold}));
    CHECK(engine.load_font_file(dir + "/Inter-Regular.ttf", {.family = "mono", .fallback = true}));
    CHECK_MESSAGE(engine.load_text(R"L(Label #main { text: "x"; font: mono bold 12px; })L", "t.layout"), log->take_text());
}

// --------------------------------------------------------------------------
TEST_CASE("font-size: em multiplies the inherited size")
{
    Fixture f;
    const char* src = R"L(
$ratio = 1.5em;
style large { font-size: 2em; }
style small { font-size: 0.5em; }
Column #main {
    font: ui 20px;
    Label { text: "size"; font-size: 1.5em; }
    Label { text: "font"; font: ui 0.5em; }
    Label { text: "variable"; font-size: ($ratio * 2); }
    Label { text: "context"; font-size: ($n * 1em); }
    Label { text: "styles"; use large; use small; }
    Label { text: "zoom"; zoom: 2; font-size: 1.5em; }
    Column { font-size: 1.5em; Label { text: "nested"; font-size: 1.5em; } Label { text: "inherited"; } }
    Column { zoom: 2; Label { text: "zoomed parent"; font-size: 1.5em; } }
    Column { font-size: 10dpx; Label { text: "device"; zoom: 2; font-size: 1.5em; } }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "em.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 800, 2000}, {{"n", 3}}, p, {.scale = 2});
    const auto size = [&](const std::string& text) {
        const auto it = std::ranges::find(p.texts, text);
        REQUIRE_NE(it, p.texts.end());
        return p.fonts[std::size_t(it - p.texts.begin())].size;
    };
    CHECK_EQ(size("size"), 60);
    CHECK_EQ(size("font"), 20);
    CHECK_EQ(size("variable"), 120);
    CHECK_EQ(size("context"), 120);
    CHECK_EQ(size("styles"), 20);   // the last style wins, factors are not multiplied
    CHECK_EQ(size("zoom"), 120);
    CHECK_EQ(size("nested"), 90);
    CHECK_EQ(size("inherited"), 60);
    CHECK_EQ(size("zoomed parent"), 120);
    CHECK_EQ(size("device"), 15);   // inherited dpx: neither scale nor zoom
    CHECK_EQ(f.errors(), "");

    // Root: default size of the theme.
    REQUIRE_MESSAGE(f.engine.load_text(R"L(Label #main { text: "x"; font-size: 2em; })L", "root.layout"), f.errors());
    RecordingPainter root;
    f.engine.draw("", {0, 0, 100, 40}, {}, root);
    REQUIRE_EQ(root.fonts.size(), 1);
    CHECK_EQ(root.fonts[0].size, 24);
}

// --------------------------------------------------------------------------
TEST_CASE("em: rejected outside of fonts")
{
    Fixture f;
    CHECK_FALSE(f.engine.load_text(R"L(
Column #main {
    padding: 1em;
    width: 2em;
    Label { text: "x"; font-size: (1em + 2px); }
}
)L",
                                   "em.layout"));
    const std::string e = f.errors();
    CHECK_NE(e.find("error: padding: em not allowed here"), std::string::npos);
    CHECK_NE(e.find("error: width: em not allowed here"), std::string::npos);
    CHECK_NE(e.find("error: incompatible units: em + px"), std::string::npos);

    // Unit only known when drawing: property removed, with a warning.
    REQUIRE_MESSAGE(f.engine.load_text("Row #main { gap: ($n * 1em); }", "gap.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("", {0, 0, 100, 20}, {{"n", 1}}, p);
    CHECK_NE(f.errors().find("warning: gap: em not allowed here"), std::string::npos);

    // Zero factor: inherited size, with a warning.
    REQUIRE_MESSAGE(f.engine.load_text(R"L(Label #main { text: "x"; font-size: 0em; })L", "zero.layout"), f.errors());
    RecordingPainter zero;
    f.engine.draw("", {0, 0, 100, 20}, {}, zero);
    REQUIRE_EQ(zero.fonts.size(), 1);
    CHECK_EQ(zero.fonts[0].size, 12);
    CHECK_NE(f.errors().find("warning: invalid font size"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("units: strict arithmetic")
{
    Fixture f;
    const char* src = R"L(
$pad = 8px;
Row #main {
    padding: ($pad * 2);
    gap: ($pad + 4);
    margin: ($pad + 1dpx);
    rounding: ($pad * $pad);
    grow: ($pad / 4px);
    if $pad > 4 { visible: false; }
}
)L";
    CHECK_FALSE(f.engine.load_text(src, "calc.layout"));
    const std::string e = f.errors();
    CHECK_NE(e.find("error: incompatible units: px + unitless"), std::string::npos);
    CHECK_NE(e.find("incompatible units: px + dpx"), std::string::npos);
    CHECK_NE(e.find("incompatible units: px * px"), std::string::npos);
    CHECK_NE(e.find("incompatible units: px > unitless"), std::string::npos);
    CHECK_EQ(e.find("calc.layout:4:"), std::string::npos);
    CHECK_EQ(e.find("calc.layout:8:"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("units: px follows the scale, dpx does not; global scope number to convert")
{
    Fixture f;
    const char* src = R"L(
Row #main {
    Spacer #logical { width: 10px; height: 4px; }
    Spacer #device { width: 10dpx; height: 4px; }
    Spacer #raw { width: $w; height: 4px; }
    Spacer #converted { width: ($w * 1px); height: 4px; }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "scale.layout"), f.errors());
    RecordingPainter p;
    DrawOptions opt;
    opt.scale = 2;
    f.engine.draw("", {0, 0, 400, 20}, {{"w", 30}}, p, opt);
    CHECK_EQ(f.box("main/logical").rect.w, doctest::Approx(20));
    CHECK_EQ(f.box("main/device").rect.w, doctest::Approx(10));
    CHECK_EQ(f.box("main/raw").rect.w, doctest::Approx(0));
    CHECK_EQ(f.box("main/converted").rect.w, doctest::Approx(60));
    CHECK_NE(f.errors().find("scale.layout:5:5: warning: width: unitless length"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: actions called at the end of the frame")
{
    Fixture f;
    std::vector<std::string> calls;
    f.engine.on("select", [&](int i) { calls.push_back("select " + std::to_string(i)); });
    f.engine.on("tempo", [&](const std::string& what, double v) { calls.push_back(what + " " + std::to_string(int(v))); });
    const char* src = R"L(
Column #main {
    for $item, $i in $items {
        Button { height: 20px; text: $item; on click: select($i); }
    }
    Slider {
        height: 20px;
        min: 0;
        max: 100;
        value: 50;
        on change: tempo("change", $value);
        on release: tempo("release", $value);
        on release: tempo("half {$value}", ($value / 2));
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "interactive.layout"), f.errors());
    const nlohmann::json data = {{"items", {"a", "b"}}};

    ImGuiHeadless gui(200, 100);
    std::size_t called = 0;
    const auto frame = [&](float x, float y, bool down) { gui.step(x, y, down, [&] { called = f.engine.frame("main", data); }); };

    // Second button: click on release, action called by frame().
    frame(10, 25, false);
    frame(10, 25, true);
    CHECK_EQ(called, 0);
    frame(10, 25, false);
    CHECK_EQ(called, 1);
    CHECK_EQ(calls, std::vector<std::string>{"select 1"});

    // Slider (y from 40 to 60): dragged to a quarter, then released.
    calls.clear();
    frame(50, 50, true);
    CHECK_EQ(called, 1);
    frame(50, 50, false);
    CHECK_EQ(calls, (std::vector<std::string>{"change 25", "release 25", "half 25 12"}));
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: Combo list, TextEdit typing from ImGui characters, keyboard captured for ImGui")
{
    Fixture f;
    std::vector<std::string> calls;
    f.engine.on("select", [&](int i) { calls.push_back("select " + std::to_string(i)); });
    f.engine.on("rename", [&](const std::string& s) { calls.push_back("rename " + s); });
    const char* src = R"L(
Column #main {
    Combo { items: $keys; value: 0; on change: select($value); }
    Spacer { height: 60px; }
    TextEdit { height: 20px; value: "x"; on change: rename($value); }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "controls.layout"), f.errors());
    const nlohmann::json data = {{"keys", {"C", "D", "E"}}};

    ImGuiHeadless gui(200, 200);
    std::size_t called = 0;
    const auto mouse = [&](float x, float y, bool down, const char* text = nullptr) {
        gui.step(x, y, down, [&] { called = f.engine.frame("main", data); }, text);
    };

    // Combo (height 22): the list opens on release and takes the keyboard.
    mouse(10, 10, false);
    mouse(10, 10, true);
    mouse(10, 10, false);
    CHECK(f.engine.captures_keyboard());
    mouse(10, 22 + 22 + 5, true);   // second item
    mouse(10, 22 + 22 + 5, false);
    CHECK_EQ(called, 1);
    CHECK_FALSE(f.engine.captures_keyboard());

    // TextEdit (y from 82 to 102): focus, then ImGui knows it on the next frame (keyboard, platform text
    // input); the text comes from the characters typed in ImGui.
    mouse(190, 90, true);
    mouse(190, 90, false);
    CHECK(f.engine.captures_keyboard());
    bool keyboard = false, text_input = false;
    gui.step(
        190, 90, false,
        [&] {
            keyboard = ImGui::GetIO().WantCaptureKeyboard;
            text_input = ImGui::GetIO().WantTextInput;
            called = f.engine.frame("main", data);
        },
        "yé");
    CHECK(keyboard);
    CHECK(text_input);
    CHECK_EQ(calls, (std::vector<std::string>{"select 1", "rename xyé"}));
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: wheel taken from the ImGui window that holds the layout")
{
    Fixture f({.control = {}, .border = Color::rgb(0x123456), .muted = Color::rgb(0x654321)});
    REQUIRE_MESSAGE(f.engine.load_text(R"L(Column #main { TextEdit { height: 60px; multiline: true; value: $notes; } })L", "wheel.layout"),
                    f.errors());
    const nlohmann::json data = {{"notes", "0\n1\n2\n3\n4\n5\n6\n7"}};

    ImGuiHeadless gui(400, 400);
    float window_scroll = 0;
    bool rest = false, hover = false;
    const auto frame = [&](float x, float y, float wheel) {
        ImGui::GetIO().AddMouseWheelEvent(0, wheel);
        gui.step(x, y, false, [&] {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize({200, 200});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration & ~ImGuiWindowFlags_NoScrollbar);
            ImGui::PopStyleVar();
            f.engine.frame("main", data, {.in_window = true});
            ImGui::Dummy({10, 500});   // the window itself can scroll
            window_scroll = ImGui::GetScrollY();
            rest = has_vertex_color(*ImGui::GetWindowDrawList(), Color::rgb(0x123456));
            hover = has_vertex_color(*ImGui::GetWindowDrawList(), Color::rgb(0x654321));
            ImGui::End();
        });
    };
    frame(50, 30, 0);
    frame(50, 30, 0);
    frame(50, 30, 0);
    CHECK(rest);
    CHECK_FALSE(hover);
    frame(50, 30, -1);
    frame(50, 30, 0);
    CHECK_EQ(window_scroll, 0);   // the wheel scrolled the text
    CHECK_EQ(f.errors(), "");
    frame(50, 150, 0);   // elsewhere in the window: the wheel is for it
    frame(50, 150, 0);
    frame(50, 150, -1);
    frame(50, 150, 0);
    CHECK_GT(window_scroll, 0);
}

// --------------------------------------------------------------------------
TEST_CASE("Scroll: directions, padding and border, static output without bars")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    Scroll #v { height: 50px; padding: 6px; border: 2px #f2a541; Spacer { width: 300px; height: 80px; } }
    Scroll #h { height: 50px; direction: horizontal; Spacer { width: 300px; height: 80px; margin: 3px; } }
    Scroll #b { height: 50px; direction: both; Spacer { width: 300px; height: 80px; } }
    Scroll #small { height: 50px; direction: both; Spacer { width: 10px; height: 10px; } }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "scroll.layout"), f.errors());
    const auto child = [&](const std::string& id) { return f.box("main/" + id + "/spacer0").rect; };
    const auto check = [](const Rect& r, const Rect& expected) {
        CHECK_EQ(r.x, expected.x);
        CHECK_EQ(r.y, expected.y);
        CHECK_EQ(r.w, expected.w);
        CHECK_EQ(r.h, expected.h);
    };

    RecordingPainter p;
    f.engine.draw("", {0, 0, 100, 200}, {}, p);
    check(child("v"), {6, 6, 88, 80});
    check(child("h"), {3, 53, 300, 44});
    check(child("b"), {0, 100, 300, 80});
    check(child("small"), {0, 150, 100, 50});

    ImGuiHeadless gui(100, 200);
    gui.step(-1, -1, false, [&] { f.engine.frame("main"); });
    check(child("v"), {6, 6, 76, 80});   // bar of 12 inside the border of 2, padding included
    check(child("h"), {3, 53, 300, 32});
    check(child("b"), {0, 100, 300, 80});
    check(child("small"), {0, 150, 100, 50});
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("visible: an invisible child takes no cell of a Grid and does not count in the size of a Stack")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    padding: 0;
    gap: 0;
    align: start;
    Grid #grid {
        width: 400px;
        columns: 2;
        cell-height: 30px;
        gap: 10px;
        Label #a { text: "a"; }
        Label #b { text: "b"; visible: $show; }
        Label #c { text: "c"; }
    }
    Stack #stack {
        Spacer #big { width: 100px; height: 50px; visible: $show; }
        Spacer #small { width: 20px; height: 10px; }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "invisible.layout"), f.errors());
    const auto check = [&](const std::string& path, const Rect& r) {
        CAPTURE(path);
        const Rect& b = f.box(path).rect;
        CHECK_EQ(b.x, doctest::Approx(r.x));
        CHECK_EQ(b.y, doctest::Approx(r.y));
        CHECK_EQ(b.w, doctest::Approx(r.w));
        CHECK_EQ(b.h, doctest::Approx(r.h));
    };

    RecordingPainter hidden;
    f.engine.draw("main", {0, 0, 400, 300}, {{"show", false}}, hidden);
    CHECK_EQ(f.errors(), "");
    CHECK_EQ(hidden.texts, (std::vector<std::string>{"a", "c"}));
    check("main/grid", {0, 0, 400, 30});
    check("main/grid/a", {0, 0, 195, 30});
    CHECK(std::none_of(f.engine.boxes().begin(), f.engine.boxes().end(), [](const auto& b) { return b.path == "main/grid/b"; }));
    check("main/grid/c", {205, 0, 195, 30});
    check("main/stack", {0, 30, 20, 10});

    RecordingPainter shown;
    f.engine.draw("main", {0, 0, 400, 300}, {{"show", true}}, shown);
    CHECK_EQ(shown.texts, (std::vector<std::string>{"a", "b", "c"}));
    check("main/grid", {0, 0, 400, 70});
    check("main/grid/b", {205, 0, 195, 30});
    check("main/grid/c", {0, 40, 195, 30});
    check("main/stack", {0, 70, 100, 50});
}

// --------------------------------------------------------------------------
TEST_CASE("margin: a child of a Grid fills its cell minus its margin, a child of a Stack is anchored inside it")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    padding: 0;
    gap: 0;
    align: start;
    Grid #grid {
        width: 400px;
        columns: 2;
        cell-height: 30px;
        gap: 10px;
        Label #a { text: "a"; margin: 4px 8px; }
        Label #b { text: "b"; margin-left: 20px; }
    }
    Stack #stack {
        Spacer #big { width: 100px; height: 50px; }
        Spacer #tl { width: 20px; height: 10px; margin: 5px 0 0 6px; }
        Spacer #br { width: 20px; height: 10px; anchor: bottom-right; margin: 0 7px 3px 0; }
        Spacer #wide { width: 20px; height: 10px; margin-left: 110px; }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "margin.layout"), f.errors());
    const auto check = [&](const std::string& path, const Rect& r) {
        CAPTURE(path);
        const Rect& b = f.box(path).rect;
        CHECK_EQ(b.x, doctest::Approx(r.x));
        CHECK_EQ(b.y, doctest::Approx(r.y));
        CHECK_EQ(b.w, doctest::Approx(r.w));
        CHECK_EQ(b.h, doctest::Approx(r.h));
    };

    RecordingPainter p;
    f.engine.draw("main", {0, 0, 400, 300}, {}, p);
    CHECK_EQ(f.errors(), "");
    check("main/grid", {0, 0, 400, 30});
    check("main/grid/a", {8, 4, 179, 22});
    check("main/grid/b", {225, 0, 175, 30});
    // Size of the Stack: the widest child with its margin (110 + 20), the tallest one (50).
    check("main/stack", {0, 30, 130, 50});
    check("main/stack/tl", {6, 35, 20, 10});
    check("main/stack/br", {103, 67, 20, 10});
    check("main/stack/wide", {110, 30, 20, 10});
}

// --------------------------------------------------------------------------
TEST_CASE("Stack: the % of the children refer to the size it gets, after flex")
{
    Fixture f;
    const char* src = R"L(
Row #main {
    padding: 0;
    gap: 0;
    Spacer #fixed { width: 100px; }
    Stack #stack {
        grow: 1;
        Spacer #half { width: 50%; height: 50%; anchor: bottom-right; }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "stack-flex.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 400, 100}, {}, p);
    CHECK_EQ(f.errors(), "");
    const Rect& s = f.box("main/stack").rect;
    CHECK_EQ(s.x, doctest::Approx(100));
    CHECK_EQ(s.w, doctest::Approx(300));
    const Rect& h = f.box("main/stack/half").rect;
    CHECK_EQ(h.w, doctest::Approx(150));
    CHECK_EQ(h.h, doctest::Approx(s.h * 0.5f));
    CHECK_EQ(h.x + h.w, doctest::Approx(400));
    CHECK_EQ(h.y + h.h, doctest::Approx(s.y + s.h));
}

// --------------------------------------------------------------------------
TEST_CASE("enabled: half opacity without a :disabled block on the outermost disabled node, static output included")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    Label { text: "a"; color: #ff0000; }
    Label { text: "b"; color: #ff0000; enabled: false; }
    Label { text: "c"; color: #ff0000; enabled: false; :disabled { color: #00ff00; } }
    Row {
        enabled: $off;
        background: #0000ff;
        Label { text: "d"; color: #ff0000; :disabled { color: #00ff00; } }
    }
    Row {
        enabled: false;
        background: #0000ff;
        :disabled { background: #00ff00; }
        Label { text: "e"; color: #ff0000; }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "enabled.layout"), f.errors());
    RecordingPainter p;
    f.engine.draw("main", {0, 0, 400, 300}, {{"off", false}}, p);
    CHECK_EQ(f.errors(), "");
    REQUIRE_EQ(p.texts, (std::vector<std::string>{"a", "b", "c", "d", "e"}));
    CHECK_EQ(p.colors[0], Color::rgb(0xff0000));
    CHECK_EQ(p.colors[1], Color::rgb(0xff0000, 128));
    CHECK_EQ(p.colors[2], Color::rgb(0x00ff00));        // its :disabled block, no half opacity
    CHECK_EQ(p.colors[3], Color::rgb(0x00ff00, 128));   // its block, and the half opacity of the Row
    CHECK_EQ(p.colors[4], Color::rgb(0xff0000));        // in a Row that has a :disabled block
    REQUIRE_EQ(p.fills.size(), 2);
    CHECK_EQ(p.fills[0].color, Color::rgb(0x0000ff, 128));
    CHECK_EQ(p.fills[1].color, Color::rgb(0x00ff00));
}

// --------------------------------------------------------------------------
TEST_CASE("Overlay: out of the layout of its parent, child centered in the root")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    gap: 10px;
    padding: 20px;
    Overlay {
        visible: $open;
        padding: 10px;
        zoom: 2;
        Column { width: 40px; height: 10px; margin: 0 0 0 5px; }
    }
    Label #a { text: "a"; height: 20px; }
    Grid { columns: 2; cell-height: 30px; Overlay { visible: $big; Column { width: 100%; height: 900px; } } Label #cell { text: "b"; } }
    Overlay { visible: $open; background: #00000000; Column { width: 50%; height: 25%; } Overlay { Label #inner { text: "in"; } } }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "overlay.layout"), f.errors());
    const auto draw = [&](bool open, bool big, RecordingPainter& p) {
        f.engine.draw("main", {0, 0, 400, 200}, {{"open", open}, {"big", big}}, p);
        CHECK_EQ(f.errors(), "");
    };
    const auto check = [&](const std::string& path, const Rect& r) {
        CAPTURE(path);
        const Rect& b = f.box(path).rect;
        CHECK_EQ(b.x, doctest::Approx(r.x));
        CHECK_EQ(b.y, doctest::Approx(r.y));
        CHECK_EQ(b.w, doctest::Approx(r.w));
        CHECK_EQ(b.h, doctest::Approx(r.h));
    };

    RecordingPainter closed, p, big;
    draw(false, false, closed);
    CHECK(closed.rects.empty());   // no background
    CHECK_EQ(closed.texts, (std::vector<std::string>{"a", "b"}));
    check("main/a", {20, 20, 360, 20});
    check("main/grid0/cell", {20, 50, 180, 30});

    draw(true, false, p);
    check("main/a", {20, 20, 360, 20});   // nothing moves
    check("main/grid0/cell", {20, 50, 180, 30});
    check("main/overlay0", {0, 0, 400, 200});
    check("main/overlay0/column0", {165, 90, 80, 20});   // zoom 2: padding 20, left margin 10
    check("main/overlay1/column0", {100, 75, 200, 50});
    CHECK_EQ(p.texts, (std::vector<std::string>{"a", "b", "in"}));   // the nested Overlay last
    REQUIRE_EQ(p.rects.size(), 2);                                   // backgrounds: the first one and the nested one
    CHECK_EQ(p.rects[0].w, 400);
    CHECK_EQ(p.fills[0].color.a, 128);

    // Limited to the root; in file order, between the other two.
    draw(true, true, big);
    check("main/grid0/overlay0/column0", {0, 0, 400, 200});
    std::vector<std::string> order;
    for (const auto& b : f.engine.boxes()) {
        if (b.type == "Overlay") {
            order.push_back(b.path);
        }
    }
    CHECK_EQ(order, (std::vector<std::string>{"main/overlay0", "main/grid0/overlay0", "main/overlay1", "main/overlay1/overlay0"}));

    // Not a root, even split.
    REQUIRE(f.engine.load_text("Row #main { Overlay #o; } Overlay #o { Row { } Row { } }"));
    CHECK_FALSE(f.engine.show("o"));
    CHECK_NE(f.errors().find("is an Overlay"), std::string::npos);
    RecordingPainter q;
    f.engine.draw("o", {0, 0, 10, 10}, {}, q);
    CHECK_NE(f.errors().find("cannot be a root"), std::string::npos);
    f.engine.draw("main", {0, 0, 10, 10}, {}, q);
    CHECK_NE(f.errors().find("only one child expected"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: Overlay opened, then closed by Escape through a component event")
{
    Fixture f;
    nlohmann::json data{{"open", false}};
    f.engine.on("open", [&] { data["open"] = true; });
    f.engine.on("cancel", [&] { data["open"] = false; });
    REQUIRE_MESSAGE(f.engine.load_text(R"L(
component Popup(event cancel) { Overlay { on close: trigger cancel(); Column { width: 20px; height: 20px; } } }
Column #main {
    Button { grow: 1; text: "x"; on click: open(); }
    Popup { visible: $open; on cancel: cancel(); }
}
)L",
                                       data, "overlay.layout"),
                    f.errors());
    ImGuiHeadless gui(100, 100);
    const auto step = [&](bool down) { gui.step(5, 5, down, [&] { f.engine.frame("main", data); }); };
    step(false);
    step(true);
    step(false);
    CHECK_EQ(data["open"], true);
    step(false);
    CHECK(f.engine.captures_keyboard());
    step(false);
    CHECK(ImGui::GetIO().WantCaptureKeyboard);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    step(false);
    CHECK_EQ(data["open"], false);
    data["open"] = true;   // reopened, key still held down: repeat ignored
    for (int i = 0; i < 120; ++i) {
        step(false);
    }
    CHECK_EQ(data["open"], true);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("Dialog: out of the layout of its parent, anchored in the root, title bar")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    gap: 10px;
    padding: 20px;
    Dialog #centered { visible: $open; title: "T"; width: 100px; on close: close(); Label #in { text: "in"; height: 20px; margin: 0 0 4px 0; } }
    Label #a { text: "a"; height: 20px; }
    Grid { columns: 2; cell-height: 30px; Dialog #corner { visible: $open; anchor: top-right; x: -16px; y: 16px; width: 50%; padding: 0; } Label #cell { text: "b"; } }
    Dialog #big { visible: $big; anchor: bottom; y: 50px; Column { width: 900px; height: 900px; } }
    Dialog #zoomed { visible: $open; anchor: top-left; zoom: 2; title: "A title wider than the content"; on close: close(); }
}
)L";
    f.engine.on("close", [] {});
    REQUIRE_MESSAGE(f.engine.load_text(src, "dialog.layout"), f.errors());
    const auto draw = [&](bool open, bool big, RecordingPainter& p) {
        f.engine.draw("main", {0, 0, 400, 200}, {{"open", open}, {"big", big}}, p);
        CHECK_EQ(f.errors(), "");
    };
    const auto check = [&](const std::string& path, const Rect& r) {
        CAPTURE(path);
        const Rect& b = f.box(path).rect;
        CHECK_EQ(b.x, doctest::Approx(r.x));
        CHECK_EQ(b.y, doctest::Approx(r.y));
        CHECK_EQ(b.w, doctest::Approx(r.w));
        CHECK_EQ(b.h, doctest::Approx(r.h));
    };

    RecordingPainter closed, p, big;
    draw(false, false, closed);
    CHECK_EQ(closed.texts, (std::vector<std::string>{"a", "b"}));
    draw(true, false, p);
    check("main/a", {20, 20, 360, 20});   // nothing moves
    check("main/grid0/cell", {20, 50, 180, 30});
    check("main/centered", {150, 60, 100, 80});   // 28 + 14 + 24 + 14
    check("main/centered/in", {164, 102, 72, 20});
    check("main/grid0/corner", {184, 16, 200, 28});   // without content: the title bar
    CHECK_EQ(f.box("main/zoomed").rect.h, doctest::Approx(2 * 56));
    CHECK_GT(f.box("main/zoomed").rect.w, 2 * 100);
    // Reading order, after the tree; the whole title is drawn.
    CHECK_EQ(p.texts, (std::vector<std::string>{"a", "b", "T", "in", "A title wider than the content"}));

    // Limited to the root.
    draw(false, true, big);
    check("main/big", {0, 0, 400, 200});

    // Not a root, a single child.
    REQUIRE(f.engine.load_text("Row #main { Dialog #d; } Dialog #d { Row { } Row { } }"));
    CHECK_FALSE(f.engine.show("d"));
    CHECK_NE(f.errors().find("is a Dialog"), std::string::npos);
    RecordingPainter q;
    f.engine.draw("d", {0, 0, 10, 10}, {}, q);
    CHECK_NE(f.errors().find("cannot be a root"), std::string::npos);
    f.engine.draw("main", {0, 0, 10, 10}, {}, q);
    CHECK_NE(f.errors().find("Dialog: only one child expected"), std::string::npos);
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: Dialog moved in the same frame as the pointer, then closed by its cross")
{
    Fixture f;
    nlohmann::json data{{"open", true}};
    f.engine.on("close", [&] { data["open"] = false; });
    REQUIRE_MESSAGE(f.engine.load_text(R"L(
Column #main {
    Dialog #d { visible: $open; title: "T"; width: 100px; height: 60px; anchor: top-left; on close: close(); }
}
)L",
                                       data, "dialog.layout"),
                    f.errors());
    ImGuiHeadless gui(300, 200);
    const auto step = [&](float x, float y, bool down) { gui.step(x, y, down, [&] { f.engine.frame("main", data); }); };
    const auto check = [&](float x, float y) {
        CHECK_EQ(f.box("main/d").rect.x, doctest::Approx(x));
        CHECK_EQ(f.box("main/d").rect.y, doctest::Approx(y));
    };
    step(20, 10, false);
    check(0, 0);
    step(20, 10, true);
    step(50, 30, true);
    check(30, 20);
    CHECK_FALSE(f.engine.captures_keyboard());
    step(290, 190, true);   // bounded: 300 - 100, 200 - 60
    check(200, 140);
    step(50, 30, true);   // the grabbed point is under the pointer again
    check(30, 20);
    step(50, 30, false);
    step(116, 34, false);
    check(30, 20);
    step(116, 34, true);
    CHECK_EQ(data["open"], true);
    step(116, 34, false);
    CHECK_EQ(data["open"], false);
    data["open"] = true;   // reopened where it was
    step(5, 5, false);
    check(30, 20);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: Scroll moved in the same frame as the wheel")
{
    Fixture f;
    REQUIRE_MESSAGE(f.engine.load_text(R"L(Scroll #main { Column { Spacer { height: 500px; } } })L", "wheel.layout"), f.errors());
    ImGuiHeadless gui(100, 100);
    gui.step(50, 50, false, [&] { f.engine.frame("main"); });
    CHECK_EQ(f.box("main/column0").rect.y, 0);
    ImGui::GetIO().AddMouseWheelEvent(0, -1);
    gui.step(50, 50, false, [&] { f.engine.frame("main"); });
    CHECK_EQ(f.box("main/column0").rect.y, -36);
    gui.step(50, 50, false, [&] { f.engine.frame("main"); });
    CHECK_EQ(f.box("main/column0").rect.y, -36);
}

// --------------------------------------------------------------------------
// Layout of 400 × 100 whose Splitter nodes are dragged.
// --------------------------------------------------------------------------
struct SplitterFixture : Fixture
{
    ImGuiHeadless gui{400, 100};
    nlohmann::json data = nlohmann::json::object();
    std::vector<double> changes;

    explicit SplitterFixture(const char* src) : Fixture({.control = {}, .border = Color::rgb(0x111111)})
    {
        engine.on("resize", [this](double v) { changes.push_back(v); });
        REQUIRE_MESSAGE(engine.load_text(src, "splitter.layout"), errors());
        step(0, 0, false);
    }
    void step(float x, float y, bool down)
    {
        gui.step(x, y, down, [&] { engine.frame("main", data, options); });
        cursor = ImGui::GetMouseCursor();
    }
    void drag(float x0, float x1)
    {
        step(x0, 50, false);
        step(x0, 50, true);
        step(x1, 50, true);
        step(x1, 50, false);
    }
    float width(const char* path) const { return box(path).rect.w; }

    FrameOptions options;
    ImGuiMouseCursor cursor = ImGuiMouseCursor_Arrow;
};

// --------------------------------------------------------------------------
TEST_CASE("Splitter: dragged, bounds, size in the same frame, mouse cursor, change")
{
    SplitterFixture f(R"L(
Row #main {
    Spacer #a { width: 100px; min-width: 50px; }
    Splitter #s { on change: resize($value); }
    Spacer #b { flex: 1 1 0; min-width: 60px; }
}
)L");
    CHECK_EQ(f.width("main/a"), 100);
    CHECK_EQ(f.width("main/s"), 8);
    CHECK_EQ(f.width("main/b"), 292);
    CHECK_EQ(f.box("main/s").rect.h, 100);
    CHECK_EQ(f.cursor, ImGuiMouseCursor_Arrow);

    f.step(104, 50, false);
    CHECK_EQ(f.cursor, ImGuiMouseCursor_ResizeEW);
    f.step(104, 50, true);
    CHECK_EQ(f.width("main/a"), 100);
    f.step(154, 50, true);
    CHECK_EQ(f.width("main/a"), 150);   // same frame
    CHECK_EQ(f.width("main/b"), 242);
    f.step(154, 50, true);   // still: no new event
    CHECK_EQ(f.changes, std::vector<double>{150});
    f.step(-200, 50, true);
    CHECK_EQ(f.width("main/a"), 50);
    f.step(390, 500, true);
    CHECK_EQ(f.width("main/a"), 332);   // min-width of the neighbor
    CHECK_EQ(f.width("main/b"), 60);
    f.step(390, 50, false);
    CHECK_EQ(f.width("main/a"), 332);
    CHECK_EQ(f.changes, (std::vector<double>{150, 50, 332}));
    f.step(10, 50, false);
    CHECK_EQ(f.cursor, ImGuiMouseCursor_Arrow);

    // Smaller window: the node gives way, then gets its size back.
    ImGui::GetIO().DisplaySize = {200, 100};
    f.step(10, 50, false);
    CHECK_EQ(f.width("main/a"), 132);
    CHECK_EQ(f.width("main/b"), 60);
    ImGui::GetIO().DisplaySize = {400, 100};
    f.step(10, 50, false);
    CHECK_EQ(f.width("main/a"), 332);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("Splitter: resizes the next node when only the previous one grows, Column, several splitters")
{
    SUBCASE("next node")
    {
        SplitterFixture right(R"L(
Row #main {
    Spacer #a { flex: 1 1 0; }
    Splitter { }
    Spacer #b { width: 100px; }
}
)L");
        right.drag(296, 256);
        CHECK_EQ(right.width("main/b"), 140);
        CHECK_EQ(right.width("main/a"), 252);
    }
    SUBCASE("several splitters")
    {
        SplitterFixture both(R"L(
Row #main {
    Spacer #a { width: 100px; }
    Splitter { }
    Spacer #b { width: 100px; }
    Splitter { }
    Spacer #c { flex: 1 1 0; min-width: 50px; }
}
)L");
        both.drag(104, 124);
        both.drag(232, 242);
        CHECK_EQ(both.width("main/a"), 120);
        CHECK_EQ(both.width("main/b"), 110);
        both.drag(124, 900);
        CHECK_EQ(both.width("main/a"), 224);   // the space of c, not that of b
        CHECK_EQ(both.width("main/b"), 110);
        CHECK_EQ(both.width("main/c"), 50);
    }
    SUBCASE("both grow")
    {
        SplitterFixture grow(R"L(
Row #main { Spacer #a { grow: 1; } Splitter { } Spacer #b { grow: 1; } }
)L");
        CHECK_EQ(grow.width("main/a"), 196);
        grow.drag(200, 250);
        CHECK_EQ(grow.width("main/a"), 246);
        CHECK_EQ(grow.width("main/b"), 146);
    }
    SUBCASE("Column")
    {
        SplitterFixture column(R"L(
Column #main { Spacer #a { height: 30px; } Splitter { thickness: 4px; } Spacer #b { grow: 1; } }
)L");
        column.step(10, 32, false);
        CHECK_EQ(column.cursor, ImGuiMouseCursor_ResizeNS);
        column.step(10, 32, true);
        column.step(10, 52, true);
        CHECK_EQ(column.box("main/a").rect.h, 50);
        CHECK_EQ(column.box("main/b").rect.h, 46);
    }
}

// --------------------------------------------------------------------------
TEST_CASE("Splitter: written size changed by the host, scale")
{
    SplitterFixture f(R"L(
Row #main { Spacer #a { width: ($w * 1px); } Splitter { on change: resize($value); } Spacer #b { grow: 1; } }
)L");
    f.data = {{"w", 100}};
    f.step(0, 0, false);
    f.drag(104, 154);
    CHECK_EQ(f.width("main/a"), 150);
    f.data["w"] = 80;   // the host sets the size
    f.step(0, 0, false);
    CHECK_EQ(f.width("main/a"), 80);
    f.data["w"] = 100;   // the former chosen size is forgotten
    f.step(0, 0, false);
    CHECK_EQ(f.width("main/a"), 100);

    // Host that follows the event.
    f.engine.on("resize", [&](double v) { f.data["w"] = v; });
    REQUIRE(f.engine.load_text(R"L(
Row #main { Spacer #a { width: ($w * 1px); } Splitter { on change: resize($value); } Spacer #b { grow: 1; } }
)L",
                               "splitter.layout"));
    f.drag(104, 134);
    CHECK_EQ(f.data["w"], 130);
    CHECK_EQ(f.width("main/a"), 130);

    // At another scale, the chosen size follows (in px).
    f.drag(134, 144);
    f.options.draw.scale = 2;
    f.step(0, 0, false);
    CHECK_EQ(f.width("main/a"), 280);
}

// --------------------------------------------------------------------------
TEST_CASE("Splitter: warning without two neighbours in a Row or Column, static output")
{
    Fixture f({.control = {}, .border = Color::rgb(0x111111)});
    REQUIRE(f.engine.load_text("Row #main { Splitter { } Spacer { grow: 1; } }", "first.layout"));
    RecordingPainter p;
    f.engine.draw("", {0, 0, 100, 20}, {}, p);
    CHECK_NE(f.errors().find("first.layout:1:13: warning: Splitter: expected between two children"), std::string::npos);
    REQUIRE(f.engine.load_text("Stack #main { Splitter { } }", "stack.layout"));
    f.engine.draw("", {0, 0, 100, 20}, {}, p);
    CHECK_NE(f.errors().find("Splitter: expected between"), std::string::npos);
    REQUIRE(f.engine.load_text("Row #main { Spacer { width: 10px; } Splitter { color: #f2a541; } Spacer { grow: 1; } }", "ok.layout"));
    f.engine.draw("", {0, 0, 100, 20}, {}, p);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: TextEdit shortcuts and clipboard")
{
    Fixture f;
    std::string text = "ab\ncd";
    f.engine.on("edit", [&](const std::string& s) { text = s; });
    REQUIRE_MESSAGE(
        f.engine.load_text(R"L(Column #main { TextEdit { grow: 1; multiline: true; value: $notes; on change: edit($value); } })L",
                           "clipboard.layout"),
        f.errors());

    // Clipboard of the test, not that of the system.
    static std::string clipboard;
    clipboard.clear();
    ImGuiHeadless gui(200, 100);
    ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* s) { clipboard = s; };
    ImGui::GetPlatformIO().Platform_GetClipboardTextFn = [](ImGuiContext*) { return clipboard.c_str(); };

    const auto frame = [&](bool down, const char* typed = nullptr) {
        gui.step(190, 90, down, [&] { f.engine.frame("main", {{"notes", text}}); }, typed);
    };
    const auto chord = [&](ImGuiKey mod, ImGuiKey key, const char* typed = nullptr) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent(mod, true);
        io.AddKeyEvent(key, true);
        frame(false, typed);
        io.AddKeyEvent(key, false);
        io.AddKeyEvent(mod, false);
        frame(false);
    };
    frame(false);
    frame(true);   // below the last line: caret at the end of the text
    frame(false);

    frame(false, "e");
    CHECK_EQ(text, "ab\ncde");
    chord(ImGuiMod_Ctrl, ImGuiKey_A, "a");   // the character of a shortcut is not typed
    CHECK_EQ(text, "ab\ncde");
    chord(ImGuiMod_Ctrl, ImGuiKey_C);
    CHECK_EQ(clipboard, "ab\ncde");
    chord(ImGuiMod_Ctrl, ImGuiKey_X);
    CHECK(text.empty());
    clipboard = "1\r\n2";
    chord(ImGuiMod_Ctrl, ImGuiKey_V);
    CHECK_EQ(text, "1\n2");
    chord(ImGuiMod_Shift, ImGuiKey_UpArrow);
    chord(ImGuiMod_Shift, ImGuiKey_Delete);   // cut
    CHECK_EQ(clipboard, "\n2");
    CHECK_EQ(text, "1");
    chord(ImGuiMod_Shift, ImGuiKey_Insert);
    CHECK_EQ(text, "1\n2");
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("ImGui frame: layout in the remaining space of the current ImGui window")
{
    Fixture f;
    std::vector<std::string> calls;
    f.engine.on("select", [&](int i) { calls.push_back("select " + std::to_string(i)); });
    REQUIRE_MESSAGE(f.engine.load_text(R"L(Column #main { Button { height: 20px; text: "a"; on click: select(7); } })L", "window.layout"),
                    f.errors());

    ImGuiHeadless gui(400, 300);
    const auto frame = [&](float x, float y, bool down) {
        gui.step(x, y, down, [&] {
            ImGui::SetNextWindowPos({100, 100});
            ImGui::SetNextWindowSize({200, 100});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
            ImGui::Begin("panel", nullptr, ImGuiWindowFlags_NoDecoration);
            ImGui::PopStyleVar();
            f.engine.frame("main", {}, {.in_window = true});
            ImGui::End();
        });
    };

    // The button is at the top of the window (100, 100): a click at the origin of the display does not hit
    // it.
    frame(10, 10, true);
    frame(10, 10, false);
    CHECK(calls.empty());
    frame(110, 110, true);
    frame(110, 110, false);
    CHECK_EQ(calls, std::vector<std::string>{"select 7"});
    CHECK_EQ(f.box("main").rect.x, 100);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("fallbacks: without any style, every builtin type draws and runs a frame")
{
    Fixture f;
    ImGuiHeadless gui(200, 100);
    nlohmann::json data = {{"items", {"a", "b"}}, {"item", 0}, {"level", 4}, {"text", "t"}, {"on", true}};
    for (const std::string body :
         {"Row { }", "Column { }", "Grid { }", "Stack { }", "Label { text: \"x\"; }", "Icon { icon: play; }", "Scroll { Column { } }",
          "Separator { }", "Splitter { }", "Spacer { }", "Button { text: \"x\"; }", "Button { icon: play; }",
          "Button { text: \"x\"; icon: play; }", "Combo { items: $items; value: $item; }", "TextEdit { value: $text; }",
          "Slider { value: $level; }", "Toggle { text: \"x\"; value: $on; }", "Dialog { title: \"d\"; Label { text: \"x\"; } }",
          "Overlay { Label { text: \"x\"; } }"}) {
        CAPTURE(body);
        REQUIRE_MESSAGE(f.engine.load_text("Column #main { " + body + " }", data, "empty.layout"), f.errors());
        RecordingPainter p;
        CHECK_NOTHROW(f.engine.draw("main", {0, 0, 200, 100}, data, p));
        CHECK_NOTHROW(gui.step(10, 10, false, [&] { f.engine.frame("main", data); }));
        CHECK_NOTHROW(gui.step(10, 10, false, [&] { f.engine.frame("main", data); }));
    }
}

// --------------------------------------------------------------------------
// Type of the host: a 30 × 10 px switch, amber when `lit`, `change` with the other value on a click.
// --------------------------------------------------------------------------
class TickType final : public WidgetType
{
  public:
    TickType() : WidgetType("Tick", properties(), {"click", "change"}) {}

    [[nodiscard]] Vec2 measure(const Widget& w, const MeasureContext&) const override { return {30 * w.box.k, 10 * w.box.k}; }
    void draw(const Widget& w, DrawContext& context) const override
    {
        if (get(w, "lit").truthy()) {
            context.painter().rect(w.rect, {context.color(w, Value::Color(Color::rgb(0xF2A541)))}, {}, {});
        }
    }
    [[nodiscard]] bool takes_clicks() const override { return true; }
    void press(const Widget& w, PointerContext& context) const override { context.capture(w, false); }
    void release(const Widget& w, const bool over, PointerContext& context) const override
    {
        if (over) {
            context.emit(w, "change", !get(w, "lit").truthy());
        }
    }

  private:
    static std::vector<PropertyDef> properties()
    {
        std::vector<PropertyDef> out = common_properties();
        out.push_back({"lit", PropKind::Bool, {}, Fallback::Own(Value::Bool(false))});
        return out;
    }
};

// --------------------------------------------------------------------------
TEST_CASE("host type: checked, measured, drawn and clicked like a builtin type")
{
    Fixture f;
    CHECK_FALSE(f.engine.load_text("Column #main { Tick { } }", "before.layout"));   // not added yet
    CHECK_NE(f.errors().find("unknown type: Tick"), std::string::npos);

    f.engine.add_type(std::make_unique<TickType>());
    CHECK_THROWS_AS(f.engine.add_type(std::make_unique<TickType>()), std::invalid_argument);
    CHECK_FALSE(f.engine.load_text("Column #main { Tick { size: 3px; } }", "unknown.layout"));
    CHECK_NE(f.errors().find("unknown property for Tick: size"), std::string::npos);
    CHECK_FALSE(f.engine.load_text("Column #main { Tick { on release: play(); } }", "event.layout"));
    CHECK_NE(f.errors().find("unknown event for Tick: release"), std::string::npos);

    bool state = true;
    f.engine.on("toggle", [&](const bool lit) { state = lit; });
    const char* src = R"L(
style Tick { margin-left: 4px; }
Column #main {
    align: start;
    Tick #tick { lit: $lit; on change: toggle($value); }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "tick.layout"), f.errors());

    RecordingPainter p;
    f.engine.draw("main", {0, 0, 200, 100}, {{"lit", true}}, p);
    const Rect r = f.box("main/tick").rect;
    CHECK_EQ(r.x, doctest::Approx(4));   // type style applied
    CHECK_EQ(r.w, doctest::Approx(30));
    CHECK_EQ(r.h, doctest::Approx(10));
    CHECK_EQ(std::ranges::count_if(p.fills, [](const Fill& fill) { return fill.color == Color::rgb(0xF2A541); }), 1);

    ImGuiHeadless gui(200, 100);
    const nlohmann::json data = {{"lit", true}};
    const auto frame = [&](float x, float y, bool down) { gui.step(x, y, down, [&] { f.engine.frame("main", data); }); };
    frame(10, 5, false);
    frame(10, 5, true);
    frame(10, 5, false);
    CHECK_FALSE(state);
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("Tabs: bar of the visible tabs, page of the chosen one, size of the largest page")
{
    Fixture f;
    const char* src = R"L(
Column #main {
    align: start;
    Tabs #tabs {
        value: $tab;
        gap: 4px;
        Tab #a { title: "A"; padding: 0 10px; min-width: 50px; Spacer #pa { width: 30px; height: 30px; } }
        Tab #b { title: "B"; padding: 0 10px; min-width: 50px; Label #pb { text: "page b"; } }
        Tab #c { title: "C"; visible: false; Spacer #pc { width: 500px; height: 500px; } }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "tabs.layout"), f.errors());
    const auto has_box = [&](const std::string& path) {
        return std::any_of(f.engine.boxes().begin(), f.engine.boxes().end(), [&](const auto& b) { return b.path == path; });
    };
    const auto check = [&](const std::string& path, const Rect& r) {
        CAPTURE(path);
        const Rect& b = f.box(path).rect;
        CHECK_EQ(b.x, doctest::Approx(r.x));
        CHECK_EQ(b.y, doctest::Approx(r.y));
        CHECK_EQ(b.w, doctest::Approx(r.w));
        CHECK_EQ(b.h, doctest::Approx(r.h));
    };

    // Without value: the first tab; the bar 12px high, the hidden tab without place nor size.
    RecordingPainter first;
    f.engine.draw("main", {0, 0, 400, 300}, {{"tab", nullptr}}, first);
    CHECK_EQ(f.errors(), "");
    CHECK_EQ(first.texts, (std::vector<std::string>{"A", "B"}));
    check("main/tabs/a", {0, 0, 50, 12});
    check("main/tabs/b", {54, 0, 50, 12});
    check("main/tabs/a/pa", {0, 12, 104, 30});
    CHECK_FALSE(has_box("main/tabs/b/pb"));
    CHECK_FALSE(has_box("main/tabs/c"));
    check("main/tabs", {0, 0, 104, 42});

    // value: 1, the second page; the same size. Out of the bounds: the last tab, hidden, gives the first one.
    RecordingPainter second;
    f.engine.draw("main", {0, 0, 400, 300}, {{"tab", 1}}, second);
    CHECK_EQ(second.texts, (std::vector<std::string>{"A", "B", "page b"}));
    CHECK_FALSE(has_box("main/tabs/a/pa"));
    check("main/tabs/b/pb", {0, 12, 104, 30});
    check("main/tabs", {0, 0, 104, 42});

    RecordingPainter out_of_bounds;
    f.engine.draw("main", {0, 0, 400, 300}, {{"tab", 9}}, out_of_bounds);
    CHECK(has_box("main/tabs/a/pa"));
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("Tabs: a click chooses a tab, kept by the engine without value, by the host with it")
{
    Fixture f;
    std::vector<std::string> calls;
    f.engine.on("free", [&](int i) { calls.push_back("free " + std::to_string(i)); });
    f.engine.on("held", [&](int i) { calls.push_back("held " + std::to_string(i)); });
    const char* src = R"L(
style tab { padding: 0; min-width: 50px; }

Column #main {
    align: start;
    Tabs #free {
        height: 40px;
        on change: free($value);
        Tab #a { title: "A"; use tab; Label #pa { text: "a"; } }
        Tab #b { title: "B"; use tab; Label #pb { text: "b"; } }
        Tab #c { title: "C"; use tab; enabled: false; Label #pc { text: "c"; } }
    }
    Tabs #held {
        height: 40px;
        value: $tab;
        on change: held($value);
        Tab #a { title: "A"; use tab; Label #pa { text: "a"; } }
        Tab #b { title: "B"; use tab; Label #pb { text: "b"; } }
    }
}
)L";
    REQUIRE_MESSAGE(f.engine.load_text(src, "tabs.layout"), f.errors());
    const auto has_box = [&](const std::string& path) {
        return std::any_of(f.engine.boxes().begin(), f.engine.boxes().end(), [&](const auto& b) { return b.path == path; });
    };
    nlohmann::json data = {{"tab", 0}};
    ImGuiHeadless gui(200, 100);
    const auto frame = [&](float x, float y, bool down) { gui.step(x, y, down, [&] { f.engine.frame("main", data); }); };
    const auto click = [&](float x, float y) {
        frame(x, y, false);
        frame(x, y, true);
        frame(x, y, false);
    };

    // Without value: the engine shows the tab at once, `change` tells the host.
    click(75, 6);
    CHECK_EQ(calls, std::vector<std::string>{"free 1"});
    CHECK(has_box("main/free/b/pb"));
    CHECK_FALSE(has_box("main/free/a/pa"));

    // The tab shown, a disabled tab, or a click in the page: nothing.
    calls.clear();
    click(75, 6);
    click(125, 6);
    click(75, 25);
    CHECK(calls.empty());
    CHECK(has_box("main/free/b/pb"));

    // With value: `change` only, the page follows the data.
    click(75, 46);
    CHECK_EQ(calls, std::vector<std::string>{"held 1"});
    CHECK(has_box("main/held/a/pa"));
    data["tab"] = 1;
    frame(75, 46, false);
    CHECK(has_box("main/held/b/pb"));
    CHECK_EQ(f.errors(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("Tree: rows one under the other, sub-items indented under an open item, children of the row after the text")
{
    Fixture fixture;
    const char* source = R"L(
style row { padding: 0; }

Column #main {
    align: start;
    Tree #tree {
        TreeItem #a {
            text: "A";
            use row;
            open: $open;
            TreeItem #a1 { text: "A1"; use row; Spacer #spacer { width: 20px; height: 8px; } }
        }
        TreeItem #b { text: "B"; use row; }
    }
}
)L";
    REQUIRE_MESSAGE(fixture.engine.load_text(source, "tree.layout"), fixture.errors());
    const auto has_box = [&](const std::string& path) {
        return std::ranges::any_of(fixture.engine.boxes(), [&](const auto& box) { return box.path == path; });
    };

    // Closed: two rows of the font size, as wide as the Tree; no sub-item.
    RecordingPainter closed;
    fixture.engine.draw("main", {0, 0, 400, 300}, {{"open", false}}, closed);
    CHECK_MESSAGE(fixture.errors().empty(), fixture.errors());
    CHECK_EQ(closed.texts, (std::vector<std::string>{"A", "B"}));
    const Rect tree = fixture.box("main/tree").rect;
    CHECK_EQ(fixture.box("main/tree/a").rect.y, 0);
    CHECK_EQ(fixture.box("main/tree/a").rect.h, 12);
    CHECK_EQ(fixture.box("main/tree/a").rect.w, doctest::Approx(tree.w));
    CHECK_EQ(fixture.box("main/tree/b").rect.y, 12);
    CHECK_EQ(tree.h, 24);
    CHECK_FALSE(has_box("main/tree/a/a1"));

    // Open: the sub-item under its item, indented by an arrow and a gap; its spacer after its text, centered.
    RecordingPainter open;
    fixture.engine.draw("main", {0, 0, 400, 300}, {{"open", true}}, open);
    CHECK_EQ(open.texts, (std::vector<std::string>{"A", "A1", "B"}));
    const Rect sub_item = fixture.box("main/tree/a/a1").rect;
    CHECK_EQ(sub_item.x, 0);
    CHECK_EQ(sub_item.y, 12);
    CHECK_EQ(fixture.box("main/tree/b").rect.y, 24);
    const Rect spacer = fixture.box("main/tree/a/a1/spacer").rect;
    CHECK_GT(spacer.x, 16 + 12 + 4 + 4);
    CHECK_EQ(spacer.y, 14);
    CHECK_EQ(fixture.box("main/tree").rect.w, doctest::Approx(spacer.right()));
    CHECK(fixture.errors().empty());
}

// --------------------------------------------------------------------------
TEST_CASE("Tree: the arrow opens and closes, kept by the engine without open, by the host with it; double click")
{
    Fixture fixture;
    std::vector<std::string> calls;
    fixture.engine.on("free", [&](bool open) { calls.push_back(open ? "free open" : "free closed"); });
    fixture.engine.on("held", [&](bool open) { calls.push_back(open ? "held open" : "held closed"); });
    fixture.engine.on("chosen", [&] { calls.push_back("chosen"); });
    const char* source = R"L(
style row { padding: 0; }

Column #main {
    align: start;
    Tree #free {
        TreeItem #a { text: "A"; use row; on change: free($value); on click: chosen(); TreeItem #a1 { text: "A1"; use row; } }
    }
    Tree #held {
        TreeItem #a { text: "A"; use row; open: $open; on change: held($value); TreeItem #a1 { text: "A1"; use row; } }
    }
}
)L";
    REQUIRE_MESSAGE(fixture.engine.load_text(source, "tree.layout"), fixture.errors());
    const auto has_box = [&](const std::string& path) {
        return std::ranges::any_of(fixture.engine.boxes(), [&](const auto& box) { return box.path == path; });
    };
    nlohmann::json data = {{"open", false}};
    ImGuiHeadless gui(200, 100);
    const auto frame = [&](float x, float y, bool down) { gui.step(x, y, down, [&] { fixture.engine.frame("main", data); }); };
    const auto click = [&](float x, float y) {
        frame(x, y, false);
        frame(x, y, true);
        frame(x, y, false);
    };
    const auto wait = [&] {
        for (int index = 0; index < 60; ++index) {
            frame(199, 99, false);
        }
    };

    // Without open: the arrow opens the item at once, `change` tells the host; the click goes to the item too.
    click(6, 6);
    CHECK_EQ(calls, (std::vector<std::string>{"free open", "chosen"}));
    CHECK(has_box("main/free/a/a1"));
    CHECK_EQ(fixture.box("main/held/a").rect.y, 24);

    // The text: a click only; a double click closes it.
    wait();
    calls.clear();
    click(20, 6);
    CHECK_EQ(calls, std::vector<std::string>{"chosen"});
    click(20, 6);
    CHECK(std::ranges::find(calls, "free closed") != calls.end());
    CHECK_FALSE(has_box("main/free/a/a1"));

    // With open: `change` only, the sub-items follow the data.
    wait();
    calls.clear();
    click(6, 18);
    CHECK_EQ(calls, std::vector<std::string>{"held open"});
    CHECK_FALSE(has_box("main/held/a/a1"));
    data["open"] = true;
    frame(199, 99, false);
    CHECK(has_box("main/held/a/a1"));
    CHECK(fixture.errors().empty());
}

// --------------------------------------------------------------------------
TEST_CASE("Tree: recursive component stopped by the data, warning past the nesting limit")
{
    Fixture fixture;
    const char* source = R"L(
component Folder($folder) {
    TreeItem {
        text: $folder.name;
        open: true;
        for $child in $folder.children {
            Folder { folder: $child; }
        }
    }
}

Column #main {
    Tree #tree {
        Folder { folder: $root; }
    }
}
)L";
    REQUIRE_MESSAGE(fixture.engine.load_text(source, "tree.layout"), fixture.errors());
    const nlohmann::json data = {
        {"root",
         {
             {"name", "root"},
             {"children",
              {
                  {{"name", "a"}, {"children", {{{"name", "a1"}, {"children", nlohmann::json::array()}}}}},
                  {{"name", "b"}, {"children", nlohmann::json::array()}},
              }},
         }},
    };
    RecordingPainter painter;
    fixture.engine.draw("main", {0, 0, 400, 300}, data, painter);
    CHECK_EQ(painter.texts, (std::vector<std::string>{"root", "a", "a1", "b"}));
    CHECK_MESSAGE(fixture.errors().empty(), fixture.errors());

    // Without data to stop it: the instances past the limit are not drawn, with a warning.
    const char* endless = R"L(
component Loop() {
    TreeItem { Loop { } }
}

Column #main {
    Tree { Loop { } }
}
)L";
    REQUIRE_MESSAGE(fixture.engine.load_text(endless, "endless.layout"), fixture.errors());
    RecordingPainter endless_painter;
    fixture.engine.draw("main", {0, 0, 400, 300}, {}, endless_painter);
    CHECK_NE(fixture.errors().find("component instances nested"), std::string::npos);
}
