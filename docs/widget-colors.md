# Default style sheet of the engine: proposal

Proposal, not implemented. Since 07/12, there is no default style sheet nor `Engine::style()` any
more: the values of the types are their fallbacks (`language.md`, § 10). Three levels give its
appearance to a widget:

| Level | Content | In CSS and Bootstrap |
|---|---|---|
| **theme** | named values: computed colors, fonts, icons (`language.md`, § 11). It says nothing of a widget. | variables `--bs-*` |
| **default style sheet** | type styles of the engine, with their state blocks, used when no style is written; their values are names of the theme | style sheet of the browser |
| **styles of the author** | type styles, named styles, properties of a node | style sheet of the author |

Changing the theme changes the values, and all the widgets follow without a change of style.
Changing the default style sheet changes what each widget does with these values. This document
proposes the default style sheet, for the colors.

## 1. Rules

1. **The default style sheet is of a weaker origin than all that the author writes**, as the style
   sheet of a browser in CSS: a property written by the author (type style, named style, node)
   replaces the default one, and its values in the default states, property by property. Within
   what the author writes, nothing changes: the state wins (`language.md`, § 5.11).
2. **Each color that is drawn is a property.** Those that are missing are marked `// new` below.
3. **No name of the theme per widget**: there is no `combo-bg`, since `style Combo { … }` exists. Of
   the 338 names, the default style sheet uses 20.
4. **A widget with a default `background` also has a default `color`**, readable over it. The others
   inherit `color`.
5. **A default `:hover` does not write `color`** when the text does not change: it acts on the
   background and the border.

The first rule, property by property:

```
Button { color: amber; }                    // amber; background and border change when hovered

Button { background: red; }                           // red, and red when hovered

Button { background: red; :hover { color: white; } }  // the same, with a white text when hovered

style danger { background: red; :hover { background: darkred; } }
Button { use danger; }                                // dark red when hovered
```

In the last three cases, the border is the default one, gray, and changes when hovered: the author
has not written `border`. Conversely, `Button { border: 1dpx red; }` keeps a red border when
hovered, and its background still changes.

Unlike a browser, which drops its whole native appearance as soon as the author writes `background`
or `border`, only the written property loses its default (cases of `docs/button.html`).

## 2. The default style sheet

The code of this section is the complete proposal, for the colors. A widget that is not in it has no
default color.

### Root

The root has the color `text-body`, inherited. The window of `Engine::run()` has the background
`bg-body`: it is not a node, so it has no property; a root with a `background` covers it.

### `Row`, `Column`, `Stack`, `Grid`, `Spacer`, `Label`, `Icon`

No default: no background, no border, inherited `color`. A panel is a style of the author:

```
style panel {
    background: bg-body-tertiary;
    border: 1dpx border-color;
}
```

A `border` written without a color takes `border-color`, instead of the inherited `color`.

### `Button`

```
style Button {
    background: btn-secondary-bg;
    border: 1dpx btn-secondary-border-color;
    color: btn-secondary-color;
    :hover {
        background: btn-secondary-hover-bg;
        border: 1dpx btn-secondary-hover-border-color;
    }
    :pressed {
        background: btn-secondary-active-bg;
        border: 1dpx btn-secondary-active-border-color;
    }
}
```

With any of the eight colors, `btn-*-hover-color` and `btn-*-active-color` equal `btn-*-color` in
practice: rule 5.

### `Combo`

```
style Combo {
    background: bg-body;                        // new
    border: 1dpx border-color;                  // new
    color: text-body;
    arrow-color: text-body-secondary;           // new
    list-background: bg-body;                   // new
    list-border: 1dpx border-color;             // new
    highlight-background: bg-body-secondary;    // new: item under the pointer
    highlight-color: text-body;                 // new
    selected-background: bg-primary;            // new: chosen item
    selected-color: text-bg-primary;            // new
    :hover { arrow-color: text-body; }
    :open { border: 1dpx border-primary; }      // new state
}
```

The items are not nodes: they cannot have a `:hover`, hence `highlight-*` and `selected-*`. The
chosen item keeps `selected-*` under the pointer. The other items have the `color` of the node.

### `TextEdit`

