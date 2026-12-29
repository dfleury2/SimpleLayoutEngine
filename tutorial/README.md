# SimpleLayout tutorial

Small desktop applications, written with SimpleLayout to show how little a host has to do:

| Application | What it shows |
|---|---|
| [calculator](calculator/) | a whole window in a `.layout`, one action, `Engine::run()` |
| [minesweeper](minesweeper/) | board from the data (`Grid`, `for`), right click, `run_loop()` |
| [tictactoe](tictactoe/) | the shortest host: nine cells from the data, two actions |
| [palette](palette/) | colors computed by the layout (`lighten`, `darken`, `mix`, `contrast`) |
| [flex](flex/) | `Row`, `Column` and flex: the effect of each value, live |
| [todo](todo/) | a list to edit: component with events, `Tabs`, context menu, confirmation |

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

## Step 5: Row, Column and flex

A playground to see what each property does: three items, A, B and C, in a `Row` or a `Column`, and
a control for each value. The line above the preview is the container as it would be written in a
`.layout`; each item shows its own `flex`: grow, shrink, basis.

A container has two axes. A `Row` places its children along the horizontal one, a `Column` along
the vertical one: this is the **main axis**, the other one is the **cross axis**.

| Property | Written on | Effect |
|---|---|---|
| `gap` | container | space between two children |
| `justify` | container | place of the free space on the main axis |
| `align` | container | place of the children on the cross axis; `stretch` fills it |
| `flex-basis` | child | size on the main axis before the two next ones; `auto`: its content |
| `flex-grow` | child | share of the free space |
| `flex-shrink` | child | share of the reduction when space is short |
| `padding` | both | space inside the node, between its edge and its content |
| `margin` | child | space outside the node, on its four sides; added to `gap` |

`flex: 1 1 0;` writes the three flex properties at once: grow, shrink, basis. Without it, a child is
`0 0 auto`: it keeps the size of its content. Things to try, each one from "Reset":

1. **Free space**: click on each value of `justify`, then of `align`. Change the type to `column`:
   the same values act on the other axis.
2. **Pushing to the end**: set the grow of B to 1. B takes all the free space, C goes to the end,
   and `justify` has no effect any more: there is no free space left.
3. **Sharing the rest**: set the three grow to 1. The items do not have the same size: each one
   adds the same share to the size of its content.
4. **Equal shares**: uncheck the three "auto" and set the basis to 0, still with a grow of 1. The
   items now have the same size (`flex: 1 1 0;`). With a grow of 2, B is twice as large as A.
5. **Not enough space**: uncheck "auto" for A and B, set their basis to 200, and reduce the size of
   the container to 50%. The items overflow: unlike CSS, a node does not shrink by default. Set the
   shrink of A to 1: it gives way alone, and all fits again.
6. **Space inside, space outside**: change the padding of B: its colored box grows around the text.
   Reset, then change its margin: the box keeps its size and the others move away. The gap between
   A and B is then `gap` plus the margin of B, and two margins side by side add up.
7. **Padding of the container**: the items leave its edges, on the four sides. Unlike `gap`, which
   is only between the items.

In [flex.layout](flex/flex.layout), the preview is a real container, whose properties come from the
data like any other value; a keyword such as `center` is a string of the data:

```
Row {
    width: ($size * 1%);
    padding: ($padding * 1px);
    gap: ($gap * 1px);
    justify: $justify;
    align: $align;
    ...
}
```

[flex.cpp](flex/flex.cpp) only keeps these values, changed by a few generic actions
(`set_text(name, value)`, `set_item(index, name, value)`…). It computes no position.

## Step 6: the to-do list

The first application of the tutorial whose data grow: tasks are added, ticked, moved and deleted.
It shows how to split the work between the layout, its components and the host.

**The host owns the data, the layout asks.** A `Toggle` does not tick itself: it shows
`$task.done`, and a click only calls the host, which changes its list and gives it back. The same
for the text being typed:

```
TextEdit { value: $new_text; on change: set_new_text($value); on submit: add_task(); }
Button { text: "Add"; enabled: $new_text != ""; on click: add_task(); }
```

This is how the host can empty the field once the task is added, by the button or by Enter
(`submit`). After Enter, the field keeps the focus: the next task can be typed at once.

**A component tells what happens, not what to do.** `TaskRow` does not know the actions of the
host, nor its own index. It declares events, and runs them with `trigger`:

```
component TaskRow($task, …, event toggle, event move, event remove) {
    ...
    Toggle { value: $task.done; on change: trigger toggle($value); ... }
    Button { text: "×"; on click: trigger remove(); ... }
}
```

The place where it is written, in the `for`, knows the index, and connects the events to the
actions. In each handler, `$value` is what `trigger` has passed:

```
for $task, $index in $tasks {
    if ($task.done ? $show_done : $show_active) {
        TaskRow {
            task: $task;
            on toggle: set_done($index, $value);
            on move: move_task($index, $value);
            on remove: remove_task($index);
            ...
        }
    }
}
```

The button and the context menu (right click on a task) thus delete in the same way, by one event.

**Filtering is drawing less.** The tabs All, Active and Done show the same `$tasks`, through one
component, `TaskList`. The `if` is inside the `for`, so `$index` is still the index in the list of
the host, even when some tasks are hidden. The chosen tab is kept by the engine, since `Tabs` has
no `value`: the host does not know that there is a filter.

**A confirmation is a boolean.** "Clear done" only sets `$confirm_clear`. The `Overlay` at the end
of the file is visible while it is true, and makes the rest of the window inert.

[todo.cpp](todo/todo.cpp) keeps the tasks in a `TodoList` class, which knows nothing about the
window. Each action changes it, then updates the data. To go on, two exercises: rename a task, from
its context menu, and save the list in a file.

## Going further

- `docs/language.md`: the reference of the language (types, properties, styles, components).
- `sources/binaries/sle-examples/`: one small host per feature (dialogs, context menus, tooltips,
  several windows, a widget type of the host…).
- `examples/`: larger layouts, rendered to SVG by `sle-viewer`.
