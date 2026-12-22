<p align="center">
  <img src="docs/readme/logo.svg" alt="SimpleLayoutEngine logo" width="128">
</p>

<h1 align="center">SimpleLayoutEngine</h1>

<p align="center">
  <strong>Describe your screens in a small declarative language, keep your application logic in
  C++.</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-20-blue?logo=cplusplus" alt="C++20">
  <img src="https://img.shields.io/badge/Conan-2-6699cb?logo=conan" alt="Conan 2">
  <img src="https://img.shields.io/badge/CMake-4-064f8c?logo=cmake" alt="CMake">
  <img src="https://img.shields.io/badge/platforms-Windows%20%7C%20Linux-lightgrey"
       alt="Platforms">
  <img src="https://img.shields.io/badge/rendering-Dear%20ImGui%20%7C%20SVG-orange"
       alt="Dear ImGui">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green" alt="License: MIT"></a>
</p>

Engine of the SimpleLayout language (`.layout`): declarative description of screens (flex boxes,
components, conditions, repetitions), checked on loading and drawn by an abstract `Painter`. Two
outputs are provided, one interactive (Dear ImGui), the other static (SVG), as well as a viewer, a
player and [examples](examples/README.md).

<p align="center">
  <img src="docs/readme/player.svg" alt="A music player screen written in SimpleLayout" width="800">
  <br>
  <em><a href="examples/10-player.layout">examples/10-player.layout</a>, rendered to SVG by
  <code>sle-viewer</code></em>
</p>

## Why SimpleLayout?

- **The layout is data, not code.** A `.layout` file describes everything that is seen: nodes,
  sizes, colors, fonts, hover and pressed states, what each click calls. Change a color or a
  caption, start the application again: no rebuild.
- **The host stays small.** The C++ side keeps the state, gives it to the layout as JSON, and
  registers the actions. It draws nothing itself.
- **Errors are caught on loading**, with their line and column: unknown property, wrong type of
  an action parameter, typo in a variable name (`$expresion`)…
- **Flexbox you already know**: `Row`, `Column`, `Grid`, `Stack`, `grow`, `flex`, `justify`,
  `align`, `gap`, `padding`, min / max bounds.
- **Real widgets**: `Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`, `Scroll`, `Splitter`,
  `Dialog`, `Overlay`, `ContextMenu`, tooltips, and widget types of the host.
- **Reusable pieces**: components with parameters and events, named styles (`use primary;`),
  `:hover` / `:pressed` / `:disabled` states, `import`, `if` / `else`, `for` loops over the data.
- **Drop-in for Dear ImGui applications**: one call, `engine.frame()`, between `ImGui::NewFrame()`
  and `ImGui::Render()`. Or let `Engine::run()` open the window for you (SDL3 or GLFW).
- **Same layout, two outputs**: interactive with Dear ImGui, static with SVG (documentation, tests,
  snapshots).

## A taste of the language

A window with a centered button. The layout:

```
Column #main {
    justify: center;
    align: center;
    Button {
        text: "Click me";
        width: 160px;
        on click: hello("World!");
    }
}
```

The host, simplified from
[sle-example-hello.cpp](sources/binaries/sle-examples/sle-example-hello.cpp):

```cpp
#include <sle/engine.hpp>

int main()
{
    sle::Engine engine;
    engine.backend(sle::Backend::SDL3, {.title = "Hello SimpleLayout"});
    engine.on("hello", [](const std::string& name) { std::cout << "Hello " << name << std::endl; });

    if (!engine.load_text(kLayout)) {
        for (const auto& diagnostic : engine.diagnostics()) {
            std::cerr << diagnostic.to_string() << std::endl;
        }
        return EXIT_FAILURE;
    }

    return engine.run();
}
```

A larger excerpt, the channel strip of the mixer above: a component with parameters, an event,
conditional styles, and a level bar made of two flex children.

```
component Channel($name, $level, $tint, $muted, $index, event mute) {
    Column {
        width: 64px;
        gap: 6px;
        align: center;
        padding: 8px 0;
        rounding: 6px;
        background: $bar;
        Label { text: $name; font: ui 10px; color: muted; }
        Column {
            width: 10px;
            flex: 1 1 0;
            rounding: 5px;
            background: border;
            Spacer { flex: (100 - $level) 0 0; }
            Row {
                flex: $level 0 0;
                rounding: 5px;
                background: $tint;
                if $muted {
                    background: $dim;
                }
            }
        }
        Button {
            text: "M";
            use soft;
            if $muted {
                use danger;
            }
            on click: trigger mute($index);
        }
    }
}

Row {
    for $channel, $i in $channels {
        Channel {
            name: $channel.name;
            level: $channel.level;
            tint: $channel.color;
            muted: $channel.muted;
            index: $i;
            on mute: mute($value);
        }
    }
}
```

