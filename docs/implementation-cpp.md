# SimpleLayout — C++ implementation

Implementation choices of the engine described by [language.md](language.md): C++20, Conan 2,
CMake, Windows and Linux. The references "L § n" point to the sections of the language
specification.

Status: prototype, with a static output (SVG) and an interactive output (ImGui).

## 1. Libraries and dependencies

| Target | Content |
|---|---|
| `simple-layout-engine` | parsing, flex, ImGui and SVG outputs (§ 5.4), windows (§ 5.5) |
| `sle-viewer` | executable: `.layout` → SVG (§ 8.1) |
| `sle-player` | executable: interactive `.layout` (§ 8.2) |
| `sle-editor` | executable: editor of `.layout` files and of their data (§ 8.3) |

Dear ImGui is a dependency of the core, even for a host that only draws SVG.

CMake target: `sle::sle`, the only target exported by the Conan package.

SimpleLayoutEngine repository (Conan package `simple-layout-engine`, compatible with the editable
mode):

- `sources/libraries/simple-layout-engine/`: the engine;
- `sources/binaries/sle-viewer/` (Conan option `with_viewer`), `sle-player/` (`with_player`) and
  `sle-editor/` (`with_editor`); the last two require `with_sdl3` or `with_glfw`;
- `sources/binaries/sle-examples/`: host examples, one executable per source, `--sdl` or `--glfw`,
  except the two `sle-example-host-loop-*`, each one written for its backend; not installed;
- `sources/binaries/sle-lib-demo/`: demo host shared by the three tools, not installed;
- `sources/binaries/sle-bench/`: time per frame, not installed;
- `tutorial/`: small applications, not installed;
- `examples/`: `.layout` files.

Conan dependencies:

| Package | CMake target | Use |
|---|---|---|
| `cpp-peglib/1.9.1` | `peglib` | parsing (§ 3) |
| `nlohmann_json/3.12.0` | `nlohmann_json::nlohmann_json` | data document |
| `stb/cci.20261021` | `stb::stb` | fonts (`stb_truetype`, § 5.3), images (§ 5.4) |
| `imgui/1.93.0` | `imgui::imgui` | core (visible headers: same version in the client) |
| `freetype/2.15.0` | `Freetype::Freetype` | glyphs of the ImGui output (§ 5.4) |
| `fmt/12.2.0` | `fmt::fmt` | diagnostic messages |
| `sdl/3.4.16` | `SDL3::SDL3` | SDL3 backend of `Engine::run()` (`with_sdl3`) |
| `glfw/3.4`, `opengl/system` | `glfw`, `opengl::opengl` | GLFW backend (`with_glfw`) |
| `cli11/2.7.2` | `CLI11::CLI11` | command line of the tools (private) |
| `doctest/2.5.3` | `doctest::doctest` | tests (§ 7) |

`stb_truetype` is compiled in `font_metrics.cpp` with `STBTT_STATIC`: no conflict with the private
copy of ImGui.

## 2. Memory rules

No raw pointer in the implementation.

- **Ownership**: `std::unique_ptr` by default, created by `std::make_unique`; never `new` or
  `delete`. `std::shared_ptr` only for a really shared ownership (font file or image read
  once, used by the engine and by several outputs).
- **Access without ownership**: references (`T&`, `const T&`), `std::span`;
  `std::reference_wrapper<T>` in a container; `std::optional<std::reference_wrapper<T>>` for an
  optional access.
- **Strings**: `std::string` for what is stored, `const std::string&` for parameters. Constants:
  `static inline std::string` when short (15 characters at most with MSVC, and `std::array`
  rather than a C array in a class), `const char*` or a function-local `static const std::string`
  otherwise. `std::string_view` only to cut a text without copying it: lines of a `TextEdit`,
  `Painter::text`, `FontMetrics::width` and `truncate`, tokens of the parser.
- **Tree**: nodes are values (`std::vector<Node> children`), without a pointer to the parent. The
  context (inherited styles, variables, path) is passed from top to bottom during the traversal.
  `NodeRef` are resolved on loading by **copying** the definition to their place (a single possible
  use, L § 5.8); components are instantiated when drawing.
- **Polymorphism**: classes with virtual functions and a virtual destructor. A `Painter` is passed
  by reference to the engine; a `WidgetType` or a `BackendWindow` is owned by `std::unique_ptr`.
- **Pimpl**: `Engine` hides its state in `std::unique_ptr<Impl>`.
- **ImGui boundary**: ImGui returns raw pointers (`ImDrawList*`, `ImFont*`) that it keeps owning.
  They are checked then converted to references as soon as they are received, and never kept as
  pointers, except the `ImGuiContext*`, compared with the current context. The `const char*` passed
  to ImGui functions only live for the duration of the call.

## 3. Parsing (cpp-peglib)

The grammar of L § 4 is transcribed to the PEG format of cpp-peglib. Grammar checked with cpp-peglib
1.9.1 (`src/parser.cpp`), in tree mode (`enable_ast()`, without optimization):

