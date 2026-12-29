# SimpleLayoutEngine (SLE)

Engine of the SimpleLayout language (`.layout`): parsing, checking, flex, drawing through an
abstract `Painter`, and SVG output. Dear ImGui is a dependency of the core: the interactive output
is `Engine::frame()`, which reads the input from ImGui. `Engine::run()` is
a complete application on top of `frame()`, with the window of a `sle::Backend` (SDL3 or GLFW),
compiled in the core (Conan options `with_sdl3`, `with_glfw`); `sle::run()` runs several engines,
one window each, in one loop. A host with its own window and loop gives it to
`Engine::set_window()` and calls `Engine::render()`. Used by host applications (Conan package, possibly in editable mode).

## Language

- Code, comments, documentation, layouts (comments and displayed texts) and test names: in English.
- The terms of the specification are the names of the C++ code (`Node`, `NodeRef`, `Handler`, scope,
  shorthand, builtin type, backdrop…).
- `docs/language.md` (English) is the reference of the language. `docs/langage.md` is its French
  mirror: always update both in the same change, with the same sections, the same code blocks (in
  English) and the same inline code.

## Tree

- `sources/libraries/simple-layout-engine/`: engine (`sle::sle`, namespace `sle`), with
  `Engine::frame()`, `ImGuiPainter` / `ImGuiFonts` (`painter_imgui.hpp`) and `SvgPainter`
  (`painter_svg.hpp`), `LogReporter` (`log_reporter.hpp`), which receives the errors and warnings
  and that a host derives from (`std::cout` by default), and the file dialog of
  `Engine::ask_open()` / `ask_save()`, whose layout is `layouts/file-dialog.layout`, embedded at
  build time. Internal headers in `include/sle/internal/`, classes described in
  `docs/architecture.md`.
- `sources/binaries/sle-viewer/`: `.layout` → SVG viewer, with a demo theme (CMake option
  `SIMPLE_LAYOUT_BUILD_VIEWER`, Conan `with_viewer`).
- `sources/binaries/sle-player/`: interactive player on `Engine::run_loop()`, SDL3 backend by
  default, GLFW with `--glfw`, actions written on the console (CMake option
  `SIMPLE_LAYOUT_BUILD_PLAYER`, Conan `with_player`, enabled by default for now).
- `sources/binaries/sle-editor/`: editor of `.layout` files, panels in Dear ImGui (CMake option
  `SIMPLE_LAYOUT_BUILD_EDITOR`, Conan `with_editor`): drawing, tree of the nodes, source, shared
  selection, properties, states, styles, components and structure of the nodes and `.json` data
  edited with undo, files read again when they change. The text of the files is the reference: an
  edit changes a part of it (`property_edit.hpp`, `style_edit.hpp`, `structure_edit.hpp`,
  `data_edit.hpp`), it is never written from the syntax tree. A missing `.json` is created with an
  example of the variables that the layout reads (`data_template.hpp`), a key is renamed in both
  (`data_rename.hpp`). New, Open and Save as replace
  the opened layout (`workspace.hpp`). All but `main.cpp` is in the
  internal library `sle-lib-editor`, tested by `test_editor*.cpp`.