## Screenshots

Two small desktop applications from the [tutorial](tutorial/README.md), each one a `.layout` file
and a C++ class that knows nothing about the window:

| [Calculator](tutorial/calculator/) | [Minesweeper](tutorial/minesweeper/) |
|:---:|:---:|
| ![calculator](tutorial/images/calculator.jpg) | ![minesweeper](tutorial/images/minesweeper.jpg) |
| one action, `Engine::run()` | board from the data in a `Grid`, right click, `run_loop()` |

The builtin controls, styled by named styles
([examples/08-controls.layout](examples/08-controls.layout)):

![controls](docs/readme/controls.svg)

Every property of the language is illustrated in the specification, with the `.layout` that draws
it: [docs/language.md](docs/language.md).

## Documentation

- Language specification: [docs/language.md](docs/language.md) (French mirror:
  [docs/langage.md](docs/langage.md)).
- C++ implementation choices: [docs/implementation-cpp.md](docs/implementation-cpp.md).
- Classes of the engine: [docs/architecture.md](docs/architecture.md).
- Step-by-step tutorial: [tutorial/README.md](tutorial/README.md).
- `.layout` examples rendered by the viewer: [examples/README.md](examples/README.md).

## Building

C++20, Conan 2, CMake 4.

```
conan install . -pr default -b missing
cmake --preset conan-default
cmake --build --config Release --preset conan-release
ctest --preset conan-release
```

## Using the package

```python
self.requires("simple-layout-engine/0.1")
```

```cmake
find_package(simple-layout-engine CONFIG REQUIRED)
target_link_libraries(app PRIVATE sle::sle)
```

### Complete application

`Engine::run()` opens a window, manages Dear ImGui and draws the first root of the layout until the
window is closed (or `engine.quit()`, from an action):

```cpp
sle::Engine engine;
engine.backend(sle::Backend::SDL3, {.title = "Hello"});   // or sle::Backend::GLFW
engine.on("hello", [](const std::string& name) { std::cout << "Hello " << name << std::endl; });
if (!engine.load_text(source)) {
    for (const auto& d : engine.diagnostics()) {
        std::cerr << d.to_string() << std::endl;
    }
    return EXIT_FAILURE;
}
return engine.run(data);   // data: optional JSON, read again on every frame
```

Several screens fit in a same layout, one per file-level node; an action goes from one to another
with `show()`:

```cpp
engine.on("open_settings", [&] { engine.show("settings"); });   // Column #settings { … }
engine.on("back", [&] { engine.show("main"); });
```

To choose the root on each frame, read keys or add ImGui windows, `run_loop()` keeps the window and
the loop but leaves the frame to the host:

```cpp
return engine.run_loop([&](float scale) {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        engine.quit();
    }
    sle::FrameOptions options;
    options.draw.scale = scale;
    engine.frame("main", data, options);
});
```

A host that already has its window and its loop, like an SDL3 or GLFW game, gives its window to
the engine and draws the layout after its own drawing:

```cpp
engine.set_window(*window, *renderer);   // SDL3; GLFW: engine.set_window(*window)
while (running) {
    while (SDL_PollEvent(&event)) {
        if (engine.process(event)) {     // taken by the layout (focused TextEdit…)
            continue;
        }
        // … events of the game
    }
    // … drawing of the game
    engine.render({{"score", game.score}});
    SDL_RenderPresent(renderer);
}
engine.release_window();                 // before destroying the window
```

Several engines, each with its layout, run in one loop with `sle::run()`, one window each; they
can share their data:

```cpp
const sle::EngineRun engines[] = {{controls, data}, {display, data}};
return sle::run(engines);   // until both windows are closed
```

The backends are compiled in `sle::sle`: Conan options `with_sdl3` and `with_glfw` (enabled by
default), CMake `SIMPLE_LAYOUT_WITH_SDL3` and `SIMPLE_LAYOUT_WITH_GLFW`. The engine uses by
default the font embedded in ImGui, limited to Latin-1: for "œ", "…" or "♭", load a font with
`engine.load_font_file("Inter-Regular.ttf", {.family = "ui"})`, one call per face (bold, italic).
Its six colors (`background`, `foreground`, `control`, `border`, `primary`, `muted`) are given to
the constructor, `sle::Engine engine(sle::ThemeOptions{...})`, by default those of Dear ImGui.

### Inside an existing Dear ImGui application

