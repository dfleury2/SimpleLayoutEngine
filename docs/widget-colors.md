# Colors of the widgets: what is done, what is proposed

Working document. `language.md` is the reference of what exists: colors of the engine (§ 11.2),
fallbacks (§ 10), state blocks (§ 5.11). This document lists the colors that a layout cannot change
yet, and proposes a property for each of them.

The first version proposed a default style sheet, over a theme of 338 names taken from Bootstrap.
Both are dropped; what remains of it is the list of the missing properties.

## 1. What has replaced the first proposal

| First proposal | Today |
|---|---|
| theme of 338 names (`btn-secondary-bg`, `bg-body`…) | six colors named by their role: `background`, `foreground`, `control`, `border`, `primary`, `muted`; any other color is a value or a variable |
| default style sheet, with an origin weaker than the author | fallback of each property of each type, written in the engine |
| default `:hover` and `:pressed` of a `Button` | none: the author writes them, and the state always wins |
| value `default`, to cancel what the author wrote | none; not needed without default states |
| style sheet given by the host (`Engine::style()`) | a `.layout` file of type styles, imported by the layouts |
| states `:checked` and `:focus` | done, `:focus` for `TextEdit` only |
| state `:open` of a `Combo` | not done |

Two rules of the first version are kept:

1. **Each color that is drawn should be a property.** Those that are missing are in section 3.
2. **No color name per widget**: there is no `combo-background`, since `style Combo { … }` exists.

## 2. Colors of each widget

"Fixed" is a color of the engine that no property changes: only another `ThemeOptions` does.

| Widget | Changed by its properties | Fixed |
|---|---|---|
| `Row`, `Column`, `Stack`, `Grid`, `Tree` | `background`, `border` | |
| `Label`, `Icon`, `Separator` | `color` | |
| `Overlay` | `background` (the veil) | |
| `Button` | `background`, `border`, `color` | |
| `TextEdit` | `background`, `border`, `color` (text and caret); with the focus, `border` in `:focus` | selection `primary` at 35%, `placeholder` `muted`, scroll bars |
| `Combo` | `border` (field and list), `color` | background of the field and of the list `control`, arrow `muted`, item under the pointer `border`, chosen item `border` at 50% |
| `Slider` | `border`, `color` (value) | triangles `muted`; no background |
| `Toggle` | `color` (text; frame of the unchecked box, at 40%), `box-color` (checked box) | |
| `Scroll` | `background`, `border` | thumb of the bars `border`, `muted` under the pointer or dragged |
| `Splitter` | `color`; under the pointer, `color` in a state block | |
| `Tabs` | `background`, `border` | line under the bar `border` |
| `Tab` | `background`, `border`, `color`; mark of the chosen tab, replaced by a `border` in `:checked` | |
| `TreeItem` | `background`, `border`, `color`; selection, replaced by a `background` in `:checked` | arrow `muted` |
| `Dialog` | `background`, `border`, `color` (title included), `title-background`; line under the title bar, that of `border-top` | cross `muted` |
| `ContextMenu` | `background`, `border`, `color` | |
| `Menu`, `MenuItem` | `background`, `color`; highlighted row, replaced by a `background` in `:hover` | shortcut and chevron `muted` |
| `Tooltip` | `background`, `border`, `color` | |

## 3. What the engine lacks

Proposal, not implemented. The fallback of each property is the color drawn today, so nothing
changes for a layout that does not write it.

| Widget | Property | Fallback |
|---|---|---|
| `Combo` | `background`: field | `control` |
| | `list-background`, `list-border` | `control`, `1dpx border` |
| | `arrow-color` | `muted` |
| | `highlight-background`, `highlight-color`: item under the pointer | `border`, `color` of the node |
| | `selected-background`, `selected-color`: chosen item | `border` at 50%, `color` of the node |
| `TextEdit` | `selection-background` | `primary` at 35% |
| | `placeholder-color` | `muted` |
| `Slider` | `background` | transparent |
| | `arrow-color`: triangles | `muted` |
| `Scroll`, `TextEdit` | `thumb-color`, `thumb-highlight-color` | `border`, `muted` |
| `Dialog` | `title-color`, `close-color` | `color` of the node, `muted` |
| `Tabs` | color of the line under the bar | `border` |
| `TreeItem` | `arrow-color` | `muted` |
| `Menu`, `MenuItem` | color of the shortcut and of the chevron | `muted` |

- The items of a `Combo` are not nodes: they cannot have a `:hover`, hence `highlight-*` and
  `selected-*`.
- The `background` of a `Toggle` would be that of the whole node, text included, hence `box-color`.
- The `color` of a `Scroll` is inherited by its content: it cannot be that of its thumb.
- `border` stands for its four sides too.

The state `:open` of a `Combo`, true while its list is open, would change its `border` or its
`arrow-color`.

## 4. Steps

Each one is useful alone:

1. [x] colors of the engine and fallbacks; `background` and `border` of `Button`, `Dialog`,
   `Overlay`; `color` of `Separator` and `Splitter`;
2. [x] `border` and `rounding` of `Combo`, `Slider` and `TextEdit`;
3. [x] states `:checked`, `:focus` and `:disabled`;
4. [x] `background` and `placeholder` of `TextEdit`, `box-color` of `Toggle`;
5. [ ] `background` of `Combo` and `Slider`;
6. [ ] colors of the parts (section 3);
7. [ ] state `:open` of `Combo`.

## 5. Points to decide

1. **Names of the parts**: `arrow-color`, `highlight-*`, `selected-*`, `thumb-*`, `close-color`, like
   `title-background` and `box-color`; names for the line of a `Tabs` and the shortcut of a
   `MenuItem`.
2. **Number of properties**: all those of section 3, or only those that a real layout needs.
3. **`:focus` of the other controls**: with the keyboard navigation (`language.md`, § 16).