```peg
Document    <- Statement* !.
InterpRoot  <- Inner !.
Statement   <- Import / Declaration / Style / Component / Node

Import      <- 'import' String ';'
Declaration <- Variable '=' ValueList ';'
Style       <- 'style' (Name / TypeName) StyleBlock
StyleBlock  <- '{' StyleItem* '}'
StyleItem   <- Use / Property / StateBlock
StateBlock  <- ':' Name '{' StateItem* '}'
StateItem   <- Use / Property
Component   <- 'component' TypeName '(' Params? ')' Block
Params      <- Param (',' Param)*
Param       <- Variable / EventParam
EventParam  <- 'event' Name

Node        <- TypeName NodeId? Block
NodeRef     <- TypeName NodeId ';'
NodeId      <- < '#' [a-zA-Z0-9_-]+ >
Block       <- '{' Member* '}'
Member      <- Use / Property / StateBlock / Handler / Declaration / If / For / NodeRef / Node
Use         <- 'use' ValueList ';'
Property    <- Name ':' Layer (',' Layer)* ';'
Layer       <- ValueList ('/' ValueList)?
ValueList   <- Expr+
Handler     <- 'on' Name ':' (Trigger / Call) ';'
Trigger     <- 'trigger' Name Args
Call        <- Name Args
Args        <- '(' (Expr (',' Expr)*)? ')'
If          <- 'if' Expr Block Else?
Else        <- 'else' (If / Block)
For         <- 'for' Variable (',' Variable)? 'in' Expr Block

Expr        <- Or (CoalesceOp Or)*
Or          <- And (OrOp And)*
And         <- Compare (AndOp Compare)*
Compare     <- Unary (CmpOp Unary)?
Unary       <- NotOp Unary / Primary
Primary     <- Number / String / Color / Boolean / Null / Ref / ImageFile / Symbol / '(' Inner ')'
ImageFile   <- 'image' '(' String ')'

Inner       <- InCoalesce ('?' Inner ':' Inner)?
InCoalesce  <- InOr (CoalesceOp InOr)*
InOr        <- InAnd (OrOp InAnd)*
InAnd       <- InCompare (AndOp InCompare)*
InCompare   <- Sum (CmpOp Sum)?
Sum         <- Product (AddOp Product)*
Product     <- InUnary (MulOp InUnary)*
InUnary     <- UnOp InUnary / Primary

CoalesceOp  <- < '??' >
OrOp        <- < '||' >
AndOp       <- < '&&' >
NotOp       <- < '!' >
UnOp        <- < '!' / '-' >
AddOp       <- < '+' / '-' >
MulOp       <- < '*' / '/' >
CmpOp       <- < '==' / '!=' / '<=' / '>=' / '<' / '>' >

Ref         <- Variable Access*
Access      <- '.' Field / '[' Expr ']'
Symbol      <- !('image' '(') Name

Variable    <- < '$' [a-z_] [a-zA-Z0-9_]* >
Field       <- < [a-zA-Z_] [a-zA-Z0-9_-]* >
TypeName    <- < [A-Z] [a-zA-Z0-9_]* >
Name        <- !Keyword < [a-z_] [a-zA-Z0-9_-]* >
Keyword     <- ('import' / 'style' / 'use' / 'component' / 'if' / 'else' / 'for' / 'in' / 'on'
             / 'event' / 'trigger' / 'true' / 'false' / 'null' / 'rgb' / 'lighten' / 'darken'
             / 'mix' / 'contrast')
              ![a-zA-Z0-9_-]
Boolean     <- < 'true' / 'false' >
Null        <- < 'null' >
Number      <- < '-'? [0-9]+ ('.' [0-9]+)? ('%' / 'dpx' / 'px' / 'em')? >
Color       <- HexColor / RgbColor / LightenColor / DarkenColor / MixColor
            / ContrastColor
HexColor    <- < '#' [0-9a-zA-Z]+ >
RgbColor    <- 'rgb' '(' Inner ',' Inner ',' Inner (',' Inner)? ')'
LightenColor <- 'lighten' '(' Inner ',' Inner ')'
DarkenColor <- 'darken' '(' Inner ',' Inner ')'
MixColor    <- 'mix' '(' Inner ',' Inner ',' Inner ')'
ContrastColor <- 'contrast' '(' Inner ')'
String      <- < '"' ('\\' . / !'"' !'\n' .)* '"' >

%whitespace <- ([ \t\r\n] / '//' (!'\n' .)*)*
%word       <- [a-zA-Z0-9_]+
```

Choices imposed by cpp-peglib:

- **`%word` without `-`**: with `[a-zA-Z0-9_-]+`, the literal `'-'` becomes a word, which cannot be
  followed by a word character; `-2`, `(-3)` and `($a - 3)` no longer parse.
- **Named operators** (`AddOp`, `CmpOp`…): cpp-peglib does not keep literals in the tree.
- **`Color` split** into `HexColor` / `RgbColor`: a rule that contains `< >` becomes a token,
  without children.
- **`InterpRoot`**: start rule of a second instance of the parser
  (`load_grammar(grammar, "InterpRoot")`), for the content of the `{…}` of strings (L § 3.3). The
  log then reports unreferenced rules: to be ignored.
- `NodeId` and `HexColor` accept more than L § 4.2; the exact form (identifier in `[a-z_]…`, color
  of 6 or 8 digits) is checked when the tree is converted.

Syntax errors come through the log (`set_logger`) with line and column; the parser is built once and
copied for each file (log specific to the parsing).

The cpp-peglib tree is converted to a syntax tree of values (`ast.hpp`), with the position of each
node for diagnostics.

## 4. Engine

### 4.1 Files of `simple-layout-engine`