```
style TextEdit {
    background: bg-body;                             // new
    border: 1dpx border-color;                       // new
    color: text-body;                                // text and caret
    selection-background: border-primary-subtle;     // new
    thumb-color: text-body-tertiary;                 // new, as in Scroll
    thumb-highlight-color: text-body-secondary;      // new
    :focus { border: 1dpx border-primary; }          // new state
}
```

`border-primary-subtle` replaces the accent color at 35%, which a name cannot express.

### `Slider`

```
style Slider {
    background: bg-body;                    // new
    border: 1dpx border-color;              // new
    color: text-body;                       // value
    arrow-color: text-body-secondary;       // new: triangles
    :hover { arrow-color: text-body; }
    :pressed { border: 1dpx border-primary; }
}
```

`:pressed` lasts until the end of the drag: no new state is needed.

### `Toggle`

```
style Toggle {
    box-background: bg-body;                // new
    box-border: 1dpx border-color;          // new
    mark-color: text-bg-primary;            // new: mark, not drawn today
    :checked {                              // new state
        box-background: bg-primary;
        box-border: 1dpx border-primary;
    }
}
```

The text inherits `color`. The name `background` would be that of the whole node, text included.

### `Scroll`

```
style Scroll {
    thumb-color: text-body-tertiary;             // new
    thumb-highlight-color: text-body-secondary;  // new: under the pointer, or dragged
}
```

### `Separator`, `Splitter`

```
style Separator { color: border-color; }

style Splitter {
    color: border-color;
    :hover { color: border-primary; }       // lasts until the end of the drag
}
```

### `Dialog`

```
style Dialog {
    background: bg-body;
    border: 1dpx border-color;
    color: text-body;
    title-background: bg-body-secondary;
    title-color: text-body-emphasis;        // new
    title-border: 1dpx border-color;        // new: line under the title bar
    close-color: text-body-secondary;       // new: cross
}
```

Without a default `color`, a `Dialog` written in a `bg-primary` panel would have the text of this
panel over `bg-body`.

### `Overlay`

```
style Overlay { background: rgb(0, 0, 0, 0.85); }
```

It is the only default that is not a name: no name of the theme has this opacity. Bootstrap has
50%, enough under the opaque panel of a modal; 85% keeps readable a text written in the `Overlay`
without a background.

## 3. What the engine lacks

| Widget | Properties | States |
|---|---|---|
| `Combo` | `background`, `border`, `arrow-color`, `list-background`, `list-border`, `highlight-background`, `highlight-color`, `selected-background`, `selected-color` | `:open` |
| `TextEdit` | `background`, `border`, `selection-background`, `thumb-color`, `thumb-highlight-color` | `:focus` |
| `Slider` | `background`, `border`, `arrow-color` | |
| `Toggle` | `box-background`, `box-border`, `mark-color` | `:checked` |
| `Scroll` | `thumb-color`, `thumb-highlight-color` | |
| `Dialog` | `title-color`, `title-border`, `close-color` | |

`border` stands for its four sides too; `rounding` comes with it, instead of the fixed rounding of
these controls. A disabled node, a placeholder and the keyboard focus of the other controls are not
covered: the engine does not have them.

Steps, each one useful alone:

1. default style sheet for the existing properties: `Button`, `Dialog`, `Separator`, `Splitter`,
   `Overlay`, root, color of a border, with the origin of rule 1; default theme
   `CreateTheme({}, ColorMode::Dark)`;
2. `background` and `border` of `Combo`, `TextEdit` and `Slider`;
3. colors of the parts;
4. states `:focus`, `:checked`, `:open`.

Until its step, a color without a property keeps its current name of the theme.

## 4. Points to decide

Decided:

- the default `Button` is `btn-secondary-*`;
- what the author writes wins over the default states, as in CSS (first rule).

Open:

1. **Names of the parts**: `arrow-color`, `highlight-*`, `selected-*`, `thumb-*`, `box-*`, `mark-*`,
   `close-*`, like `title-background`.
2. **`title-background`**: `bg-body-secondary`, like a popover of Bootstrap, or none, like a modal.
3. **Names of the theme**: keep the 338, or remove the duplicates of a class (`primary-hover`,
   `body-bg`…) and the old names of the engine.
