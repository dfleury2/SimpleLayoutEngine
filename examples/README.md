# SimpleLayout examples

`.layout` files that show the capabilities of the engine. Each one is rendered with the viewer; the
`<name>.json` file next to it, if it exists, is the data document (global scope).

| File | Shows | Render |
|---|---|---|
| `01-flex.layout` | `Row`, `Column`, `gap`, `grow`, `flex`, min / max bounds, `justify`, `align` | <img src="images/01-flex.svg" width="240" alt="01-flex"> |
| `02-box.layout` | `padding`, `margin`, background, borders (per side, in `px`), `rounding`, colors | <img src="images/02-box.svg" width="240" alt="02-box"> |
| `03-text.layout` | sizes, inherited `text-align`, `overflow`, `opacity`, interpolation | <img src="images/03-text.svg" width="240" alt="03-text"> |
| `04-components.layout` | components, parameters, `event` / `trigger`, named styles and type styles | <img src="images/04-components.svg" width="240" alt="04-components"> |
| `05-conditions.layout` | `if` / `else`, `cond ? a : b`, overridden properties, `visible`, `$x = $x ?? default` | <img src="images/05-conditions.svg" width="240" alt="05-conditions"> |
| `06-repeat.layout` | `for` with an index, `Grid`, nested loops, optional field (`??`) | <img src="images/06-repeat.svg" width="240" alt="06-repeat"> |
| `07-stack.layout` | `Stack`, `anchor`, `x` / `y`, stacking, `Separator` | <img src="images/07-stack.svg" width="240" alt="07-stack"> |
| `08-controls.layout` | `Button` (styles, icons, children), `Toggle`, `Combo`, `Slider`, `TextEdit` | <img src="images/08-controls.svg" width="240" alt="08-controls"> |
| `09-import.layout` | `import`, `NodeRef` (`Type #id;`), free order at file level | <img src="images/09-import.svg" width="240" alt="09-import"> |
| `10-player.layout` | complete screen: `zoom` set by the host, `Scroll`, repeated mixer | <img src="images/10-player.svg" width="240" alt="10-player"> |
| `11-scroll.layout` | `Scroll` vertical, horizontal and in both directions, `Splitter` | <img src="images/11-scroll.svg" width="240" alt="11-scroll"> |
| `12-markup.layout` | `markup`: tags in a text (`<b>`, named styles, `<style …>`), frames, baseline, lines, cut; `text-decoration` | <img src="images/12-markup.svg" width="240" alt="12-markup"> |

`shared/common.layout` is imported by `09-import` and `10-player`, and `shared/buttons.layout`
(appearances of a `Button`: `soft`, `accent`, `primary`, `teal`, `danger`, `ghost`) by it, by
`05-conditions` and by `08-controls`; they have no root and are not rendered on their own.

## Rendering

```
sle-viewer examples/10-player.layout -o player.svg
```

Options: `--size 800x600` (default 640x480, in px), `--scale`, `--font-zoom`, `--root id`, `--data
file.json`, `--strict` (also fails on warnings), `--dump` (computed rectangles).
`--no-embed-fonts` writes a small SVG, without the font. `sle-viewer --help` describes them all.

The CTest test `example-<name>` renders each example to SVG with `--strict` in
`build/sources/tests/examples/`. The renders of the table above, in [images/](images), are
written by the target `examples-images` (not built by default): build it after a change of the
drawing or of an example.

## Demo theme

The viewer and the player play the role of the host and register these symbols before loading
(`sources/binaries/sle-lib-demo/demo_theme.cpp`):

- **Fonts**: `ui` (Inter) and `mono` (JetBrains Mono), four faces each (regular, bold, italic,
  bold italic); default font `ui` 13. `--font family[:face]=file.ttf` adds a face (`regular` by
  default, `bold`, `italic`, `bold-italic` or `fallback`).
- **Colors of the engine** (`demo::colors()`, given to the constructor of `Engine`):
  `background`, `foreground` (default text color), `control`, `border`, `primary`, `muted`. The
  other colors are variables of [shared/colors.layout](shared/colors.layout), imported by the
  examples: `$text`, `$dim`, `$bg`, `$panel`, `$bar`, `$border_ctl`, `$amber`, `$amber_bg`,
  `$teal`, `$teal_bg`, `$red`, `$green`, `$blue`, `$violet`, `$white`, `$black`.
- **Icons**: `play`, `pause`, `stop`, `plus`, `minus`, `close`, `check`, `chevron`,
  `chevron-right`, `search`, `star`, `home`, `user`, `folder`, `music`, `bell`, `settings`.
- **Actions** (parameter types, checked on loading): `click()`, `play()`, `pause()`, `stop()`,
  `add()`, `select(integer)`, `choose(string)`, `open(string)`, `remove(integer)`,
  `toggle(boolean)`, `mute(integer)`, `search(string)`, `set(string, number)`. The player writes
  each call on the console. `--action name:types` adds one (`bool`, `int`, `number`, `string`,
  separated by commas; `name` alone: no parameter).

The top-level keys of the data document are declared as global names: a variable neither declared in
the files nor present in the data is an error on loading.
