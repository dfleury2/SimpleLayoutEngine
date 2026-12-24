# SimpleLayout tutorial

Small desktop applications, written with SimpleLayout to show how little a host has to do:

| Application | What it shows |
|---|---|
| [calculator](calculator/) | a whole window in a `.layout`, one action, `Engine::run()` |
| [minesweeper](minesweeper/) | board from the data (`Grid`, `for`), right click, `run_loop()` |
| [tictactoe](tictactoe/) | the shortest host: nine cells from the data, two actions |
| [palette](palette/) | colors computed by the layout (`lighten`, `darken`, `mix`, `contrast`) |

In all of them, the split is the same:

- the **`.layout` file** describes everything that is seen: nodes, sizes, colors, fonts, hover and
  pressed states, what each click calls;
- the **C++ host** keeps the state of the application, gives it to the layout as JSON data, and
  registers the actions called by the layout. It draws nothing itself.

## Building and running

The tutorial is built with the engine as soon as a backend is enabled (Conan options `with_sdl3` or
`with_glfw`, on by default):

```
conan install . -pr default -b missing
cmake --preset conan-default
cmake --build --config Release --preset conan-release
```

Then run `build/Release/tutorial-<name>`, for example `build/Release/tutorial-calculator` (`--glfw`
for the GLFW backend, SDL3 by default).

Each application reads its `.layout` from this folder: change a color, a size or a caption, start
the application again, no rebuild needed. A mistake in the layout is reported on the standard output
with its line and column, and the application does not start.

F1 shows the ID stack of ImGui (`Engine::debug_tools()`): the path in the layout of the node under
the pointer.

## Step 1: the calculator

![calculator](images/calculator.jpg)

[calculator.layout](calculator/calculator.layout) describes the window from top to bottom: the
display, the memory keys, then a `Grid` of four columns for the keypad. All the keys are instances
of one component:

```
component Key($caption, $key) {
    Button {
        text: $caption;
        gap: 2px;
        font-size: 18px;
        on click: press($key ?? $caption);
    }
}

Key { use digit; caption: "7"; }
Key { use operation; caption: "x²"; key: "square"; }
Key { use operation; caption: ""; key: "back"; icon: backspace; }
```

The look of the keys is a set of named styles (`digit`, `operation`, `equals`, `memory`), with
`:hover` and `:pressed` blocks. The display only reads the data of the host:

```
Label { text: $expression; color: #5d5d5d; font-size: 14px; }
Label { text: $display; font: ui bold 44px; }
```

and `MC` and `MR` are disabled while the memory is empty: `enabled: $memory;`.

[calculator.cpp](calculator/calculator.cpp) is a plain `Calculator` class, which knows nothing about
the window, and a `main` of a few lines:

```cpp
Calculator calculator;
nlohmann::json data = calculator.data();   // {"display": "0", "expression": "", "memory": false}
engine.on("press", [&](const std::string& key) {
    calculator.press(key);
    data = calculator.data();
});

engine.load_file(CALCULATOR_LAYOUT, data);
return engine.run(data);
```

`Engine::run()` opens the window and reads `data` again on every frame: the action only has to
update it. Loading with `data` is the strict mode: a name read by the layout and missing from the
data, such as a typo in `$expresion`, is an error on loading instead of an empty text at run time.

The host also loads the font Inter (regular and bold) and registers two icons, `backspace` and
`root`, drawn on a 24 × 24 grid.

## Step 2: the minesweeper

![minesweeper](images/minesweeper.jpg)

The board of [minesweeper.layout](minesweeper/minesweeper.layout) is one `Grid` whose cells come
from the data: the number of columns, and one object per cell.

```
Grid {
    use sunken;
    width: ($columns * $cell_size + 4px);
    columns: $columns;
    cell-height: $cell_size;
    for $item, $index in $cells {
        Cell { cell: $item; index: $index; }
    }
}
```

A `Cell` component draws one cell from its fields (`open`, `flag`, `mine`, `count`…) and sends both
clicks to the host with the index of the cell:

```
on click: reveal($index);
on right-click: flag($index);
```

The relief of the classic look is only styles of borders (`raised`, `sunken`), the color of each
count a conditional expression, and the flag two icons in a `Stack` (a black pole, a red cloth). The
level is chosen in a `Combo` whose items are given by the host.

[minesweeper.cpp](minesweeper/minesweeper.cpp) holds the rules in a `Minesweeper` class, three
actions (`reveal`, `flag`, `new_game`) which play then rebuild the data, and one difference with the
calculator: the time changes without any click. The host therefore draws each frame itself, with
`Engine::run_loop()`, and updates the time before:

```cpp
return engine.run_loop([&](const float scale) {
    data["time"] = game.elapsed_seconds();
    engine.frame({}, data, {.draw = {.scale = scale}});
});
```

## Step 3: the tic-tac-toe

[tictactoe.layout](tictactoe/tictactoe.layout) is the minesweeper in small: a `Grid` of three
columns whose nine cells come from the data, each one a `Cell` component. The lines of the board
are not drawn: the `Grid` has a grey background, and its `gap` lets it through between the white
cells. A free cell is tinted under the pointer only while the game goes on, by a conditional
expression in its `:hover` block:

```
:hover {
    background: ($cell.win ? $win : $cell.mark == "" && !$over ? $hover : $board);
}
```

[tictactoe.cpp](tictactoe/tictactoe.cpp) holds the rules in a `TicTacToe` class (eight lines to
check after each move) and registers two actions, `play(index)` and `new_game()`. A click on a
taken cell is simply ignored by the host.

## Step 4: the color palette

Here the host does almost nothing: it keeps three numbers, the red, green and blue components set
by three `Slider`, and writes the code of the color (`"#3a7bd5"`). Everything else is computed by
[palette.layout](palette/palette.layout), with the color functions of the language:

```
$base = rgb($red, $green, $blue);
$complement = rgb(255 - $red, 255 - $green, 255 - $blue);

Swatch { fill: darken($base, 20%); caption: "-20%"; }
Swatch { fill: mix($base, #ffffff, 25%); caption: "white 25%"; }
```

and each caption is written in black or white, whichever reads best on its swatch:
`color: contrast($fill);`.

## Going further

- `docs/language.md`: the reference of the language (types, properties, styles, components).
- `sources/binaries/sle-examples/`: one small host per feature (dialogs, context menus, tooltips,
  several windows, a widget type of the host…).
- `examples/`: larger layouts, rendered to SVG by `sle-viewer`.