- `sources/binaries/sle-examples/`: host examples, one executable per source, built as soon as a
  backend is, not installed. Layout of each one in `layouts/<name>.layout`, embedded at build
  time by `simple_layout_embed` (`kLayout`, loaded by `load_text`). With `--check` (`check.hpp`),
  an example loads and draws its layout once to SVG, without a window, and fails on any diagnostic
  (tests `check-sle-example-*`). `sle-example-hello.cpp`: minimal example of
  `Engine::run()`, backend chosen by `--sdl` (default) or `--glfw`: centered button,
  "Hello World!" on the console on click. `sle-example-textedit.cpp`: multiline `TextEdit`, text kept in the host data,
  buttons to write it on the console and to clear it. `sle-example-state.cpp`: state in the host
  data, modified by the layout with three generic actions. `sle-example-multiple-screens.cpp`:
  three screens in a layout, changed by `Engine::show()`. `sle-example-pseudo-classes.cpp`: `:hover`,
  `:pressed`, `:checked` and `:focus`, cases to be checked by hand. `sle-example-disabled.cpp`: nodes disabled by
  `enabled` (half opacity, clicks without effect, tooltips kept, selectable text), a `Button` with
  its own `:disabled` block, a context menu with disabled items.
  `sle-example-stack.cpp`: uses of a `Stack` (badge,
  piano keys, card, veil). `sle-example-overlay.cpp`: two `Overlay`, one of them with a nested
  `Overlay`. `sle-example-dialog.cpp`: two movable `Dialog`, and a modal one in an `Overlay`.
  `sle-example-file-dialog.cpp`: small text editor whose files are chosen by `Engine::ask_open()` and
  `Engine::ask_save()` (`--light`: light colors).
  `sle-example-colors.cpp`: predefined colors of `sle::Colors`, in `Grid`.
  `sle-example-theme.cpp`: colors of the engine computed by `ThemeOptions::CreateTheme()`, one
  window dark, one light.
  `sle-example-slider.cpp`: `Slider` with and without `step`.
  `sle-example-tabs.cpp`: a `Tabs` whose tab is kept by the engine (disabled and hidden tabs,
  tooltip, context menu, nested `Tabs`), and a `Tabs` whose tab is kept by the host, its tabs drawn
  as pills by `:checked`.
  `sle-example-tree.cpp`: a `Tree` whose items are opened by the engine (track selected by the
  host, a `Toggle` and a context menu in the rows, a disabled folder), and a `Tree` of the files
  of the host, of any depth, drawn by a recursive component, its items opened by the host.
  `sle-example-combo.cpp`: open lists of `Combo`, short and long, at the top, in the middle and at
  the bottom of the window; a list taller than the room scrolls.
  `sle-example-custom.cpp`: type of the host `Rating` (`Engine::add_type`), stars measured, drawn
  and clicked by the type.
  `sle-example-log.cpp`: class of the host derived from `LogReporter`, diagnostics on the console
  and in a panel of the window, buttons that cause some.
  `sle-example-tooltip.cpp`: tooltips of a toolbar, of labels, under a zoom, at the edges of the
  window, in a `Dialog` and in an `Overlay`, with the type style `Tooltip`, tags in
  those of the toolbar.
  `sle-example-context-menu.cpp`: `ContextMenu` on rows of a list (selected by `on right-click`),
  a `Button` with a checked item, a `Toggle` whose menu follows the data, a `TextEdit`, a "⋮" button
  (`open-on: click`), a menu kept open by the host (`open`), a zoomed row, a canvas with submenus
  and a long menu that scrolls, a deeper node with its own menu, and a `Dialog`.
  `sle-example-multiple-windows.cpp`: two engines, two layouts, two windows in one loop
  (`sle::run`), shared data, each window closed alone, the display opened again by `reopen()`.
  `sle-example-host-loop-sdl3.cpp` and `sle-example-host-loop-glfw.cpp`: a host that has its own
  window and event loop (a ball on a grid, `host_loop_game.hpp`; SDL_Renderer, or GLFW callbacks
  and OpenGL), with SimpleLayout added with as few changes as possible (lines marked
  "SimpleLayout:"): the window given to `Engine::set_window()`, the layout drawn after the game by
  `Engine::render()`, a panel at the top right that only shows the score of the game; each one built
  with its backend.
  `sle-example-import.cpp`: imports from the memory tree, `layouts/shared/` embedded by
  `simple_layout_embed_tree` (`kSources`) and given to `Engine::add_source`.
  `sle-example-image.cpp`: PNG images: files named by the layout (`image("images/logo.png")`, found
  with `Engine::add_import_dir`), covers loaded by the host (`Engine::load_image_file`) and named by
  the data, backgrounds with several images, their position, size and repetition.
  `sle-example-fonts.cpp`: a typed text in several font faces, size chosen by a slider; by default
  the faces of `sources/tests/data/fonts` (Inter, JetBrains Mono), otherwise the files given on the
  command line (`file.ttf`, `family[:face]=file.ttf`, or `--dir folder` for all its `.ttf`).
  `sle-example-richtext.cpp`: tags in the texts (`markup`) and `text-decoration`: basic cases, each
  text shown as it is written then with its tags; advanced ones: typed text, name escaped by the
  host, color of a run computed from the data, search marked by the host, `Button`, `Toggle`,
  `Combo`, `TreeItem` and context menu.