Dear ImGui is a dependency of the core (`sle::sle`): an ImGui application calls `engine.frame()`
between `ImGui::NewFrame()` and `ImGui::Render()`, and the engine reads the input from ImGui, adds
the registered fonts to the atlas, draws and calls the actions.

## Host examples

One small executable per feature, in
[sources/binaries/sle-examples](sources/binaries/sle-examples/), each one with its layout in
`layouts/`. All of them take `--sdl` (default) or `--glfw`, except the two host loops. F1 shows the ID
stack of ImGui (`Engine::debug_tools()`): the path of the node under the pointer.

| Example | Shows |
|---|---|
| `sle-example-hello` | a button |
| `sle-example-textedit` | multiline text input |
| `sle-example-state` | state modified by the layout, with three generic actions |
| `sle-example-multiple-screens` | several screens, changed by `Engine::show()` |
| `sle-example-pseudo-classes` | `:hover` and `:pressed` |
| `sle-example-disabled` | nodes disabled by `enabled`, `:disabled` |
| `sle-example-stack` | uses of a `Stack` (badge, piano keys, card, veil) |
| `sle-example-overlay` | modal overlays |
| `sle-example-dialog` | movable dialog boxes |
| `sle-example-colors` | predefined colors |
| `sle-example-theme` | colors of the engine computed from eight colors, dark and light |
| `sle-example-slider` | `Slider` with and without `step` |
| `sle-example-combo` | open lists of `Combo`, short and long |
| `sle-example-custom` | type of widget of the host |
| `sle-example-tooltip` | tooltips, with the type style `Tooltip` |
| `sle-example-context-menu` | context menus, submenus, long menus that scroll |
| `sle-example-multiple-windows` | two engines, two windows, shared data |
| `sle-example-import` | imports from a memory tree |
| `sle-example-fonts` | a text in several font faces |

## Viewer

`sle-viewer` reads a `.layout` file (and the `.json` data file next to it) and writes the SVG
rendering. For a window, see the [player](#player). Options:
[examples/README.md](examples/README.md).

```
build/Release/sle-viewer examples/10-player.layout -o player.svg
```

It is built by default; the Conan option `-o "&:with_viewer=False"` (CMake:
`SIMPLE_LAYOUT_BUILD_VIEWER=OFF`) omits it, along with its CLI11 dependency and the tests of the
examples.

## Player

`sle-player` draws a `.layout` file in an SDL3 (default) or GLFW (`--glfw`) window with Dear ImGui
and makes it interactive: click, right click and double click, `Toggle`, list of a `Combo`, drag of
a `Slider`, text input in a `TextEdit`. The `on …` handlers of the file call no real action: each
event writes the call on the console (`click main/row1/button0 : play()`), and the list of the
handlers found is written on loading. F1 shows the ID stack of ImGui (ID Stack Tool), F5 reloads,
Escape closes.

```
conan install . -pr default -b missing
cmake --preset conan-default
cmake --build --config Release --preset conan-release
build/Release/sle-player examples/08-controls.layout --size 900x620
build/Release/sle-player examples/08-controls.layout --glfw
```

`with_player` is enabled by default for now, during the trials, and requires `with_sdl3` or
`with_glfw`; `-o "&:with_player=False"` omits the player. Dear ImGui is a dependency of the core
(`sle::sle`): an ImGui application calls `engine.frame()` between
`ImGui::NewFrame()` and `ImGui::Render()`, and the engine reads the input from ImGui, adds the
registered fonts to the atlas, draws and calls the actions. If the CMake cache keeps a
`SIMPLE_LAYOUT_…=OFF` option from a previous configuration, configure again with `cmake --preset
conan-default -U "SIMPLE_LAYOUT_*"`.

### Editable mode

To develop the engine and the application that uses it at the same time, without `conan create` on
each change:

```
conan editable add path/to/SimpleLayoutEngine
cd path/to/SimpleLayoutEngine
conan install . -pr default -b missing
cmake --preset conan-default
cmake --build --config Release --preset conan-release
```

The application that depends on `simple-layout-engine/0.1` then directly uses
`sources/libraries/*/include` and `build/<config>` of this repository: building the engine again is
enough. Build the engine with the same profile (Release, Debug…) as the application.

To go back to the package of the cache: `conan editable remove path/to/SimpleLayoutEngine`.

## Editor support

A plugin for CLion / IntelliJ ([sle-clion-plugin](sle-clion-plugin/README.md)) brings
highlighting, completion that knows the builtin types, the checks of the engine shown as errors,
quick documentation, a structure view and color previews to `.layout` files.

## License

SimpleLayoutEngine is released under the [MIT License](LICENSE).