Sources (`src/`). The public headers are in `include/sle/`, the internal ones in
`include/sle/internal/`; the role of each internal header is in
[architecture.md](architecture.md#4-role-of-each-internal-header).

| File | Content |
|---|---|
| `parser.cpp` | cpp-peglib → tree, syntax diagnostics |
| `resolve.cpp` | collection of definitions, `NodeRef`, checks on loading |
| `schema.cpp` | accepted properties and their kind, events |
| `check_data.cpp` | strict mode: names and fields that are read, looked up in the data |
| `value.cpp`, `stylesheet.cpp` | evaluated values; styles as they are written |
| `build.cpp` | tree of a frame: variables, `if`, `for`, components, styles |
| `render.cpp` | resolved boxes and inheritance, measurement, flex, drawing of the tree |
| `widget_type.cpp`, `types/` | types, fallbacks of their properties; builtin types |
| `interaction.cpp` | hit tests, state kept between the frames, queue of the events |
| `scroll.cpp`, `text_edit.cpp`, `context_menu.cpp` | scroll bars, editing of a text, open menus |
| `action.cpp` | conversion of the arguments, calls of the actions |
| `color.cpp`, `theme.cpp` | `Color`; colors, fonts and icons of an engine |
| `font_metrics.cpp` | text measurement (stb_truetype) |
| `font_loader.cpp` | glyphs of the ImGui output (FreeType) |
| `image.cpp` | `ImageFile`: PNG image, decoded by stb_image |
| `background.cpp`, `image_layout.cpp` | layers of the backgrounds, place of the images |
| `imgui_images.cpp` | textures of the images in an ImGui context |
| `painter_imgui.cpp`, `painter_svg.cpp` | outputs (§ 5.4) |
| `backend.cpp`, `backend_sdl3.cpp`, `backend_glfw.cpp` | windows (§ 5.5) |
| `debug_tools.cpp` | F1 shortcut of `Engine::debug_tools()` (§ 5.6) |
| `file_dialog.cpp`, `file_browser.cpp`, `file_places.cpp` | file dialog (§ 5.7) |
| `path_text.cpp` | paths in UTF-8 (§ 9) |
| `log_reporter.cpp` | `Diagnostic`; `LogReporter`, which writes them on the standard output |
| `engine.cpp` | `Engine`: registrations, imports, loading as a whole, `frame()` |

### 4.2 API

Main functions of `Engine`; `sle/engine.hpp` has the whole class, with its contracts.

```cpp
namespace sle {

// --------------------------------------------------------------------------
class Engine
{
  public:
    explicit Engine(const ThemeOptions& colors = {},
                    std::shared_ptr<LogReporter> log = std::make_shared<LogReporter>());
    void log_reporter(std::shared_ptr<LogReporter> log);

    // Registrations, before loading (L § 13.2).
    bool load_font_file(const std::filesystem::path& path, const FontFace& face);
    void default_font(std::string family, float size);
    void icon(std::string name, IconDef icon);
    bool load_image_file(const std::string& name, const std::filesystem::path& path);
    template <class F>
    void on(std::string name, F&& f);
    void add_type(std::unique_ptr<WidgetType> type);
    void add_source(const std::string& path, std::string text);
    void add_import_dir(const std::filesystem::path& dir);

    // Loading (L § 13.1). With `data`, strict mode: names and fields that are read, checked against
    // `data`, which is not kept.
    bool load_file(const std::filesystem::path& path);
    bool load_file(const std::filesystem::path& path, const nlohmann::json& data);

    // Screen: default root of the outputs below (L § 7.5).
    bool show(const std::string& id);

    // Static output, then interactive output, which calls the actions (L § 13.3).
    void draw(const std::string& id, const Rect& area, const nlohmann::json& data, Painter& painter,
              const DrawOptions& options = {});
    std::size_t frame(const std::string& id = {}, const nlohmann::json& data = {},
                      const FrameOptions& options = {});

    // Complete application, or window of the host (§ 5.5).
    void backend(Backend backend, WindowOptions window = {});
    int run(const nlohmann::json& data = {});
    int run_loop(const std::function<void(float scale)>& on_frame);
    bool set_window(SDL_Window& window, SDL_Renderer& renderer);
    bool set_window(GLFWwindow& window);
    std::size_t render(const nlohmann::json& data = {});
};

}   // namespace sle
```

- `on(name, lambda)` (and `register_action(name, ActionSpec)`): the parameter types (boolean,
  integer, floating point, string) are deduced from the function (`action.hpp`) and checked on
  loading; each argument is converted by the engine (`call_action`). The function has a single
  signature: a generic lambda (`auto` parameter) is rejected at compile time.
- `icon(name, IconDef)`: an icon is a list of shapes (path, filled or stroked).
- `Engine(ThemeOptions)` (`theme.hpp`): the six colors of the engine, given once to the
  constructor, by default those of ImGui; no other named color (L § 11.2).
- Fonts: `load_font_file()`, `load_font_data()` and `load_font()` register one face of a family. By
  default, the font `ui` embedded in ImGui, at 14 px, and the icon `chevron` of the `Combo`.
- `load_image_file(name, path)`, `load_image_data(name, png_bytes)`: PNG image that the layout uses
  by its name; false, with a diagnostic, if it cannot be read, the previous one being kept. The
  files written `image("logo.png")` in a layout are read with it, without the host.
- `DrawOptions`: `scale`, `font_scale` (L § 7.1), `round_font_size` and `border_takes_space` (false
  by default, L § 7.2; true: CSS model, kept for comparison). The frames of the controls come from
  their `border`. `preview` draws a node in a state that it does not have (`StatePreview`), for an
  editor.
- `boxes()`: rectangle and scale (output pixels of one `px`) of each node computed by the last draw
  (debugging, tests), with its handlers (`handlers`).
- `LogReporter` (`log_reporter.hpp`): receives each `Diagnostic` by its virtual function `report()`;
  the engine keeps none of them. The class itself writes on `std::cout`; the host derives from it to
  write elsewhere. It is given to the constructor, or replaced by `log_reporter()`, and also
  receives the diagnostics of the file dialog. Those of a loading are given together at its end, in
  the order of the source; the error of a call that fails (`show()`, `load_image_file()`…), on each
  call; those of a frame, which come back on every frame, once each until the next loading.

Interaction: `frame(id, data, FrameOptions)`, between `ImGui::NewFrame()` and
`ImGui::Render()`, draws an interactive output then calls the actions. `Input` (internal) is the raw
state of the input at the frame, read from ImGui (pointer, pointer over the area, buttons held down,
double click `MouseClickedCount`, pressed editing keys, Ctrl, typed text `InputQueueCharacters`
converted to UTF-8); the engine deduces press and release from the previous frame.
`FrameOptions::in_window`: false, the whole display in the background list, the pointer taken by the
ImGui windows above it; true, the remaining space of the current window, with an `InvisibleButton`
that takes the press. `FrameOptions::input` at false: an empty `Input`, and nothing asked back to
ImGui; the state of the interaction is kept. When the engine takes the keyboard, it
tells ImGui for the next frame
(`SetNextFrameWantCaptureKeyboard`, `PlatformImeData.WantTextInput` of `imgui_internal.h`, which
opens the text input of SDL3). The registered fonts are added to the atlas on the first frame (ImGui
backend with `RendererHasTextures`), removed when the `Engine` is destroyed if its context is still
the current one. The click and the `change` of a `Toggle` are emitted on release over the node that
received the press; a `Slider` emits `change` during the drag then `release`. Events are
queued then, at the end of `frame()`, passed to the functions registered by `on()`.

The release over a `Combo` opens its list, drawn by the engine above the tree (below the control,
above if there is not enough room); it takes the pointer, `change` gives the chosen index, a press
elsewhere or Escape closes it. The press on a `TextEdit` gives it the focus and places the caret,
always in the text; the drag or Shift selects, the double click selects a word. The engine handles
the editing (text, Backspace, Delete, arrows, Home, End, Ctrl for a word or the whole text),
Ctrl+A, the ImGui clipboard (Ctrl+C, Ctrl+X, Ctrl+V, and the variants with Insert and Delete),
emits `change` on each modification and `submit` on Enter (when `multiline`, Enter inserts a line
break, without `submit`, and Ctrl+Enter has no effect), reads `value` again at the frame after a
`submit`, once its action has run, and draws the text being edited, the
selection (`primary`, at 35 % opacity) and the caret, which blinks except with
`io.ConfigInputTextCursorBlink` set to false. The text scrolls when the caret moves. A `multiline`
one that overflows has bars (12 px, taken from the space of the text) and responds to the wheel
(Shift: horizontal), even without focus; its position is kept by path. With `in_window`, the wheel
is then taken from the ImGui window (`SetItemKeyOwner`). The static output has no bars.
`captures_keyboard()` tells the host that the keyboard is taken. The engine thus draws these two
controls itself, without a native widget (L § 14.4).

A `Scroll` has the same bars and the same wheel, which goes to the deepest node under the pointer
that overflows on the requested axis; once at the end, it does not go to the enclosing node. Hit
tests ignore the children outside the visible part. The caret of a `TextEdit` does not scroll the
`Scroll` that contain it.

A `Splitter` receives from the layout (`place_splitters`, `SplitInfo`) the neighbor to resize and
its bounds. `Interaction` keeps the chosen size, in px, by path of that neighbor, with the size
written at that time: if the latter changes, the chosen size is forgotten. The mouse cursor (double
arrow) is requested from ImGui.

The tab chosen in a `Tabs` without `value` and the open state of a `TreeItem` without `open` are
kept by path too, like all the state of the interaction: in a `for`, the path contains the index of
the iteration, so an insertion or a removal moves this state to another item.

`boxes()` always gives, for debugging (list of the handlers of the player), each `EventHandler`:
the event, the action, its arguments evaluated when drawing (the data does not change during the
frame, L § 13.3) and the position of the handler. The `trigger` of a component are followed up to
the handler of the instance (L § 5.4), a `trigger` without a handler gives nothing. `$value`, only
known on interaction, is left `null`; `value_args` gives the positions to replace. An expression
that combines `$value` (`($value * 2)`) is `null` too, its position in `computed_args`: `Engine`
evaluates it when the event occurs, before the end of the frame (`WidgetHandler::computed`),
including through `trigger`.

### 4.3 Usage

```cpp
sle::Engine engine(sle::ThemeOptions{.primary = sle::Color::rgb(0xF2A541)});
engine.load_font_file("JetBrainsMono-SemiBold.ttf",
                      {.family = "mono", .weight = sle::FontWeight::Bold});
engine.on("transport_play", [&] { state.playing = !state.playing; });
engine.on("chord_picker_open", [&](int bar) { open_chord_picker(state, bar); });

if (!engine.load_file("ui/main.layout")) {
    return EXIT_FAILURE;   // already reported: "main.layout:42:17: error: ';' expected"
}

// On each frame, between ImGui::NewFrame() and ImGui::Render(): input, drawing, actions.
engine.frame("main", data);
```

## 5. Rendering

### 5.1 `Painter`

```cpp
namespace sle {

// --------------------------------------------------------------------------
class Painter
{
  public:
    virtual ~Painter() = default;
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    virtual void rect(const Rect& rect, const Fill& fill, const Stroke& line,
                      const Corners& corners) = 0;
    virtual void circle(Vec2 center, float radius, const Fill& fill, const Stroke& line) = 0;
    virtual void path(std::span<const PathCmd> commands, const Fill& fill,
                      const Stroke& line) = 0;
    virtual void text(Vec2 baseline, const Font& font, Color color, std::string_view text) = 0;
    virtual void image(const ImageFile& image, const ImageFill& fill) = 0;
    virtual void push_clip(const Rect& rect) = 0;
    virtual void pop_clip() = 0;
    virtual void begin_node(const LayoutBox&) {}
    virtual void end_node() {}
};

}   // namespace sle
```

Two outputs, both public: `ImGuiPainter` (`sle/painter_imgui.hpp`) keeps `ImDrawList&` and the
`ImGuiFonts`, a table of the faces → `std::reference_wrapper<ImFont>`; `SvgPainter`
(`sle/painter_svg.hpp`) writes the document in `finish()`. A `Stroke` has square caps and mitered
joins by default, like the lines of ImGui.

### 5.2 `Input`

Internal structure (`internal/interaction.hpp`) filled by `Engine::frame()` from `ImGuiIO`; the
tests of `Interaction` build it directly, without an ImGui context.

### 5.3 `FontMetrics`

Measurement from TTF files, read from disk or given in memory, with stb_truetype. `FontFile` owns
the bytes; `ImGuiPainter` loads the same files in the ImGui atlas. `FontMetrics` stores nothing: it
is a view of the registered fonts (`FontMetrics{fonts}`), valid as long as they exist.

The convention of L § 14.2 is that of ImGui 1.93 (stb_truetype loader), which `FontMetrics`
reproduces exactly:

- scale `size / (a − d)` (`stbtt_ScaleForPixelHeight`), final size rounded (`GetRoundedFontSize`):
  `written size × FontScaleMain × FontScaleDpi`, that is `× font_scale × zoom × scale` here;
- advances not rounded (`PixelSnapH` false), width rounded up to the pixel (`ImCeilFast` of
  `CalcTextSize`);
- baseline at `⌈a × scale⌉` (`baked->Ascent`);
- fallback to another font for missing characters (`MergeMode` of `ImGuiFonts`).

### 5.4 Outputs

- **ImGui** (`ImGuiPainter`, `sle/painter_imgui.hpp`): `ImDrawList` chosen by `Engine::frame()` (or
  by the host for a static drawing); input is read by `frame()`. Families (`ImGuiFontFace`: file
  and fallbacks) are loaded once in the atlas of the current context by `ImGuiFonts`, from the
  bytes of the `FontFile` objects (fallbacks in `MergeMode`). Text is placed on the given baseline
  (`ImFontBaked::Ascent`), at the size of the engine (dynamic fonts of ImGui 1.92+). Glyphs are
  drawn by FreeType (`internal/font_loader.hpp`, `ImFontConfig::FontLoader`) with the metrics of
  stb_truetype, hence the measurement of § 5.3: vertical hinting only (instructions of the font,
  like DirectWrite, or `FT_LOAD_TARGET_LIGHT` if it has none), advances not rounded, horizontal
  oversampling (×4 up to 24 px, ×2 up to 48 px). `imgui_freetype` is not suitable: it rounds
  advances. Each family has two variants with the same metrics, chosen by the luminance of the
  text: light (reinforced coverage, `2c / (1 + c)`) and dark (raw coverage); settings adjusted to
  the rendering of the SVG by Firefox on Windows. Differences: a filled path is filled sub-path by
  sub-path (`AddConcavePolyFilled`, no holes); round caps drawn square.
  Images are textures created through ImGui (`ImTextureData`), so the renderer backend of the host
  needs nothing more. ImGui has no mipmaps: an image drawn at half its size or less uses a texture
  reduced by a power of two (stb_image_resize2); a small repeated image is copied several times in
  its texture, to draw few rectangles.
- **SVG**: each image embedded once, in base64 (`<defs>`), then placed by `<use>`, or by a
  `<pattern>` when it is repeated. `<rect>`, `<circle>`, `<path>`, `<text>`, `<clipPath>`, one
  `<g>` per node (`begin_node`, attributes `data-path`, `data-type`, `data-source`). Only the faces
  of the drawn texts are declared (`@font-face`), embedded in base64 (standalone file) or
  referenced by URL (`SvgFontFace::url`); an SVG displayed by `<img>` or drawn in a canvas does not
  load external fonts. `font-size` is the em size (`Font::em_size`, L § 14.2); text without kerning
  or ligatures, the fallback font second in `font-family`.
- **PDF, HTML / CSS**: later. HTML may first be a `Painter` with absolutely positioned elements; a
  translation of the tree to flexbox would require another interface.

### 5.5 Windows of `Engine::run()`

`Engine::backend(sle::Backend, WindowOptions)` selects the window (title, size, optional position,
or `fullscreen`), `Engine::run(data)` opens it, creates an ImGui context and loops: `poll_events`,
`new_frame`, `frame()` on the screen selected by `show(id)` or, otherwise, on the first root,
`render`. A host that has its own window and its own loop calls `set_window()` and `render()`
(below), or `frame()` if it handles Dear ImGui itself.

`Engine::show(id)` (L § 7.5) sets the default root of `run()`, `frame()` and `draw()`, from an
action or between two frames; `show("")` goes back to that of the layout. It calls
`Interaction::cancel()` when the screen changes. After a reload without that node, the screen is
again the root of the layout, with a warning.

`Engine::run_loop(on_frame)` has the same window and the same loop, but the host does the
frame (root, scale, ImGui windows). Apart from `debug_tools()` (§ 5.6), the engine has
no shortcut: both backends pass the keyboard to ImGui, so `on_frame` reads F5, Escape… with
`ImGui::IsKeyPressed` and ends the loop with `quit()`. It may reload the layout in the same
`Engine`; the `Engine` of the loop must not be destroyed.

`sle::run({{a, data_a}, {b, data_b}})` (`EngineRun`) runs several engines in one loop of the main
thread, each in its own window and its own ImGui context: `run()` is `sle::run()` with one engine.
On each turn, the events are read once per backend (`poll_events`), then each open window draws
its frame. A window closed by the user, or whose engine calls `quit()`, is closed alone;
`reopen()` opens it again after the current frame, with a new ImGui context, the state of the
engine kept. The loop ends when no window is left. The engines can share their data, or call the
`quit()` or `reopen()` of another one.
With vsync on every window, the windows of a same backend may share the refresh rate.

`Engine::set_window(SDL_Window&, SDL_Renderer&)` and `Engine::set_window(GLFWwindow&)` give the
engine a window of the host, which keeps its loop, its events and its drawing. The engine creates
an ImGui context and opens on the window the ImGui backends compiled in `sle::sle` (`HostWindow`,
`attach_window`); the window is not owned. In the loop, `process(SDL_Event)` gives each SDL3 event
to ImGui and returns true if the layout takes it (key or text while the engine has the keyboard,
pointer over an ImGui window); with GLFW, the callbacks installed by ImGui call those of the host,
installed before `set_window()`. `render(data)` draws an ImGui frame after the drawing of the host,
without clearing nor presenting: `frame()` on the screen of `show()`, at the display density.
`release_window()` closes the backends and the
context before the host destroys its window (the destructor of the engine does it too, if the
window still exists then). Each call makes the ImGui context of the host current again. Examples:
`sle-example-host-loop-sdl3`, `sle-example-host-loop-glfw`.

`BackendWindow` (`internal/backend.hpp`) is the internal interface of a window: opened on
construction, in the current ImGui context, which becomes its own (`context()`), closed on
destruction. The event queue is common to all the windows of a backend:

- SDL3: `poll_sdl3` reads `SDL_PollEvent` once and gives each event to every window, in its
  context; `imgui_impl_sdl3` ignores the events of another window (`windowID`).
  `SDL_EVENT_QUIT` closes all the windows.
- GLFW: `glfwPollEvents` once; the callbacks of `imgui_impl_glfw` find the context of each window
  themselves. `glfwInit` / `glfwTerminate` are counted, and each window makes its OpenGL context
  current before drawing and when it is closed.

| Backend | ImGui platform | ImGui renderer | Source |
|---|---|---|---|
| `SDL3` | `imgui_impl_sdl3` (imgui package) | `imgui_impl_sdlrenderer3` | `backend_sdl3.cpp` |
| `GLFW` | `imgui_impl_glfw` | `imgui_impl_opengl3` | `backend_glfw.cpp` |

GLFW has no 2D rendering: the drawing goes through OpenGL 3, whose functions ImGui loads itself. A
backend that is not compiled is an error at run time (`EXIT_FAILURE` and error reported). Adding a
backend: a value of `Backend`, a class derived from `BackendWindow` and its `poll_*` function, a
CMake and Conan option.

### 5.6 Debugging

The ID Stack Tool of ImGui shows the path of the node under the pointer (`main/row0/button0`). The
layout has no ImGui item: while the tool is shown (`id_stack_tool_shown`), whoever shows it,
`Engine::frame()` makes the deepest node under the pointer (`Interaction::node_at`), even an inert
one, the hovered item of ImGui (`SetHoveredID` of `imgui_internal.h`), with one `PushID` per path
segment. The layout stays interactive. Nothing is declared, nor computed, while the tool is hidden.

- A host that draws ImGui windows (`frame()`, `run_loop()`) calls `ImGui::ShowIDStackToolWindow()`
  when it wants, without any setting of the engine.
- `Engine::debug_tools(true)`, disabled by default, is a shortcut for the others (`run()`,
  `sle::run()`, `render()`): F1 shows or hides the tool. Enabled by the player, the host examples
  and the tutorial.

### 5.7 File dialog

`Engine::ask_open(options, on_chosen)` and `Engine::ask_save(options, on_chosen)` open the same
dialog box, written in SimpleLayout (`layouts/file-dialog.layout`, embedded in the library). They
return at once; `on_chosen` is called with the path at the end of a later frame, and not at all if
the user cancels.

- **An engine in the engine.** The dialog has its own `Engine`, with a copy of the colors, the fonts
  and the icons of the host. `Engine::frame()` draws the layout of the host without input, then the
  dialog over it with the same painter: it works with `run()`, `render()` and `frame()`, once per
  ImGui frame. `on_chosen` is called once the dialog is closed: it may ask for another file.
- **Long lists.** A node costs a few microseconds: only the rows around the visible ones are in the
  data (`rows_around`), two `Spacer` stand for the others. The scroll position is that of the
  `Interaction`, changed with `Interaction::scroll_to`.
- **Double click.** The folder is shown when the button is released: otherwise the `click` of that
  release would select an entry of the new list.
- **Disk.** Directories are read in the frame, without a thread. The label of a volume is only asked
  to a fixed disk, the share of a network drive comes from `WNetGetConnection`: a disconnected drive
  does not block the opening of the dialog, but showing it may wait.
- Texts in English, only the title is given by the host. Escape cancels, a click on the backdrop
  does not. Without a text field being edited: Enter accepts, Backspace shows the parent folder, the
  arrows change the selection.

## 6. Registered widgets

A type of the host derives from `sle::WidgetType`, the class of the builtin types, and is added by
`Engine::add_type()` before loading the layouts that use it. The API is provisional: it lives in an
internal header, `sle/internal/widget_type.hpp`. Complete example: `sle-example-custom.cpp`
(`Rating`).

```cpp
class RatingType final : public sle::WidgetType
{
  public:
    RatingType() : WidgetType("Rating", properties(), {"click", "change"}) {}

    // Size of the content, inside the padding, in output pixels (L § 7.6).
    sle::Vec2 measure(const sle::Widget& w, const sle::MeasureContext&) const override
    {
        return {5 * 24 * w.box.k, 20 * w.box.k};
    }

    // Content, in w.rect, after the background and the border, before the children.
    void draw(const sle::Widget& w, sle::DrawContext& context) const override
    {
        const double value = sle::get(w, "value").number();
        draw_stars(context.painter(), w.rect, value, context.named(sle::EngineColor::Primary));
    }

    bool takes_clicks() const override { return true; }

    void release(const sle::Widget& w, bool over, sle::PointerContext& context) const override
    {
        if (over) {
            context.emit(w, "change", star_under(w, context.input().pointer.x));
        }
    }

  private:
    static std::vector<sle::PropertyDef> properties()
    {
        // size, margin, flex, color...
        std::vector<sle::PropertyDef> out = sle::common_properties();
        const sle::Fallback zero = sle::Fallback::Own(sle::Value::Number(0));
        out.push_back({"value", sle::PropKind::Number, {}, zero});
        return out;
    }
};

engine.add_type(std::make_unique<RatingType>());
```

The constructor gives the name, the accepted properties and the events. Each property has a kind
and a fallback (`Fallback`: `Own` value, `Inherited`, `Default`, `Shorthand`, `Side`, see
`docs/architecture.md`). `common_properties()` gives those of every laid out node, the base of a
type of the host.

`add_type()` throws `std::invalid_argument` in these cases:

- a name that does not start with an uppercase letter;
- a type already known;
- a floating type (`Overlay`, `Dialog` and `ContextMenu` are reserved to the engine);
- a property unknown to the language without an `Own` fallback;
- a `Shorthand` or `Side` property that is not one of the language.

The virtual functions all have a default that does nothing:

- `measure()` receives a `MeasureContext`: the `FontMetrics&` and the `DrawOptions` (scale…).
  Without it, an `auto` dimension of the content is 0.
- `draw()` receives a `DrawContext`, valid for the duration of the call. It gives the `Painter&`,
  the resolved colors (`color()`, `named()` for a color of the engine), and helpers for the text,
  the icons, the background and the border. It also gives the hover state, the interaction state and
  `warn()`.
- `takes_clicks()` returns true for a type that receives the clicks without a handler. Then
  `press()`, `drag()` and `release()` receive a `PointerContext`. It gives the input, `emit()` of
  an event with a value, the capture of the pointer and a state kept from one frame to the next.
  The `click` event itself is emitted by the engine after `release()`.

The evaluated properties are read with `sle::get(w, name)`. A registered widget draws only through
the `Painter`, to appear in all outputs; it must not call ImGui directly.

## 7. Tests

- `Engine::run()` with the "dummy" video driver of SDL (`test_run.cpp`): injected click, action,
  modified data, `show()`, `quit()`; `run_loop()`: key, reload; `sle::run()`: two windows,
  shared data, `quit()` and `reopen()` of the other engine. The GLFW backend has no automatic
  test (OpenGL without a display).
- doctest, one file per internal header (`test_<header>.cpp`), mostly without an ImGui context;
  `test_simple_layout.cpp` goes through the whole engine (syntax, checks, flex, components, `if`,
  `for`, interpolation), `test_editor*.cpp` through the editor without its window.
- Test `Painter` classes that record what is drawn (`NullPainter` of `helpers.hpp`: rectangles
  counted, texts in order).
- ImGui context without a window for the tests of `Engine::frame()`.
- Layouts rendered or checked by an executable: `example-*`, `doc-image-*`, `check-sle-example-*`
  and `check-tutorial-*` (§ 8.1). `doc-code` compares the code of the illustrations with the one
  copied in the specification.

## 8. Tools

### 8.1 `sle-viewer` viewer

Standalone tool of this repository:

```
sle-viewer examples/10-player.layout -o player.svg
```

It plays the role of the host with a demo theme (`demo_theme.cpp`: font `ui` = Inter, colors of the
engine, icons, actions; list in [examples/README.md](../examples/README.md)). The data document is
`--data` or the `.json` next to the `.layout`; its top-level keys are declared as global names.

The CTest tests `example-<name>` render each `examples/*.layout` with `--strict` (failure on any
diagnostic, including drawing warnings), and `doc-image-<name>` each `docs/images/*.layout`.
The tests `check-sle-example-<name>` run each host example of `sources/binaries/sle-examples/`
with `--check` (`check.hpp`): it registers its actions and loads its layout with its data, then
draws the screen shown at start once, in its initial state, to SVG without a window; failure on
any diagnostic. Neither the interactions nor the states they lead to (handlers, open `Overlay`,
other screens) are drawn; the whole file is still checked on loading. The tests
`check-tutorial-<name>` do the same for the applications of `tutorial/`.

### 8.2 `sle-player` player

```
sle-player examples/08-controls.layout [--glfw] [--size 900x620] [--data d.json]
           [--root id]
```

SDL3 (default) or GLFW window opened by `Engine::run_loop()` (§ 5.5), same demo host as the viewer
(`sle-lib-demo`). The player only contains the content of the frame: a transparent ImGui window
covers the whole window, behind the others, and the layout is drawn in it on each frame by
`Engine::frame()` with `in_window` (input, drawing, actions). Escape does not close the window when
`io.WantCaptureKeyboard` is true (focused TextEdit, open Combo list).

F1 shows the ID Stack Tool of ImGui (`Engine::debug_tools()`, § 5.6), F5 reloads.

The interactions are those of the engine (§ 4.2). There is no application behind the actions: those
of the demo theme are typed (`examples/README.md`) and write their call on the standard output
(`action select(2)`); the data does not change, so a value displayed by `value:` remains that of the
document. `--action name:types` adds an action.

### 8.3 `sle-editor` editor

```
sle-editor [examples/08-controls.layout] [--glfw] [--data d.json] [--root id]
```

Visual editor: inspection, properties of a node, structure (nodes added, moved, removed), direct
manipulation of the drawing, styles, states, components and data. The text of the files is the
reference: the syntax tree keeps neither the comments nor the formatting, it only tells where to
edit.

- Two engines: that of the window (`run_loop()`, an empty layout), and that of the demo host, drawn
  by `frame()` in an ImGui window. The editor thus opens a file that does not load yet.
- `Engine::files()` gives the texts read by the last loading, even failed, and the files to watch.
  Their dates are read four times per second (`FileWatcher`), without a thread.
- `FrameOptions::input` at false: the layout keeps its state (chosen tab, scroll positions) but
  ignores the pointer, whose clicks select the nodes.
- The nodes are those of `Engine::boxes()` (`LayoutNodes`): only what is drawn can be selected. The
  position of a node gives its start; `SourceText::statement` finds its end, by its braces. The
  root of a component is written where the component is used, its content in the component.
- After a failed loading, the previous drawing stays, but its nodes are no longer linked to the
  source, whose text has changed.

Edits (`Document`, `property_edit.hpp`, `PropertyPanel`):

- An edit replaces a value, inserts `name: value;` after the last property or `use` of the block, or
  removes the property. What an `if` writes is not listed.
- The new text is given to `Engine::set_unsaved_text()`, then everything is loaded again. If the
  loading fails, the previous text comes back: an edit never leaves an incorrect file.
- `History` keeps the whole texts before and after each change, of one file or more, and the
  selected node. The changes of one drag are a single one. A file changed on disk by another
  program is a change too: it replaces the text of the editor, even edited, and undo brings the
  edits back.
- Structure (`source_edit.hpp`, `structure_edit.hpp`): a statement is inserted, removed or moved
  with its comments, on lines of its own with the indentation of its new place. A node written
  apart is moved by its `NodeRef`, removed with its definition (it would become a root), and
  copied in one piece, its references replaced by their definitions. A copy whose identifier is
  already used gets another one.
- An edit of the structure waits for a drawing whose nodes are up to date (`nodes_current()`): the
  places in the text shift at each loading. The node to select is then found by its place, since its
  path depends on its new rank.
- `takes_children()` and `allows_child()` only filter the menus, and refuse what the engine would
  ignore without an error; a test compares them with the engine, which has the last word.
- Drawing (`canvas_edit.hpp`, `CanvasDrag`): the geometry and the state of a drag, without Dear
  ImGui, in output pixels. A size is computed from the rectangle and the scale at the press
  (`LayoutBox::scale`), written in whole `px`, whatever its unit was. A position starts from the
  written `x` and `y`; if a style or an expression gave another one, the first drawing after the
  edit tells the difference, which corrects the next ones.
- During such a drag, each move reads the files again, and the history keeps a single change. A
  move in the structure is only done by the release. `drop_at()` finds its place: the innermost
  container that accepts the node, never through the limit of a component, whose content is
  written elsewhere.
- No handle on the root, whose size is that of the window, nor on a cell, whose size is that of its
  `Grid`.
- Edited block (`EditedBlock`, `block_at()`): the node, or a style that it uses, and one of their
  states. A state block is added with its first property and removed with its last one. The
  properties of a named style are those of the type of the selected node, since a style has no type;
  the engine then refuses what another node that uses it does not accept.
- The chosen state is drawn by `DrawOptions::preview`: the states of the pointer and of the focus
  are replaced by those of the preview; for `:disabled` and `:checked`, the value that gives the
  state is written in the built tree. The data and the interaction do not change.
- New style (`style_edit.hpp`): a property that reads a local variable is not offered, a style only
  sees the file-level ones.
- New component (`Structure::extract`): the parameters are the variables read among `locals()`,
  those of the blocks around the node, and the events of its `trigger`. Nodes written apart are
  put back in it.
- Data (`data_edit.hpp`, `DataPanel`): the JSON text is edited like the layouts, by ranges, which
  keeps its order and its formatting. nlohmann::json checks it, but does not give the positions: a
  small reader finds them. `demo::Host::set_unsaved_data()` gives the text to the next loadings.
  Another type keeps what it can of the value (`converted()`): the number written in a text, a value
  as the only item of an array and back.
- Reading of the data (`data_usage.hpp`): the syntax trees are walked with the scopes of the strict
  check, through loops, components and their events, to find the value of the document behind each
  `$name` and `.name`, and its place in the text.
- New key (`data_rename.hpp`, `Document::rename_data()`): the data and the layouts change in one
  edit. The edited layouts are read again before it is kept: each place must read the same value as
  before, which a declaration of the new name would prevent.
- Missing data document (`data_template.hpp`, `Document::create_data()`): each use of a variable
  gives its value (type of the property, value it is compared to, operand). What is only read on the
  left of a `??` is left out. An empty text stands for no document: undoing the creation of a saved
  one removes its file at the next save.
- `Workspace` holds the opened layout, with its host and its editor, and replaces them for New, Open
  and Save as: a `Document` never changes its file. It does so before the drawing of a frame, since
  the draw lists refer to the fonts of the host. The editor only asks (`FileAction`), once its edits
  are saved or given up.
- A layout that is not on disk is an unsaved text of the engine (`Document::is_new()`), without
  being an edit to save: a new layout left as it is closes without a question.
- `Document::save_as()` refuses to replace the `.json` of another layout, and writes the imports
  that were edited in their own place.
- Dialogs (`FileDialog`): that of the engine (`EngineFileDialog`, § 5.7), drawn by an engine with an
  empty layout in an ImGui popup over the whole display, since the panels are ImGui windows. The
  tests of `Workspace` replace it by a class that answers at once.
- The title of the window follows the file by `Engine::set_window_title()`.
- `save()` reads the disk first: a file changed in the meantime is not overwritten.
- `WindowOptions::can_close` keeps the window open to ask what to do with the files not saved.

## 9. Implementation decisions

- Interface with virtual functions for `Painter`; type erasure or command list to be reconsidered
  later.
- No raw pointer; ownership by `std::unique_ptr`.
- Every text of a path (imports, diagnostics, `LoadedFile::name`, `add_source()`) is in UTF-8, by
  `path_text.hpp`: `std::filesystem::path::string()` and its constructor from a `std::string` use
  the code page on Windows. The host gives the files on disk as `std::filesystem::path`.
- No hot reload in the engine; `sle-editor` does it on top of `Engine::files()`.
- Components instantiated when drawing (L § 5.4); `NodeRef` resolved on loading by copy.
- Strict mode (L § 13.1): separate pass after the checks (`check_data.cpp`), which follows each
  expression to the values of the document it may refer to.
- Units (L § 7.1): loading types the values it can (literals, declared variables, computations) and
  rejects a length without a unit or a computation mixing units; the type and the unit of a value
  that depends on the global scope, a parameter or a loop are checked when the frame is built
  (`Builder::check_values`), the rejected property being removed with a warning.