4. **Back to the default**: a value `default`, which cancels what the author wrote for a property,
   so that the value of the default style sheet comes back, with its states. Written in `:hover`,
   it gives back only the default value of `:hover`. For `color`, the default value of the widget,
   or the inherited color if it has none. `default` would become reserved: no color or style of this
   name.

   ```
   Button {
       use danger;
       border: default;    // border of the default style sheet, :hover and :pressed included
   }
   ```

5. **Without the default style sheet**: a way to ignore it for a node, without touching the theme,
   as `appearance: none` in CSS. Different from `default`; maybe not needed.
6. **Default style sheet given by the host**: a `.layout` file that replaces or completes the one of
   the engine, as `engine.theme(…)` replaces the theme. No opinion yet.

## 4 bis. Trial

`Engine::style(text)`, provisional, gives a default style sheet to the engine: type styles only,
checked against the theme, with the origin of rule 1. Without a call, there is none, and nothing
changes. `sle-example-style` edits it on the left and shows widgets without style on the right, with
a minimal sheet for `Row`, `Column` and `Button`.

## 5. Contrasts

Computed with the rules of `CreateTheme`, from the least to the most contrasted of the six themes of
`sle-example-theme`. 4.5 is the minimum for a text, 3 for the shape of a control (WCAG).

| Pair | Dark | Light | Conclusion |
|---|---|---|---|
| `btn-secondary-color` on `btn-secondary-bg` | 4.6 – 5.1 | 4.6 – 5.1 | readable |
| `btn-secondary-bg` on `bg-body` | 3.1 – 3.8 | 4.6 – 5.1 | visible |
| `bg-body-tertiary` on `bg-body` | 1.13 – 1.16 | 1.04 – 1.10 | too weak for `highlight-background` |
| `bg-body-secondary` on `bg-body` | 1.32 – 1.35 | 1.18 – 1.23 | `highlight-background` |
| `border-color` on `bg-body` | 1.84 – 1.87 | 1.30 – 1.37 | discreet, as in Bootstrap; too weak for a thumb |
| `text-body-tertiary` on `bg-body` | 3.9 – 4.3 | 3.1 – 3.4 | `thumb-color` |
| `text-body-secondary` on `bg-body` | 6.9 – 8.1 | 6.6 – 7.9 | `arrow-color`, `close-color` |
| `text-body` on `border-primary-subtle` | 6.1 – 9.9 | 8.6 – 9.7 | `selection-background`: readable text |
| `border-primary-subtle` on `bg-body` | 1.4 – 2.0 | 1.7 – 1.9 | `selection-background`: visible |
| `bg-primary-subtle` on `bg-body` | 1.06 – 1.21 | 1.28 – 1.37 | too weak for `selection-background` |
| `bg-primary` on `bg-body` | 2.3 – 4.5 | 3.6 – 7.8 | Graphite is too dark for the dark mode |

## 6. Review by Codex

First review, about the first version of this document, by drawn parts.

| Remark | Kept |
|---|---|
| `btn-secondary-*` for `Button` | yes |
| thumb: `border-color` too weak, `text-body-secondary` | partly: `text-body-tertiary`, then `text-body-secondary` |
| `title-background`: `bg-body-secondary` | yes |
| item under the pointer: `bg-body-tertiary` | no, too weak |
| own text color for the chosen item | yes, `selected-color` |
| `Slider`: no background | no, same appearance as the other controls |
| `background` and `border` for `Toggle` | no, `box-background` and `box-border`: not those of the node |
| `color` of a `Scroll` for its thumb | no, its content inherits it: `thumb-color` |
| hover computed from a background written alone | no, it fails on a transparent background |
| keyboard focus and disabled state of all the controls | later |

Second review, about the hover of `docs/button.html` and the rule of origin:

| Remark | Kept |
|---|---|
| a written property drops the default states of this property only, `border` as `background` | yes, rule 1 |
| a background written only in `:hover` replaces only the hover | yes, follows from rule 1 |
| a red background keeps a gray border that changes when hovered | accepted: the author also writes `border` |
| back to the default: a keyword value, not `initial`, `unset` or `revert`, whose meanings differ in CSS | yes, point 4 |
| `border` expands into its four sides before the cascade; `border-left` touches only its side | yes, section 3 |