- `tutorial/`: small applications that show how easy a host is, built as soon as a backend is,
  not installed (`tutorial/README.md`): `tutorial-calculator` (calculator like the standard mode of
  Windows, one action, `Engine::run()`), `tutorial-minesweeper` (board from the data in a `Grid`,
  right click, timer updated by `Engine::run_loop()`), `tutorial-tictactoe` (shortest host, nine
  cells in a `Grid`), `tutorial-palette` (shades computed by the color functions of the layout),
  `tutorial-flex` (playground: three items in a `Row` or a `Column`, whose `gap`, `justify`, `align`,
  flex properties, `padding` and `margin` are changed by controls) and `tutorial-todo` (list of
  tasks: component with `event` parameters, `Tabs` that filter, context menu, modal confirmation).
  Each one reads its `.layout` from the sources (path given by CMake), loads Inter from `sources/tests/data/fonts`, and has `--check` (tests
  `check-tutorial-*`).
- `sources/binaries/sle-bench/`: time per frame of `.layout` files with the demo host (load,
  `Engine::frame()`, then build / layout / draw); built with the viewer, not installed.
- `scripts/bench.py`: runs `sle-bench` by hand on `examples/` and on synthetic lists of N rows
  (`--rows`, `--frames`, `--history file.csv` to keep the results with date and commit).
- `scripts/profile.py`: CPU profile of `sle-bench` with gperftools (Linux), run by hand; builds
  its own `sle-bench` with symbols in `build/profile`, one profile per input in
  `build/profile/results/` (`--rows`, `--cum`, `--svg`, `--no-build`).
- `sources/binaries/sle-lib-demo/`: demo host shared by the viewer, the player and the editor
  (theme, fonts, data); internal library, not installed.
- `sources/cmake/simple-layout.cmake`: common CMake functions (prefix `simple_layout_`), with
  `simple_layout_embed` and `simple_layout_embed_tree`.
- `sources/tests/`: doctest tests, data in `sources/tests/data/`; one unit test per internal header
  (`test_<header>.cpp`); `example-*` tests that render each example with the viewer;
  `check-sle-example-*` tests that run each host example with `--check`; `check-tutorial-*`, the same
  for the applications of `tutorial/`.
- `examples/`: `.layout` examples (+ `.json` data); `examples/shared/` is imported, not rendered on
  its own. `examples/images/`: their renders, shown in `examples/README.md`, written by the target
  `examples-images`; build it after a change of the drawing or of an example.
- `docs/`: language specification (`language.md`, French mirror `langage.md`) and C++ implementation
  choices. `docs/images/`: illustrations of the specification, one `.layout` per image. The target
  `docs-images` renders them and copies their code in `language.md` and `langage.md` (test
  `doc-code`); build it after a change of the drawing or of a `.layout`.
- `build/`: generated. Do not read or modify it.

## Building and testing

```
conan install . -pr default -b missing
cmake --preset conan-default
cmake --build --config Release --preset conan-release
ctest --preset conan-release
```

## Editable mode

`conanfile.py` declares in `layout()` the headers of the sources and the library of the build folder
(`build/<config>`, set by `simple-layout.cmake`). Do not change one without the other.
