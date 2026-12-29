# SimpleLayout — `.layout` layout language: specification

Specification of a text language describing the position, size, fonts and colors of the widgets of
a user interface, and of the expected behavior of the engine that displays it.

This document is the reference. [langage.md](langage.md) is its French mirror: same sections, same
code blocks, both updated in the same change.

This document does not depend on any programming language or graphics library: it must make it
possible to write an engine in C++, JavaScript, TypeScript, C, C#, Java, Rust… Its terms are the
names used by the C++ code, and the types of § 8 and § 12.2 are given for it. The choices
specific to the C++ implementation of this repository are in
[implementation-cpp.md](implementation-cpp.md).

Status: proposal, with a C++ prototype that implements it (SVG and ImGui outputs). Complete
example: [10-player.layout](../examples/10-player.layout).

## Contents

- [0. Vocabulary](#0-vocabulary)
- [1. Principles](#1-principles)
- [2. Example](#2-example)
- [3. Lexical structure](#3-lexical-structure)
- [4. Grammar](#4-grammar)
- [5. Structure of a file](#5-structure-of-a-file)
- [6. Values and expressions](#6-values-and-expressions)
- [7. Layout](#7-layout)
- [8. Widgets](#8-widgets)
- [9. Properties](#9-properties)
- [10. Fallbacks](#10-fallbacks)
- [11. Colors, fonts, icons and images](#11-colors-fonts-icons-and-images)
- [12. Events](#12-events)
- [13. Interface with the host](#13-interface-with-the-host)
- [14. Rendering model](#14-rendering-model)
- [15. Diagnostics](#15-diagnostics)
- [16. Decisions and open questions](#16-decisions-and-open-questions)

## 0. Vocabulary

| Term | Meaning |
|---|---|
| file | `.layout` source text, encoded in UTF-8 |
| engine | program that parses the files, computes the layout and draws |
| host | application that uses the engine: provides the data, receives the actions |
| data document | JSON model value provided by the host |
| engine colors | six colors given by the host when it creates the engine (§ 11.2) |
| output | destination of the drawing: interactive (window) or static (SVG, PDF, HTML…) |
| frame | one complete drawing pass of a part of the tree |

The words **must**, **must not** and **may** describe requirements on the engine.

## 1. Principles

- **Declarative.** A file describes a tree of widgets, their layout and their appearance. It
  contains no business logic: only basic arithmetic between parentheses, comparisons, simple
  conditions (§ 6.2) and four functions that compute a color (§ 11.1).
- **The hierarchy is given by braces.** Indentation has no meaning for parsing.
- **Data comes from the host.** The host passes a *global scope* (data document); the file reads
  from it the values to display (`$tempo`), including appearance settings that can change at run
  time (`$theme.header_zoom`). A single notation, `$`, for the values of the host and for those
  declared in the file (§ 5.10).
- **Interactions go back to the host.** A click or a value change calls an *action* written like a
  C function call (`chord_picker_open($i)`); the host associates a processing with each name.
- **The file never writes the data.** The global scope is only read; every change goes through an
  action, and the host applies it with its side effects.
- **Complex behavior stays in the host.** A specialized widget is provided by the host and
  registered as a type; the file only places and styles it.
- **Checks on loading.** Unknown types, properties, symbols, styles and actions are errors detected
  on loading, before any drawing. The names read from the global scope are only checked when
  drawing, except in strict mode: the host then gives its data on loading (§ 13.1).
- **Independent of the output.** The same file is drawn identically in all outputs (§ 14).

Prefixes:

| Prefix | Meaning | Example |
|---|---|---|
| `$` | variable: declared in the file, or read from the global scope | `$pad`, `$tempo` |
| `#` right after a type | identifier of the node | `Row #header {` |
| `#` in value position | hexadecimal color | `color: #f2a33a;` |

## 2. Example

```
import "styles.layout";

$pad = 12px;
$gap = 8px;

component CountIn($caption, $value) {
    Button {
        use transport;
        Row {
            gap: 5px;
            align: center;
            Icon {
                icon: metronome;
                size: 14px;
            }
            Column {
                Label {
                    text: $caption;
                    font: ui 9px;
                }
                Label {
                    text: $value;
                    font: mono bold 11px;
                }
            }
        }
        on click: count_in_next();
    }
}

Column #main {
    Row #header;            // NodeRef: defined below (§ 5.8)
    Row {
        grow: 1;
        Column #center {
            flex: 999 1 520px;
            padding: 10px $pad;
            gap: $gap;
            Grid {
                columns: 4;
                gap: $gap;
                cell-height: 86px;
                for $bar, $i in $bars {
                    BarCell {
                        index: $i;
                        on click: chord_picker_open($i);
                    }
                }
            }
            if $keyboard_open {
                Keyboard {
                    height: 84px;
                    on press: keyboard_note_on($value);
                }
            }
        }
        Mixer #mixer {
            flex: 1 1 240px;
            min-width: 220px;
            max-width: 270px;
        }
    }
}

Row #header {
    height: 47px;
    padding: 0 $pad;
    gap: $gap;
    align: center;          // children vertically centered in the row
    background: #202329;
    border-bottom: 1px border;
    Button {
        icon: play;
        use primary;
        on click: transport_play();
    }
    Label {
        text: "{$tempo} BPM";
        font: mono bold 11px;
    }
    Spacer {
        grow: 1;
    }
    CountIn {
        caption: "Count-in";
        value: $count_in_text;      // not declared here: read from the global scope (§ 5.10)
    }
}
```

By convention, one property per line; the grammar accepts several properties on a line, since each
one ends with `;`. `BarCell`, `Keyboard` and `Mixer` are widgets registered by the host (§ 13.5).

## 3. Lexical structure

### 3.1 Notation

The grammars of § 3 and 4 use the W3C EBNF notation: `a b` sequence, `a | b` alternative, `a?`
optional, `a*` zero or more, `a+` one or more, `'x'` literal text, `[a-z]` character class, `[^x]`
any character except `x`, `/* … */` comment.

### 3.2 Tokens

The text is split into tokens; whitespace and comments separate them and are ignored.

```ebnf
Space     ::= ' ' | '\t' | '\r' | '\n'
Comment   ::= '//' [^\n]*

Keyword   ::= 'import' | 'style' | 'use' | 'component' | 'if' | 'else' | 'for' | 'in' | 'on'
            | 'event' | 'trigger' | 'true' | 'false' | 'null' | 'rgb' | 'lighten' | 'darken'
            | 'mix' | 'contrast'
TypeName  ::= [A-Z] [A-Za-z0-9_]*
Name      ::= [a-z_] [A-Za-z0-9_-]*             /* except keywords */
Variable  ::= '$' [a-z_] [A-Za-z0-9_]*           /* local or of the global scope (§ 5.10) */
Hash      ::= '#' [A-Za-z0-9_-]+
Number    ::= '-'? [0-9]+ ('.' [0-9]+)? Unit?
Unit      ::= 'px' | 'dpx' | '%' | 'em'
String    ::= '"' (StrChar | Escape)* '"'
StrChar   ::= [^"\\\n]
Escape    ::= '\\' ('"' | '\\' | 'n')
Punct     ::= '{' | '}' | '(' | ')' | '[' | ']' | ';' | ':' | ',' | '.' | '='
            | '+' | '-' | '*' | '/' | '!' | '==' | '!=' | '<' | '<=' | '>' | '>='
            | '&&' | '||' | '??' | '?'
```

Splitting rules:

1. **Longest token**: at each position, the longest token wins (`<=` and not `<` then `=`;
   `min-width` is a single `Name`).
2. **Keywords**: a `Name` equal to a keyword is that keyword. A keyword therefore cannot be used as
   the name of a property, symbol, style or action.
3. **Comments**: `//` starts a comment up to the end of the line, at the start or in the middle of
   a line, except inside a string. There are no `/* … */` comments.
4. **Minus sign**: a `-` immediately followed by a digit is part of a `Number`, except between
   parentheses when the previous token is an operand (`Number`, `String`, `Hash`, `Variable`,
   `Name`, `true`, `false`, `null`, `)` or `]`): it is then the minus operator. Outside parentheses,
   `0 -3` is therefore a list of two numbers; between parentheses, `($a -3)` is a subtraction.
5. **`#`**: the `Hash` token is interpreted by the syntax according to its place (§ 4.2).
6. A character that does not start any token is a syntax error.

The names of actions and events do not contain `-` (checked after parsing).

### 3.3 Strings and interpolation

In a string, `{` … `}` contains an expression (rule `Inner` of § 4.1, arithmetic allowed) whose
value is inserted as text; `{{` and `}}` give literal braces. A lone unclosed brace is a syntax
error. The content of the string is parsed after it has been split, with the same lexical rules. An
array or an object of the data has no text: nothing is inserted, with a warning.

## 4. Grammar

### 4.1 Syntax

```ebnf
Document   ::= Statement*
Statement  ::= Import | Declaration | Style | Component | Node

Import     ::= 'import' String ';'
Declaration ::= Variable '=' ValueList ';'
Style      ::= 'style' (Name | TypeName) '{' StyleItem* '}'
StyleItem  ::= Use | Property | StateBlock
StateBlock ::= ':' Name '{' (Use | Property)* '}'
Component  ::= 'component' TypeName '(' (Param (',' Param)*)? ')' Block
Param      ::= Variable | 'event' Name

Node       ::= TypeName NodeId? Block
NodeRef    ::= TypeName NodeId ';'
NodeId     ::= Hash
Block      ::= '{' Member* '}'
Member     ::= Use | Property | StateBlock | Handler | Declaration | If | For | NodeRef | Node
Use        ::= 'use' ValueList ';'
Property   ::= Name ':' Layer (',' Layer)* ';'
Layer      ::= ValueList ('/' ValueList)?
Handler    ::= 'on' Name ':' (Trigger | Call) ';'
Trigger    ::= 'trigger' Name Args
Call       ::= Name Args
Args       ::= '(' (Expr (',' Expr)*)? ')'
If         ::= 'if' Expr Block ('else' (If | Block))?
For        ::= 'for' Variable (',' Variable)? 'in' Expr Block
ValueList  ::= Expr+

/* Outside parentheses: comparisons and logic, without arithmetic */
Expr       ::= Or ('??' Or)*
Or         ::= And ('||' And)*
And        ::= Compare ('&&' Compare)*
Compare    ::= Unary (CmpOp Unary)?
Unary      ::= '!' Unary | Primary
Primary    ::= Literal | ImageFile | Ref | Name | '(' Inner ')'
Literal    ::= Number | String | Color | 'true' | 'false' | 'null'
Color      ::= Hash | 'rgb' '(' Inner ',' Inner ',' Inner (',' Inner)? ')'
             | ('lighten' | 'darken') '(' Inner ',' Inner ')'
             | 'mix' '(' Inner ',' Inner ',' Inner ')' | 'contrast' '(' Inner ')'
ImageFile  ::= 'image' '(' String ')'
Ref        ::= Variable Access*
Access     ::= '.' (Name | TypeName | Keyword) | '[' Expr ']'

/* Between parentheses: arithmetic and conditional expression in addition */
Inner      ::= InCoalesce ('?' Inner ':' Inner)?
InCoalesce ::= InOr ('??' InOr)*
InOr       ::= InAnd ('||' InAnd)*
InAnd      ::= InCompare ('&&' InCompare)*
InCompare  ::= Sum (CmpOp Sum)?
Sum        ::= Product (('+' | '-') Product)*
Product    ::= InUnary (('*' | '/') InUnary)*
InUnary    ::= ('!' | '-') InUnary | Primary
CmpOp      ::= '==' | '!=' | '<' | '<=' | '>' | '>='
```

### 4.2 Disambiguation

The grammar is decided with at most three tokens of lookahead; it suits a recursive descent parser
as well as a PEG parser or a generator (ANTLR…). An implementation must accept exactly this
language, whatever its technique.

- `Member` and `Statement` are chosen on their first tokens: `Name ':'` → `Property`; `':'` →
  `StateBlock`; `use` → `Use`; `style` (at file level) → `Style`; `on` → `Handler`; `Variable` →
  `Declaration`; `if`, `for`; `TypeName Hash ';'` → `NodeRef`; `TypeName Hash? '{'` → `Node`.
- `ValueList` stops at `;`, `,` or `/`, which cannot start an expression. Lists separated by commas
  are only allowed in the `background-*` properties that go with an image, and with `/`, in
  `background` (§ 9.3); on any other property, they are an error. Outside parentheses, `/` is
  therefore not a division.
- `Hash` after a `TypeName` is a `NodeId`: it must then have the form `'#' [a-z_] [A-Za-z0-9_-]*`.
  In value position, it is a `Color`: exactly 6 or 8 hexadecimal digits. Otherwise, it is an error.
  Thus `Button #add {` is an identifier and `color: #add;` an invalid color (3 digits).
- `Name` in value position is a **symbol**; in `Call`, `Trigger` and `Param`, the name of an action
  or an event.
- `image` is not a keyword: it is also the name of a property (§ 9.22). In value position, `image`
  directly followed by `(` starts an `ImageFile`; otherwise it is a `Name`.
- After the `.` of an `Access`, a keyword is a field name: `$face.style` reads the key `style`.

## 5. Structure of a file

### 5.1 Node

```
Type #name {
    property: value ... ;
    on event: action(arguments);
    Child {
        ...
    }
}
```

The identifier `#name` is optional. It lets the host draw a part of the tree (§ 13.1), it is used by
the `NodeRef` (§ 5.8) and to locate diagnostics. A node without an identifier receives one, derived
from its type and its rank among its siblings. Two siblings must not have the same identifier.

The **path** of a node is the sequence of identifiers from the root, separated by `/`
(`main/center/grid/2`); in a repetition, it contains the index of the iteration (§ 5.6). It
identifies a widget from frame to frame (transient state, § 13.4) and in events.

### 5.2 Declarations

```
$pad = 12px;
$accent = rgb(242, 165, 65);
$caption_font = ui 9px;
$header_zoom = $header_zoom ?? 1.2;
```

`$name = value;` declares a variable in the current scope (§ 5.10). The value may use literals,
other variables and arithmetic (§ 6.2). A declaration never modifies an outer scope or the global
scope: it creates or hides a local name. Variables are evaluated again on every frame and keep
nothing from frame to frame: what must last is in the data of the host.

In the right-hand side, the declared name refers to its previous value: that of the same block if
it is already declared there, otherwise the outer one. At file level,
`$header_zoom = $header_zoom ?? 1.2;` reads `header_zoom` from the global scope and takes 1.2 if it
is absent: the setting can still be changed by the host, with its default value in the file.

### 5.3 Styles

```
style small {
    height: 20px;
    rounding: 5px;
    padding: 0 7px;
    font: ui 10px;
    icon-size: 12px;
}
style accent {
    use small;
    background: primary;
    color: #ffffff;
}
style Label {
    font: ui 11px;
}

Button #play {
    use accent ($wide ? large : null);
    text: "Play";
    if $compact {
        use small;
    }
}
```

- `style name { … }` (lowercase): **named style**, a set of properties applied by `use name;`. It
  is not bound to any type: its properties, and those of the styles it uses, are checked on each
  node that uses it (`icon-size` applied to a `Label` is an error on loading).
- `style Type { … }` (name of a builtin type): **type style**, the default style of all the nodes of
  that type. An unknown type, a component, or a property unknown to that type, is an error on
  loading.
- The body of a style only contains `use`, properties and state blocks (§ 5.11). A node, a
  `NodeRef`, an `if`, a `for`, a handler or a declaration in it is a syntax error.
- `use a b;` applies named styles, in order, in a node, a component instance, an `if` or a style; it
  is equivalent to `use a; use b;`. Its values are written like those of a property: style name,
  `($c ? a : b)`, variable (symbol, string or list). `null` applies no style. The `use` of a style
  see the same scopes as its properties (§ 5.10).
- **A block is applied from top to bottom, the last one written wins**, property by property,
  between `use`, properties and active `if`:

  ```
  Row { use dense; gap: 8px; }              // 8px
  Row { gap: 8px; use dense; }              // gap of dense
  Row { if $c { gap: 4px; } gap: 8px; }     // 8px
  ```

- The type style is applied before the block of the node. The block of a component instance is
  applied after that of the root of the component.
- A **shorthand** stands for the properties it covers, written in its place: `font` for `font-name`,
  `font-weight`, `font-style` and `font-size` (§ 9.17), `margin`, `padding` and `border` for their
  sides, `background` for the `background-*` (§ 9.3), `flex` for `flex-grow`, `flex-shrink` and
  `flex-basis`, `grow: N` for `flex: N 0 auto`. `padding-left: 4px; padding: 16px;` gives 16px on
  the left; `flex: 1 1 120px; flex-shrink: 10;` is the same as `flex: 1 10 120px;`, and
  `flex-shrink: 10; grow: 1;` as `flex: 1 0 auto;`.
- A written style name, even in a branch not taken, is checked on loading: an unknown style, a
  property that is not applicable and styles that use each other in a loop are errors, as is a
  written value that is neither a name nor `null`. A name that comes from a variable is checked when
  drawing: the style or property at fault is ignored, with a warning.
- A named style is also applied to a part of a text by a tag of the same name (§ 9.28).

### 5.4 Components

```
component CaptionCombo($caption, $items, $index, event change) {
    Column {
        Label {
            text: $caption;
        }
        Combo {
            items: $items;
            value: $index;
            on change: trigger change($value);
        }
    }
}

CaptionCombo #key {
    caption: "Key";
    items: $keys;
    index: $key;
    on change: key_set($value);
}
```

A component is a parameterized subtree written in a file, instantiated like a type. Its body
contains exactly one root node.

- The properties of the instance that have the name of a parameter (without `$`) give it its value;
  a missing parameter is `null`. The other properties (`grow`, `width`…) apply to the root of the
  component.
- A parameter `event name` declares an event of the component. In the body, `trigger name(value)`
  runs the handler `on name` that the instance gave it, with `$value` equal to the passed value.
  Without a handler on the instance, `trigger` has no effect. `trigger` passes at most one value; a
  second one is an error on loading.
- `trigger` is only allowed in a component, on one of its `event` parameters. The word `trigger`
  separates events from actions: a component may declare `event change` even if an action `change`
  exists.
- An instance may only set handlers on its `event` parameters and on the events of the root of the
  component.
- The instance produces the same tree as if the body were written in its place, the parameters
  having the values given by the instance. These values are evaluated in the scope of the instance,
  the body in that of the component (§ 5.10, rule 2): it is therefore not a textual copy. An
  implementation may instantiate on loading or when drawing.

A component may instantiate others, and itself in the content of its root: a tree of the data, of
any depth, is drawn by a component that instantiates itself for each child (§ 8.25). The data stops
the recursion: a `for` on an empty array, an `if`. A component that is its own root, directly or
through the roots of other components, is an error on loading. Beyond 100 nested instances, an
instance is not drawn, with a warning.

### 5.5 Conditions

```
if $keyboard_open {
    Keyboard {
        height: 84px;
    }
} else if $compact {
    Label {
        text: "…";
    }
} else {
    Button {
        text: "Show keyboard";
    }
}
```

An `if` placed in a node may also contain properties and `use`, which override what is written
before it in the node (§ 5.3):

```
Button {
    background: control;
    if $loop {
        use accent;
    }
}
```

An `if` has no scope: its variables are created in the one where it is written (§ 5.10).

False values: `null`, `false`, `0`, `""`; all the others are true.

### 5.6 Repetitions

```
for $bar, $i in $bars {
    BarCell {
        index: $i;
    }
}
```

Traverses an array; `$i` (optional) is the index, starting at 0. A value that is not an array
produces no iteration (warning). The index of the iteration is added to the path of the produced
nodes: repeated widgets remain distinct.

The state kept by the engine (text being edited, press, scroll position, open item of a `Tree`…)
follows this path, hence the index and not the element. An element inserted or removed moves the
state of the following ones to their neighbors, and a text being edited then calls the action of
another element. As a container must not be modified during its own traversal, the host does not
insert, remove or sort elements while the user interacts with the list; adding at the end is safe.

### 5.7 Import

`import "styles.layout";` makes visible the variables, styles, components and file-level nodes of
the imported file. The path is relative, searched in this order (§ 13.1):

1. next to the current file, in its folder, on disk or in the memory tree of the host;
2. in the memory tree of the host, from its root;
3. in the import folders of the host, in their order.

The first file found wins. An absolute path is an error; `..` goes up to the parent folder, but not
above the root of the memory tree. A file found nowhere is an error on loading, which lists the
places searched. Imported nodes are not drawn automatically: they are used by `NodeRef` and may be
drawn by their identifier. Importing the same file twice, even by two different paths, has no
further effect; a circular import is an error.

### 5.8 Split node (`NodeRef`)

A long node can be split: the parent only keeps a **`NodeRef`** `Type #id;` in place of the child,
defined elsewhere at file level.

```
Row #header {
    align: center;
    Row #brand;             // defined below
    Column #song;
}

Row #brand {
    gap: 6px;
    Icon {
        icon: logo;
    }
}
```

- The `NodeRef` takes the place of the child in the parent (layout and drawing order).
- It carries neither a property nor a block.
- Its type must be that of the definition (`Row #brand;` against `Column #brand { … }` is an error
  on loading).
- A definition can only be referenced once; to reuse a subtree, write a component.
- A `NodeRef` without a definition, or a chain of `NodeRef` that comes back to itself, is an error.
- Only file-level nodes can be referenced; their identifiers are unique in the file and those it
  imports. The definition may be in an imported file.
- A referenced definition is no longer a root, but can still be drawn on its own.

The resulting tree is the same as if the child were written in place.

### 5.9 Order of declarations

At file level, the order is free: the engine reads all the files, then resolves the references.
Styles, components, variables and referenced nodes may be used before their definition, and an
`import` is valid wherever it is placed. The evaluation order of variables follows their
dependencies; a circular dependency (`$a = ($b + 1); $b = ($a + 1);`) is an error.

Inside a block, reading goes **from top to bottom**. A variable may be declared several times in it;
each read sees the last declaration written above it, and before the first one the name is looked up
outside:

```
Column {
    Label { text: "{$x}"; }   // outer $x
    $x = 1;
    Label { text: "{$x}"; }   // 1
    $x = 2;
    Label { text: "{$x}"; }   // 2
}
```

Order also matters for what is seen:

- the order of the children is that of the layout and of the drawing (in a `Stack`, the last one is
  on top);
- the `use`, the properties and the `if` of a block are applied in order, the last one wins (§ 5.3).

The same property written twice in the same block is an error, even with a `use` or an `if` in
between.

Convention: declarations, styles and components at the top of the file, nodes afterwards.

### 5.10 Variables and scopes

A single notation, `$name`, for all values. They are stored in nested **scopes**, from the innermost
to the outermost:

| Scope | Contains | Created |
|---|---|---|
| handler | `$value` | on each event |
| block | variables declared in the block, loop variables | by each node and each `for` iteration |
| component | parameters of the component | by each instance |
| layout | file-level variables of all the files loaded together | on loading |
| global | keys of the root object of the data document provided by the host | on each draw |

**Reading.** `$name` when read (right-hand side of a declaration, value of a property, argument,
condition) is looked up from the innermost scope to the global scope; the first definition found
wins. `$bars[$i].label` looks up `bars`, then reads in its value. If the name is found nowhere, it
is an error.

**Writing.** Read outwards, write in place:

- `$name = value;` creates the variable in the current scope (block or layout), or replaces its
  value there, never in an outer scope or in the global scope. It hides the same name in the outer
  scopes, including the global one.

The file never writes the global scope: the communication to the host goes through actions
(`on click: …`, § 13.4).

```
$x = 10;

Column #main {
    Label { text: "{$x}"; }                // 10
    Column {
        $x = 1;
        if $playing { $x = 2; }            // `if` has no scope: $x of this Column
        Label { text: "{$x}"; }            // 2 if $playing, otherwise 1
        Row { Label { text: "{$x}"; } }    // same: Row sees the Column around it
        Footer { }                         // in this component, $x is 10
    }
    Label { text: "{$x}"; }                // 10: the Column is closed
}
```

**When checks are made.** The names declared in the files are known on loading; the global scope is
only known when drawing. A name that is not declared in the files is therefore assumed to come from
the global scope:

- in **strict mode** (§ 13.1), the host gives its data on loading: a missing name or field is then
  an error, such as a typo (`$gpa` for `$gap`);
- otherwise, the error only appears when drawing: the engine reports it once per cause, uses `null`
  (empty text, false boolean, number 0) and goes on drawing.

Scope rules:

1. **Hiding allowed.** The closest declaration wins, as in C++: a parameter `$pad` hides the
   variable `$pad` of the layout, a variable `$tempo` of the layout hides the `tempo` of the host. A
   variable may be declared several times in a block (§ 5.9). These remain errors: two declarations
   of the same name in a parameter list, or at file level of the files loaded together.
2. **A component only sees its definition.** Its body sees its parameters, its blocks, the layout
   scope and the global scope, but **not** the scopes of the place where it is instantiated (a loop
   variable `$i` around the instance, for example): they must be passed to it as parameters.
3. **A `NodeRef` is written in place.** The referenced definition sees the scopes of the place of
   the `NodeRef` (for example `$i` if the `NodeRef` is in a `for`), since the resulting tree is the
   same as if the child were written there (§ 5.8).
4. **Styles** see the layout scope and the global scope.

Only the keys of the root object whose name is valid (`[a-z_][A-Za-z0-9_]*`) can be accessed
directly; beyond that, `$object["any-key"]`.

The other namespaces are separate from variables, and global to all the loaded files: styles,
components, identifiers of file-level nodes, actions. A style and a variable may therefore have the
same name (`small`, `$small`).

### 5.11 State blocks

```
style primary {
    background: primary;
    color: #ffffff;
    :hover { background: #6ea8fe; color: #000000; }
    :pressed { background: #0a58ca; }
}

Button { use primary; background: #e5534b; on click: save(); }
```

A state block contains properties and `use`, applied while the state is true. It is written in a
style, a node, a component instance or an `if`. Any property of the node is allowed in it, but no
parameter of a component, no handler, no node and no other state block.

- **`:hover`**: the pointer is over the node, or over a node that it contains. All the nodes from
  the one under the pointer to the root are hovered, with or without a handler, up to the `Dialog`
  or the `Overlay` that contains them, except a `Tab`, hovered only over its place in the bar
  (§ 8.20).
- **`:pressed`**: the left button is held down on the node, hovered, and the release would be a
  click for it: a single node, the one that consumes the click (§ 12.3). A `Slider` or a `Splitter`
  keeps both states until the release.
- **`:disabled`**: the node is not `enabled`, or is in such a node (§ 9.12). It excludes the other
  two: a disabled node is neither hovered nor pressed for its state blocks.
- **`:checked`**: the `Tab` is the chosen one of its `Tabs` (§ 8.21), the `TreeItem` is selected
  (§ 9.39), the `value` of the `Toggle` is `true` (§ 8.23), the `checked` of the `MenuItem` is
  `true` (§ 9.7); only these four types have this state. It goes with the other three.
- **`:focus`**: the `TextEdit` has the focus: it is being edited (§ 8.22); only a `TextEdit` has
  this state. `:disabled` excludes it.

As long as the left button is held down, only the node of the press, those that contain it and those
that it contains may be hovered.

**The state wins.** The properties are first computed without the state blocks (§ 5.3); those of
`:hover`, then those of `:pressed`, are applied over them, property by property. `:pressed` implies
`:hover`: what it does not write keeps the value of `:hover`. Within a state, the order is that of
§ 5.3: type style, root of the component, instance, each one from top to bottom. The `Button` above
is red, then light blue with a black text when hovered, then navy with a black text. The
properties of `:disabled` are applied the same way, alone. Those of `:checked` are applied first,
then those of `:focus`, then those of the other states over them.

The engine tests the pointer on what is displayed: the layout with the states of the previous frame.
A state that moves or hides its node from under the pointer therefore makes it blink; it is up to
the author.

An `Overlay` or a `Dialog` has no state block. A style that has one is not used in a state block.
Both are errors on loading, or a warning when drawing if the style name comes from a variable: the
state block is ignored. An unknown state is a syntax error. `:checked` in a type other than `Tab`,
`TreeItem`, `Toggle` and `MenuItem`, `:focus` in a type other than `TextEdit`, are errors on
loading. The default hover of a `Splitter` is replaced by a `color` written in a state. A static
output only has the states `:disabled` and `:checked`.

## 6. Values and expressions

### 6.1 Value types

| Type | Notation | Examples |
|---|---|---|
| number | integer or decimal, with or without a unit (§ 7.1) | `12`, `-3`, `0.5`, `12px`, `50%` |
| string | `"…"`, interpolation `{…}` | `"{$tempo} BPM"` |
| color | `#rrggbb`, `#rrggbbaa`, `rgb(r, g, b)`, `rgb(r, g, b, a)`, color of the engine (§ 11.2) | `#4c8df6`, `primary` |
| boolean | `true`, `false` | |
| null | `null` | |
| image | file, `image("path")` | `image("cover.png")` |
| symbol | name interpreted by the property (enumeration, color, font, icon, image…) | `center` |
| list | several values separated by whitespace | `0 12`, `mono bold 11px` |

The notation of colors is described in § 11.1.

`image("path")` designates an image file (§ 11.3). It is a value of its own, not a string: a
variable or a component parameter carries it to the properties `image` (§ 9.22) and
`background-image` (§ 9.3), the only ones that accept it.

| Form | Meaning |
|---|---|
| `$pad`, `$bar.label`, `$list[2]` | declared variable, parameter or loop variable |
| `$tempo`, `$bars[$i].label` | variable of the global scope (not declared in the file) |
| `$value` | value produced by the widget, in a handler (§ 12.2) |

A symbol is checked on loading against the values allowed by the property: `color: primry;` is
an error, `primry` is not a color of the engine.

The symbols allowed by a property that is an enumeration (`text-align`, `align`, `direction`…) are
its **keywords**: `left`, `center`, `stretch`… They are not the keywords of the grammar (§ 3.2),
which are reserved names.

A variable that cannot be found, or a missing field (`$song.title` without a key `title`), is `null`
(empty text, false boolean, number 0), with a diagnostic (§ 5.10), except on the left of a `??`: a
missing value is expected there (`$x = $x ?? default;`) and produces no diagnostic, even in strict
mode.

### 6.2 Operators

Arithmetic and the conditional expression are only allowed between parentheses (and in
interpolation): `width: ($pad * 2);`, `padding: 0 ($pad + 4px);`,
`color: ($playing ? primary : muted);`.

| Priority | Operators | Where |
|---|---|---|
| 1 (high) | `!`; unary `-` | unary `-` between parentheses |
| 2 | `*`, `/` | between parentheses |
| 3 | `+`, `-` | between parentheses |
| 4 | `==`, `!=`, `<`, `<=`, `>`, `>=` | everywhere |
| 5 | `&&` | everywhere |
| 6 | `\|\|` | everywhere |
| 7 | `??` (right value if the left one is null) | everywhere |
| 8 (low) | `cond ? a : b` (`a` if `cond` is true, § 5.5, otherwise `b`) | between parentheses |

- `cond ? a : b` only evaluates the chosen value, a single one on each side. It chains to the right
  (`($n == 0 ? "none" : $n == 1 ? "one" : "several")`). Both values are checked on loading: symbol,
  unit, type of an action argument.
- `&&` and `||` stop as soon as the result is known and give a boolean.
- `==` and `!=` compare value, type and unit (`1 == "1"` and `8px == 8` are false); `<`, `<=`, `>`,
  `>=` only apply to two numbers of the same unit or to two strings (code point order).
- Units, without conversion:
  - `+` and `-`: two numbers of the same unit (`($pad + 4px)`, not `($pad + 4)`);
  - `*`: at most one operand with a unit, which gives its own to the result (`($pad * 2)`);
  - `/`: a divisor without a unit keeps the unit of the dividend (`($w / 2)`); two numbers of the
    same unit give a ratio without a unit (`($w / 10px)`);
  - `px`, `dpx`, `%` and `em` never mix.

  A forbidden combination is an error on loading when the units of both operands are known there
  (literals, declared variables that do not depend on the global scope), a warning when drawing
  otherwise; the computation then gives 0.
- A division by zero gives 0 and a warning.
- No concatenation: interpolation (`"{$tempo} BPM"`) takes its place. An interpolated number is
  written without unnecessary zeros (`120`, `0.5`). The only functions are those of the colors
  (`lighten`, `darken`, `mix`, `contrast`, § 11.1); `image(…)` only names a file (§ 6.1).

## 7. Layout

### 7.1 Units

| Unit | Meaning |
|---|---|
| `px` | logical pixel: 1 pixel at 96 dpi, multiplied by the scale and the `zoom` (the `px` of CSS) |
| `dpx` | output pixel (*device pixel*), independent of the scale and the `zoom` |
| `%` | percentage of the inner size of the parent, on the axis of the property |
| `em` | factor of the font size inherited from the parent; font sizes only |

`px` is the usual unit: everything written in `px` grows with the display and the `zoom`. `dpx` is
for lines that must stay thin whatever the density (`1dpx` border, like those of ImGui controls).

A **length** always carries its unit; there is no default unit:

- length properties (`width`, `padding`, `gap`, `rounding`, `size`, `font-size`, the size of `font`,
  the thickness of `border`, `flex-basis`, the basis of `flex`…) expect `px` or `dpx`; `%` is only
  accepted by `width`, `height`, `min-*`, `max-*`, `flex-basis` and the basis of `flex`, `em` only
  by `font-size` and the size of `font`;
- only the literal `0` needs no unit (`margin: 0;`, `border: 0;`); a variable whose value is 0 needs
  one like the others;
- plain numbers have no unit: `grow`, `flex-grow`, `flex-shrink`, grow and shrink of `flex`, `zoom`,
  `columns`, `opacity`, `letter-spacing` (em), `stroke` (icon grid), `min`, `max`, `step` and
  `value` of a `Slider`, arguments of `rgb()`. The amount of `lighten`, `darken` and `mix` is in
  `%`.

A declared variable has no property type: `$pad = 8;` is a number, valid in itself, but
`padding: $pad;` is an error; write `$pad = 8px;`. A number read from the global scope (JSON) has no
unit: it is converted by multiplication, `width: ($panel_width * 1px);`. The check is made on
loading when the type of the value is known there, when drawing otherwise (warning, property
ignored).

The scale (ratio between the density of the output and 96 dpi) is provided by the host. Font sizes
follow the same rule, multiplied in addition by the **font scale** of the host (§ 13.1), which does
not act on the other dimensions (enlargement of the text only, for example 1.15). The final
size of a font is rounded to the output pixel:

```
size in pixels = round(written size × font scale × cumulative zoom × scale)
```

A size in `em` multiplies the written size inherited from the parent (that of the default font at
the root), before `zoom`, scale and rounding, and keeps its unit: under `font-size: 10dpx`, `1.5em`
is `15dpx`. Factors are multiplied from a node to its descendants, but not between the styles of a
same node, where the last written value wins:

```
Column {
    font: ui 12px;
    Label { text: "Title"; font-size: 1.5em; }   // 18px
    Label { text: "Note"; font: ui 0.75em; }     // 9px
}
```

As for the other font sizes, this is the line height (§ 14.2), not the typographic em.

### 7.2 Box

Each node occupies a rectangle. From the outside to the inside: `margin`, then the rectangle of the
node, in which `padding` bounds the area of the children.

The **border takes no space**: it is drawn inside the rectangle, along its edge, over the padding
(like an inner outline). The padding is therefore measured from the outer edge of the node, border
included, and adding or removing a border moves nothing. When the content must avoid the border,
write it in the padding (`padding: 0 12px 1px 12px;` under a `border-bottom: 1px …;`). This is a
deliberate difference with CSS: it reproduces the drawing of ImGui controls (`frame()`), where the
content is placed at `pad_x` from the outer edge.

The node drawn at the request of the host (§ 13.1) occupies exactly the given rectangle: its own
`width`, `height` and `margin` are ignored.

### 7.3 Containers

| Type | Role | `align` acts on | `justify` acts on |
|---|---|---|---|
| `Row` | children from left to right | the vertical | the horizontal |
| `Column` | children from top to bottom | the horizontal | the vertical |
| `Stack` | stacked children, placed by `anchor`, `x`, `y` | | |
| `Grid` | cells of the same width over `columns` columns | | |
| `Scroll` | scrolling area, a single child | | |
| `Overlay` | modal overlay, a single child, centered (§ 7.7) | | |
| `Dialog` | movable dialog box, non-modal, a single child (§ 7.8) | | |

`align` places the children on the cross axis (in a `Row`, `align: center;` centers each child
vertically); `justify` distributes the remaining space on the main axis.

### 7.4 Flex computation

For `Row` and `Column`, the engine must apply the flex algorithm of CSS (CSS Flexible Box Layout,
without wrapping): base size, distribution of the free space according to grow, reduction according
to the shrink factor weighted by the basis, min / max bounds with freezing of the bounded items and
new distribution. Difference with CSS: by default a node does not shrink (`flex: 0 0 auto`).

The `auto` size of a node is that of its content: measured text (§ 14.2), sum or maximum of the
children depending on the axis, plus `padding` (the border does not count, § 7.2). `gap` is added
between visible children.

Final positions may be fractional; rounding to the pixel, if any, is left to the output.

### 7.5 Root and window

The host always draws a node **in a rectangle that it provides**: for the whole screen, the
rectangle of the window (or of the display area), given again on every frame. This node is the root
of the drawing; it occupies exactly that rectangle (§ 7.2), and the whole layout follows from it. A
change of the size of the window is therefore taken into account on the next frame, without writing
anything in the file.

Choice of the root:

- the host designates it by its identifier (`main`), when drawing or by selecting a **screen**, kept
  until the next one;
- if it does not designate one, the root is the **only file-level node of the main file that is not
  referenced** (§ 5.8); the nodes of imported files do not count. If there are none or several, it
  is an error on loading that asks for the root to be designated.

The host may draw several roots in a same frame (for example the header in one rectangle, the rest
of the screen in another), each one independently.

An application with several screens therefore describes them with several file-level nodes, in
imported files if needed, and the host changes the screen in its actions. The screen may be any
file-level node; an unknown identifier is an error and leaves the screen in place. Changing the
screen drops the press, the open list and the text being edited, but keeps the scroll positions, the
chosen sizes and the places of the `Dialog` nodes.

The size of the window is not a predefined variable. If a file must adapt to the width
(`if ($window.width < 800) { … }`), the host passes that value in the global scope.

### 7.6 Available size and measurement

Layout is done in two steps, on every frame:

1. **Measurement**, from the leaves to the root: each node with an `auto` dimension computes its
   desired size. For this it receives the **constraints** of its parent: maximum available width and
   height, possibly unlimited (for example the height in a scrolling `Column`).
2. **Placement**, from the root to the leaves: the parent applies the flex computation and gives
   each child its **final rectangle**, which may differ from the desired size (grow, shrink, min /
   max bounds, `align: stretch`).

Every node, builtin type or registered widget, therefore knows the size available to draw itself: it
is its final rectangle. It must draw in that rectangle; the engine clips the drawing of a registered
widget to its rectangle.

### 7.7 Overlay

An `Overlay` is drawn above the whole root and makes it inert as long as it is open. It is written
anywhere in the tree, including in another `Overlay`, except as a root or as a child of a `Button`
(error on loading). It may be the root of a component, or a split node (§ 5.8); the host cannot
select it as a screen.

```
Overlay {
    visible: $confirm_delete;
    on close: cancel_delete();
    Column {
        width: 320px;
        padding: 16px;
        background: control;
        …
    }
}
```

**Opening.** It is open if its `visible` property is true and the nodes that contain it are visible.
The engine neither opens nor closes it itself: `visible` depends on the data, which the host changes
in its actions.

**Layout.** An `Overlay` does not count in its parent: neither size, nor `gap`, nor cell, nor single
child of a `Scroll` or of another `Overlay`. It occupies the rectangle of the root. Its child is
centered in the space left by the `padding`, at its size (`width`, `height`, `min-*`, `max-*`, or
that of its content), at most that of this space, `margin` deducted; its `%` refer to it. A content
that may be too large goes in a `Scroll`. More than one visible child is a warning when drawing.
Font, color, `text-align` and `zoom` are inherited from the place where it is written.

**Order.** Several `Overlay` may be open: they are stacked in the reading order of the file, not in
the opening order. A nested `Overlay` is in front of the one that contains it, and disappears with
it, without an event.

**Interaction.** Only the topmost one reacts: for the rest, no mouse, wheel, keyboard or hover. When
the topmost one changes, the press and the text being edited are dropped; the scroll positions and
the chosen sizes are kept. As long as an `Overlay` is open, the host does not interpret its keyboard
shortcuts.

**`close`.** The user requests the closing of the topmost one, with Escape or with a click started
and ended on the backdrop (outside the child): it receives the `close` event, and nothing else
happens. Escape first closes a context menu (§ 7.9) or the list of a `Combo`, or removes the focus
of a `TextEdit`; its repeat is ignored. Without `on close`, Escape and the backdrop have no effect
and do not go to the `Overlay` below.

A static output draws the open `Overlay` in the same way.

### 7.8 Dialog

A `Dialog` is a dialog box drawn above the root, which stays active around it. The user moves it by
its title bar, which is always there. It is written in the same places as an `Overlay` (§ 7.7): not
as a root, a screen or a child of a `Button`.

```
Dialog {
    title: "Mixer";
    visible: $mixer_open;
    anchor: top-right;
    x: -16px;
    y: 16px;
    width: 320px;
    on close: close_mixer();
    Slider { value: $volume; on change: set_volume($value); }
}
```

**Opening.** Like an `Overlay`: it is open if its `visible` property is true and the nodes that
contain it are visible. The engine neither opens nor closes it itself.

**Title bar.** It shows `title`, empty by default, and a cross if the `Dialog` has an `on close`: a
click on the cross emits `close`. The cross is the icon `close` if it is registered. The title bar
follows the `rounding` of the `Dialog`.

**Layout.** A `Dialog` does not count in its parent, like an `Overlay`. Its size is `width` and
`height`, title bar included, or that of its content, between its `min-*` and `max-*` bounds, at
most that of the root; its `%` refer to the root. Its child takes all the space under the title bar,
inside the `padding`. A content that may be too large goes in a `Scroll`. More than one visible
child is a warning when drawing. Font, color, `text-align` and `zoom` are inherited from the place
where it is written.

**Place.** It is written with `anchor` (`center` by default), `x` and `y`, as on a child of a
`Stack`, in the rectangle of the root. A move by the user is added to it: the `Dialog` thus follows
its `anchor` when the root changes size. The move is kept when the `Dialog` closes, and forgotten
when `anchor`, `x` or `y` change. A `Dialog` always stays entirely in the root.

**Order.** Several `Dialog` may be open. They are stacked in the reading order of the file; then a
press in a `Dialog`, or its opening, brings it to the front. A nested `Dialog` is in front of the
one that contains it, comes to the front with it, and disappears with it, without an event.

**With an `Overlay`.** An `Overlay` is in front of the `Dialog` nodes that are not written in it,
and makes them inert. A `Dialog` written in an `Overlay` is in front of it and reacts with it: it is
a movable modal dialog box. A click in it is not a click on the backdrop.

**Interaction.** The front-most `Dialog` under the pointer takes the mouse and the wheel, even where
it has nothing to react. It does not take the keyboard, and Escape does not concern it: the host
keeps its keyboard shortcuts, except during text editing.

A static output draws the open `Dialog` nodes at their written place, in the reading order.

### 7.9 Context menu

A `ContextMenu` is a list of choices that opens with a click on the node in which it is written, its
**parent**: the right click by default, the left click with `open-on: click`, for a "⋮" button.
The engine keeps it open, or the host with `open`. It contains `MenuItem` nodes, which emit `click`,
`Separator` nodes, and `Menu` nodes, which open a submenu.

```
for $track, $i in $tracks {
    Row {
        Label { text: $track.name; }
        ContextMenu {
            MenuItem { text: "Rename"; icon: edit; on click: rename_track($i); }
            MenuItem { text: "Duplicate"; shortcut: "Ctrl+D"; on click: duplicate_track($i); }
            Separator { }
            Menu {
                text: "Move to";
                for $group, $g in $groups {
                    MenuItem { text: $group.name; on click: move_track($i, $g); }
                }
            }
            if $track.removable {
                MenuItem { text: "Remove"; on click: remove_track($i); }
            }
        }
    }
}
```

**Place in the file.** A `ContextMenu` is written in any node except an `Overlay`, a `Dialog`, a
`MenuItem` or a `Menu`; not as a root or a screen. It may be the root of a component, or a split
node (§ 5.8), like an `Overlay`. It does not count in its parent: neither size, nor `gap`, nor cell,
nor single child of a `Scroll`. Two `ContextMenu` in the same node are an error on loading; with
`if`, two at once are a warning when drawing, and the first one is used. A node may have both a
`ContextMenu` and a handler of the click that opens it: the click emits `click` or `right-click`,
then opens the menu.

**Content.** A `ContextMenu` and a `Menu` only contain `MenuItem`, `Menu` and `Separator` nodes,
directly, through `if` and `for`, or as the root of a component; any other node is an error on
loading. A `Separator` is horizontal in them, across the menu, inside its `padding`. Invisible nodes
take no space. A `Menu` with no visible child opens nothing. A `MenuItem` or a `Menu` is only
written in a `ContextMenu` or a `Menu`, and a `MenuItem` has no children: an error on loading
otherwise.

**Opening.** The click goes up from the node under the pointer to the first one that consumes it
(§ 12.3): a node with a `ContextMenu` consumes the click that opens it, the right one by default, the
left one with `open-on: click` (§ 9.33), and its menu opens on the release of the button. A `Button`
or a control consumes all the clicks: the menu of a node that contains it does not open over it, it
is written in the `Button` itself. A `Button` whose `ContextMenu` has `open-on: click` is a "⋮"
button: its `click`, then its menu.

```
Button {
    icon: more;
    ContextMenu {
        open-on: click;
        MenuItem { text: "Rename"; on click: rename_track($i); }
        MenuItem { text: "Remove"; on click: remove_track($i); }
    }
}
```

**Open state.** Without `open`, or with `null`, the engine keeps the open state: it opens the menu
after the click, closes it, and signals each change with `change`, `$value` `true` at the opening
and `false` at the closing. With `open` (§ 9.33), the host keeps it, as for a `TreeItem`: the click
only emits `change` (`true`), a choice, Escape or a press outside only emit `change` (`false`), and
the menu opens when `open` becomes `true`, closes when it becomes `false`. The host can thus open it
from anything: a shortcut, another button, an action.

```
Button {
    text: "Actions";
    ContextMenu {
        open-on: click;
        open: $actions_open;
        on change: set_actions_open($value);
        MenuItem { text: "Export"; on click: export(); }
    }
}
```

A single menu is open at a time: one that the host opens takes the place of one opened by the
engine, which closes; if several `open` are `true`, the first one in the order of the tree is
opened. A disabled parent opens no menu, even with `open`.

**Content evaluated on opening.** The menu opens on the frame that follows the click, after the
actions of the events of that frame (§ 12.4): it thus sees the data changed by the `click` or the
`right-click` of its parent, or by the action that writes `open`. The engine then evaluates its content: `if`, `for`, `visible`,
texts, styles and the arguments of the handlers. This content does not change until the menu
closes, even if the data change: an action receives the values of the moment of the opening, those
of the item on which the user clicked.

**Place.** A menu opened by a right click has its top left corner at the pointer, as does one that
the host opens on the frame that follows the right click that asked for it. Another one, opened by a
left click or by the host, has it at the bottom left corner of its parent. It moves to the left, its
right edge on that of the parent or on the pointer, if it goes beyond the root on the right, and
above the parent or the pointer if it does not fit under it and there is more room above. It always
stays entirely in the root. A submenu opens to the right of the row of its
`Menu`, its first item at the height of that row, or to the left if it goes beyond the root; it is
moved vertically to stay in the root. A menu taller than the root keeps as many whole rows as fit
and scrolls: wheel over the menu, vertical bar.

**Size.** The width of a menu is that of its widest row, between the `min-width` and `max-width` of
the `ContextMenu`, at most that of the root; a longer text is truncated with "…". A row has, from
left to right: a column of icons if one of the items of this menu has an `icon`, the `text`, the
`shortcut` aligned to the right, and a chevron for a `Menu`. Its height is the `height` of the item.
The `px` and the font follow the `zoom` of the parent.

**Interaction.** The open menus are in front of everything: root, `Dialog`, `Overlay`. They take
the pointer, the wheel and the keyboard: no node has a state, no tooltip appears, and the host does
not interpret its keyboard shortcuts.

- The item under the pointer is **highlighted**. Over a `Menu`, its submenu opens, and the
  submenus of the other items of the same menu close. A pointer that leaves the menus changes
  nothing.
- A click (left button released on the item that received the press) on a `MenuItem` emits its
  `click`, then closes all the menus. A click on a `Menu` opens its submenu; on a `Separator` or in
  the `padding`, nothing happens.
- A press of any button outside the menus closes them all, and goes no further: it is neither a
  click nor a press for the node under the pointer, and a click does not open another menu.
- Escape closes the deepest menu; its repeat is ignored.
- A disabled `MenuItem` or `Menu` (§ 9.12) is neither highlighted nor chosen, and opens no submenu;
  over it, the submenus of the other items of the same menu close. A disabled parent opens no menu.
- The menus close when the root changes size or when the screen changes. One kept by the host opens
  again on the next frame, against the new place of its parent, as long as its `open` is `true`.

Here, closing the menu is closing it with `change` (`false`) without `open`, and only emitting
`change` (`false`) with it; a change of screen emits nothing.

A static output draws no context menu (§ 14.3).

## 8. Widgets

The engine must provide the following types; the host may register others (§ 13.5).

| Type | § | Role | Events, besides the clicks |
|---|---|---|---|
| `Button` | [§ 8.1](#81-button) | button, with text, icon or children | |
| `Column` | [§ 8.2](#82-column) | children from top to bottom | |
| `Combo` | [§ 8.3](#83-combo) | drop-down list | `change` |
| `ContextMenu` | [§ 8.4](#84-contextmenu) | menu opened by a click on its parent | `change` |
| `Dialog` | [§ 8.5](#85-dialog) | movable dialog box | `close` |
| `Grid` | [§ 8.6](#86-grid) | cells of the same size | |
| `Icon` | [§ 8.7](#87-icon) | registered vector icon | |
| `Image` | [§ 8.8](#88-image) | image, from a file or from the host | |
| `Label` | [§ 8.9](#89-label) | text | |
| `Menu` | [§ 8.10](#810-menu) | item of a menu that opens a submenu | |
| `MenuItem` | [§ 8.11](#811-menuitem) | choice of a menu | `click` only |
| `Overlay` | [§ 8.12](#812-overlay) | modal overlay | `close` |
| `Row` | [§ 8.13](#813-row) | children from left to right | |
| `Scroll` | [§ 8.14](#814-scroll) | scrolling area | |
| `Separator` | [§ 8.15](#815-separator) | horizontal or vertical line | |
| `Slider` | [§ 8.16](#816-slider) | slider | `change`, `release` |
| `Spacer` | [§ 8.17](#817-spacer) | empty space | |
| `Splitter` | [§ 8.18](#818-splitter) | line to drag to resize a node | `change` |
| `Stack` | [§ 8.19](#819-stack) | stacked children | |
| `Tab` | [§ 8.20](#820-tab) | tab of a `Tabs`: title and page | |
| `Tabs` | [§ 8.21](#821-tabs) | tabs | `change` |
| `TextEdit` | [§ 8.22](#822-textedit) | text input | `change`, `submit` |
| `Toggle` | [§ 8.23](#823-toggle) | check box | `change` |
| `Tooltip` | [§ 8.24](#824-tooltip) | appearance of the tooltips, type style only | |
| `Tree` | [§ 8.25](#825-tree) | tree of items | |
| `TreeItem` | [§ 8.26](#826-treeitem) | item of a `Tree`: its row, then its sub-items | `change` |

Other basic types will be added if the language proves itself.

Each section gives the properties of the type, then its events; their fallbacks, the values taken
when nothing writes them, are in § 10. Many properties are common: they are gathered in three
**groups**, which a section only names.

| Group | Properties | § |
|---|---|---|
| layout | `width`, `height` | [§ 9.53](#953-width-height) |
| | `min-*`, `max-*` | [§ 9.30](#930-min--max-) |
| | `flex` | [§ 9.14](#914-flex) |
| | `grow`, `flex-grow` | [§ 9.19](#919-grow-flex-grow) |
| | `flex-shrink` | [§ 9.16](#916-flex-shrink) |
| | `flex-basis` | [§ 9.15](#915-flex-basis) |
| | `margin`, `margin-*` | [§ 9.27](#927-margin-margin-) |
| | `visible` | [§ 9.52](#952-visible) |
| | `enabled` | [§ 9.12](#912-enabled) |
| | `zoom` | [§ 9.55](#955-zoom) |
| | `anchor` | [§ 9.2](#92-anchor) |
| | `x`, `y` | [§ 9.54](#954-x-y) |
| text | `font`, `font-name`, `font-size`, `font-style`, `font-weight` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) |
| | `color` | [§ 9.8](#98-color) |
| | `text-align` | [§ 9.45](#945-text-align) |
| decoration | `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| | `background`, `background-*` | [§ 9.3](#93-background-background-) |
| | `border`, `border-*` | [§ 9.4](#94-border-border-) |
| | `rounding` | [§ 9.38](#938-rounding) |

`padding-*` stands for the four sides (`padding-top`, `padding-right`, `padding-bottom`,
`padding-left`), as do `margin-*` and `border-*`; `min-*` and `max-*` stand for `min-width`,
`max-width`, `min-height` and `max-height`. All the types accept the text group, even those that
draw no text: their descendants inherit it.

All the types, except `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem` and `Tooltip`, also
have the events `click`, `right-click` and `double-click`, without a value (§ 12). The column "C++
parameter" gives the type of the parameter of a C++ action that receives `$value` (§ 12.2).

The same types also accept `tooltip` (§ 9.50), a text shown when the pointer stays over the node
(§ 8.24). With `markup` (§ 9.28), its tags are read, as those of a `text`.

The **state blocks** (§ 5.11), or pseudo-classes, change the properties of a node according to the
pointer. Each section recalls those that its type supports:

| Types | `:hover` | `:pressed` | `:disabled` | `:checked` |
|---|---|---|---|---|
| `Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`, `Splitter` | yes | yes, always | yes | no |
| `Tab` | yes, over its place in the bar | yes, always | yes | yes, the chosen tab |
| `TreeItem` | yes, over its row | yes, always | yes | yes, with `selected` |
| all the others, except those below | yes | only with an `on click` on the node | yes | no |
| `Menu`, `MenuItem` | yes, while highlighted (§ 7.9) | no | yes | no |
| `Overlay`, `Dialog`, `ContextMenu`, `Tooltip` | no | no | no | no |

All the properties of the type are allowed in them. `Toggle`, `Combo` and `Slider` have no
`background`, and `Toggle` no `border`: a state changes above all their `color`, their font, the
`border` of the other two and the `box-color` of a `Toggle`. As long as the list of a `Combo` or a
context menu is open, no node of the root, of a `Dialog` or of an `Overlay` has a state. A static
output only has the states `:disabled` and `:checked`.

The line **Colors** of a widget gives the colors of the engine that its fallbacks and its drawing
use (§ 11.2); `color` is its text color, inherited.

The illustrations are static SVG outputs of the engine, with the demo host. Under each one, a
folded block gives the whole `.layout` file that draws it. They all import `shared/doc.layout`,
which contains their common styles and the component `Item` (the colored boxes):

<details>
<summary><code>images/shared/doc.layout</code></summary>

```
// Styles and components of the illustrations of docs/language.md.

import "../../../examples/shared/colors.layout";

style Label {
    font: ui 12px;
}

// Whole image, line of several cells, cell: caption and frame.
style page {
    padding: 16px;
    gap: 16px;
}
style line {
    flex: 1 1 0;
    gap: 16px;
}
style cell {
    flex: 1 1 0;
    gap: 6px;
}

// Text of the property shown, above its frame.
style caption {
    font: ui 11px;
    color: muted;
}

// Parent of the nodes shown.
style frame {
    flex: 1 1 0;
    background: $panel;
    border: 1px border;
    rounding: 4px;
    padding: 8px;
}

style centered {
    align: center;
    justify: center;
}

// Node of a fixed size, with a text.
style box {
    width: 100px;
    height: 44px;
    use centered;
}

// Node of the size of its text.
component Item($text, $tint) {
    Row {
        padding: 6px 10px;
        rounding: 3px;
        background: ($tint ?? $blue);
        use centered;
        Label { text: $text; color: $white; }
    }
}
```

</details>

An example using all the controls is in [08-controls.layout](../examples/08-controls.layout).

### 8.1 `Button`

Button with a text, an icon, or children placed as in a `Row`, centered vertically.

![Button](images/widget-button.svg)

<details>
<summary><code>images/widget-button.layout</code></summary>

```
// 640x110: Button
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text"; }
        Row {
            use frame centered;
            Button { text: "Save"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon"; }
        Row {
            use frame centered;
            Button { icon: play; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon and text"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "other appearance"; }
        Row {
            use frame centered;
            Button { text: "Save"; background: $blue; border: 1dpx $blue; color: $white; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "children"; }
        Row {
            use frame centered;
            Button {
                height: 40px;
                Column {
                    align: center;
                    Label { text: "Count-in"; font: ui 9px; }
                    Label { text: "2"; }
                }
            }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `icon-size` | [§ 9.21](#921-icon-size) |
| `gap` | [§ 9.18](#918-gap) |
| `content-align` | [§ 9.10](#910-content-align) |
| `height` | [§ 9.53](#953-width-height) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |

**Groups**: layout, text (inherited by the children), decoration.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`. Without state blocks, its appearance does not change.

**Colors**: background `control`, border `border`; text and icon `color`.

The other appearances are named styles (§ 5.3), and the appearance when hovered or pressed, state
blocks (§ 5.11):

```
style primary {
    background: primary;
    border: 1dpx primary;
    color: #ffffff;
}

Button { text: "Cancel"; }
Button { text: "Save"; use primary; }
```

### 8.2 `Column`

Places its children from top to bottom, with the flex computation (§ 7.4).

![Column](images/widget-column.svg)

<details>
<summary><code>images/widget-column.layout</code></summary>

```
// 640x190: Column
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Column {{ gap: 8px; }}"; }
        Column {
            use frame;
            gap: 8px;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Column {{ gap: 8px; align: start; }}"; }
        Column {
            use frame;
            gap: 8px;
            align: start;
            Item { text: "A"; }
            Item { text: "B, wider"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `gap` | [§ 9.18](#918-gap) |
| `align` | [§ 9.1](#91-align) |
| `justify` | [§ 9.24](#924-justify) |

**Groups**: layout, text (inherited by the children), decoration.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

### 8.3 `Combo`

Drop-down list. It draws its border, the chosen value, truncated, and a chevron; the open list is
drawn above the rest. A click opens the list; a click elsewhere or Escape closes it.

![Combo](images/widget-combo.svg)

<details>
<summary><code>images/widget-combo.layout</code></summary>

```
// 640x100: Combo
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: 0;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 0; width: 120px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: 2;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 2; width: 120px; }
        }
    }
}
```

</details>

<details>
<summary><code>images/widget-combo.json</code></summary>

```
{
    "keys": ["C major", "F major", "G major"]
}
```

</details>

| Property | § |
|---|---|
| `items` | [§ 9.23](#923-items) |
| `markup` | [§ 9.28](#928-markup) |
| `value` | [§ 9.51](#951-value) |
| `height` | [§ 9.53](#953-width-height) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groups**: layout, text.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | choice in the list | chosen index, integer | integer type, or floating point |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`. No state as long as the list is open.

**Colors**: background `control`, border `border`, arrow `muted`, text `color`. Open list:
background `control`, border that of the `border-top` of the `Combo`, hovered item `border`, chosen
item `border` at 50%.

`value` is the index of the displayed item, brought back within the bounds of `items`, with a
warning. The `padding` also offsets the rows of the open list, horizontally.

The list stays in the root. It opens below the `Combo`, or above if all its rows do not fit below
and there is more room above. On that side it keeps as many whole rows as fit, one at least, and
scrolls: wheel over the list, vertical bar. It opens with the chosen item in the middle of the
visible rows.

### 8.4 `ContextMenu`

Menu opened with a click on its parent, right by default, left with `open-on: click`, kept open by
the engine, or by the host with `open`; with `MenuItem`, `Menu` and `Separator` nodes: see § 7.9. A
static output does not draw it: this section has no illustration.

```
style ContextMenu {
    min-width: 160px;
    padding: 6px;
}

Row {
    Label { text: $clip.name; }
    ContextMenu {
        MenuItem { text: "Cut"; shortcut: "Ctrl+X"; on click: cut_clip($clip.id); }
        MenuItem { text: "Copy"; shortcut: "Ctrl+C"; on click: copy_clip($clip.id); }
    }
}
```

| Property | § |
|---|---|
| `open-on` | [§ 9.33](#933-open-open-on) |
| `open` | [§ 9.33](#933-open-open-on) |
| `min-width`, `max-width` | [§ 9.30](#930-min--max-) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groups**: text (inherited by the items). The other properties of the layout group are errors on
loading.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | menu opened or closed by the engine, asked for or closing asked for with `open` | new open state, boolean | `bool` |

No click, no `tooltip`.

**State blocks**: none (error on loading).

**Colors**: background `control`, border `border`.

**Fallbacks**: `open-on` `right-click`, `open` `null`, `background` `control`, `border`
`1dpx border`, `rounding` `4px`, `padding` `4px`, `min-width` `0`, `max-width` `null`; the text group is `default`, that of the virtual root, as for
a control: a menu does not take the font of the node in which it is written.

The submenus of its `Menu` nodes have its `background`, `border`, `rounding`, `padding`,
`min-width` and `max-width`.

### 8.5 `Dialog`

Movable dialog box, non-modal, with a single child: see § 7.8.

![Dialog](images/widget-dialog.svg)

<details>
<summary><code>images/widget-dialog.layout</code></summary>

```
// 640x220: Dialog
import "shared/doc.layout";

Column #main {
    padding: 16px;
    gap: 8px;
    Label { text: "The screen behind stays active."; }
    Row {
        gap: 8px;
        Item { text: "A"; }
        Item { text: "B"; tint: $teal; }
        Item { text: "C"; tint: $violet; }
    }
    Dialog {
        title: "Mixer";
        width: 260px;
        on close: click();
        Column {
            gap: 8px;
            Slider { min: 0; max: 100; value: 70; }
            Toggle { text: "Mute"; value: false; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `title` | [§ 9.48](#948-title) |
| `title-background` | [§ 9.49](#949-title-background) |
| `anchor` | [§ 9.2](#92-anchor) |
| `x`, `y` | [§ 9.54](#954-x-y) |
| `width`, `height` | [§ 9.53](#953-width-height) |
| `min-*`, `max-*` | [§ 9.30](#930-min--max-) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `zoom` | [§ 9.55](#955-zoom) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groups**: text (inherited by the child). `padding` is that of the content. `flex`, `grow`,
`margin` and their variants, which would have no effect, are errors on loading.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `close` | click on the cross of the title bar | | |

**State blocks**: none (error on loading).

**Colors**: background `background`, title bar `control`, border and line under the bar `border`,
cross `muted`, title `color`.

The line under the title bar has the color and the thickness of the `border-top` of the
`Dialog`.

### 8.6 `Grid`

Places its children in cells of the same size, row by row. Its `auto` width is all the available
width. A child fills its cell minus its `margin`: its own `width`, `height` and bounds have no
effect.

![Grid](images/widget-grid.svg)

<details>
<summary><code>images/widget-grid.layout</code></summary>

```
// 640x160: Grid
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Grid {{ columns: 4; cell-height: 40px; gap: 8px; }}"; }
        Grid {
            use frame;
            columns: 4;
            cell-height: 40px;
            gap: 8px;
            Item { text: "1"; tint: $blue; }
            Item { text: "2"; tint: $teal; }
            Item { text: "3"; tint: $violet; }
            Item { text: "4"; tint: $blue; }
            Item { text: "5"; tint: $teal; }
            Item { text: "6"; tint: $violet; }
            Item { text: "7"; tint: $blue; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `columns` | [§ 9.9](#99-columns) |
| `cell-height` | [§ 9.6](#96-cell-height) |
| `gap` | [§ 9.18](#918-gap) |

**Groups**: layout, text (inherited by the children), decoration.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

An invisible child takes no cell: the next ones move up by one cell.

### 8.7 `Icon`

Vector icon registered by the host (§ 13.2), drawn with the text color.

![Icon](images/widget-icon.svg)

<details>
<summary><code>images/widget-icon.layout</code></summary>

```
// 640x100: Icon
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "icons registered by the host"; }
        Row {
            use frame;
            gap: 16px;
            align: center;
            justify: center;
            Icon { icon: play; size: 24px; }
            Icon { icon: pause; size: 24px; }
            Icon { icon: stop; size: 24px; }
            Icon { icon: plus; size: 24px; }
            Icon { icon: close; size: 24px; }
            Icon { icon: search; size: 24px; }
            Icon { icon: star; size: 24px; }
            Icon { icon: home; size: 24px; }
            Icon { icon: music; size: 24px; }
            Icon { icon: bell; size: 24px; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `icon` | [§ 9.20](#920-icon) |
| `size` | [§ 9.41](#941-size) |
| `stroke` | [§ 9.43](#943-stroke) |
| `opacity` | [§ 9.32](#932-opacity) |

**Groups**: layout; of the text, only `color`.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: strokes and shapes `color`.

### 8.8 `Image`

Image in pixels, from a file or loaded by the host (§ 11.3), drawn with its own colors.

![Image](images/widget-image.svg)

<details>
<summary><code>images/widget-image.layout</code></summary>

```
// 640x150: Image
import "shared/doc.layout";

$landscape = image("shared/landscape.png");
$logo = image("shared/logo.png");

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "image: $logo;"; }
        Row {
            use frame centered;
            Image { image: $logo; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "height: 80px;"; }
        Row {
            use frame centered;
            Image { image: $landscape; height: 80px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rounding: 12px;"; }
        Row {
            use frame centered;
            Image { image: $landscape; height: 80px; rounding: 12px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "opacity: 0.4;"; }
        Row {
            use frame centered;
            Image { image: $landscape; height: 80px; opacity: 0.4; }
        }
    }
}
```

</details>

```
$logo = image("images/logo.png");

Image { image: $logo; width: 120px; }                       // file, height from the proportions
Image { image: placeholder; }                               // loaded by the host, natural size
Image { image: $track.cover; width: 48px; height: 48px; }   // name read from the data
```

| Property | § |
|---|---|
| `image` | [§ 9.22](#922-image) |
| `fit` | [§ 9.13](#913-fit) |
| `rounding` | [§ 9.38](#938-rounding) |
| `opacity` | [§ 9.32](#932-opacity) |

- **Natural size**: one pixel of the image is `1px`, multiplied by the scale and the `zoom`.
- **`auto` size**: the natural size when `width` and `height` are both `auto`. When only one of them
  is written, the other follows the proportions of the image. The bounds `min-*` and `max-*` are
  applied afterwards, each on its own axis.
- The final rectangle may have other proportions (both sizes written, `grow`, `align: stretch`):
  `fit` places the image in it.
- Without an image (`null`, or an unknown name read from the data), nothing is drawn and the `auto`
  size is 0.

An `Image` has no children, background or border: a `Row` around it gives them.

**Groups**: layout.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: none.

### 8.9 `Label`

Text on one or several lines, one per `\n`, without automatic wrapping. Its `auto` size is that of
its longest line by the number of lines; the block of lines is centered vertically in its
rectangle, and each line is aligned by `text-align` and cut by `overflow` on its own. With `markup`,
tags in the text change the font, the color or the frame of a part of it (§ 9.28).

![Label](images/widget-label.svg)

<details>
<summary><code>images/widget-label.layout</code></summary>

```
// 640x100: Label
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text too long"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text too long for its width is truncated"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "font, color"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; font: ui 20px; color: $amber; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `overflow` | [§ 9.35](#935-overflow) |
| `letter-spacing` | [§ 9.26](#926-letter-spacing) |
| `opacity` | [§ 9.32](#932-opacity) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |

**Groups**: layout, text.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: text `color`.

### 8.10 `Menu`

Item of a `ContextMenu`, or of another `Menu`, that opens a submenu made of its children: see § 7.9.
Its row shows its `icon`, its `text` and a chevron.

```
Menu {
    text: "Quantize";
    icon: grid;
    MenuItem { text: "1/8"; on click: quantize(8); }
    MenuItem { text: "1/16"; on click: quantize(16); }
}
```

| Property | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `height` | [§ 9.53](#953-width-height) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |

**Groups**: text (inherited by its children).

No event, no `tooltip`: a click on it opens its submenu.

**State blocks**: `:hover`, while it is highlighted, its submenu open included (§ 7.9); no
`:pressed`.

**Colors**: highlighted background `border`, chevron `muted`, text and icon `color`.

**Fallbacks**: `text` `""`, `icon` `null`, `height` `24px`, `visible` `true`, `padding` `0 8px`,
`rounding` `3px`, `background` transparent; the text group is `inherited`.

Highlighted, it has the background `border`, unless a `:hover` block writes its `background`. The
icon is a square of the `font-size`, drawn with `color`.

### 8.11 `MenuItem`

Choice of a `ContextMenu` or of a `Menu`: a click on it emits `click` and closes the menus (§ 7.9).
Its row shows its `icon` or its check mark (`checked`), its `text` and its `shortcut`.

```
MenuItem { text: "Save"; icon: save; shortcut: "Ctrl+S"; on click: save(); }
```

| Property | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `shortcut` | [§ 9.40](#940-shortcut) |
| `checked` | [§ 9.7](#97-checked) |
| `height` | [§ 9.53](#953-width-height) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `rounding` | [§ 9.38](#938-rounding) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |

**Groups**: text.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `click` | click on the item | | |

No `right-click`, no `double-click`, no `tooltip`. The arguments of the handler are those evaluated
when the menu opened (§ 7.9).

**State blocks**: `:hover`, while it is highlighted (§ 7.9); `:checked`, while its `checked` is
`true`; no `:pressed`.

**Colors**: highlighted background `border`, shortcut `muted`, text, icon and check mark `color`.

**Fallbacks**: `text` `""`, `icon` `null`, `shortcut` `""`, `checked` `null`, `height` `24px`,
`visible` `true`, `padding` `0 8px`, `rounding` `3px`, `background` transparent; the text group is
`inherited`.

Highlighted, it has the background `border`, unless a `:hover` block writes its `background`. The
icon is a square of the `font-size`, drawn with `color`.

### 8.12 `Overlay`

Modal overlay of the whole root, with a single centered child: see § 7.7.

![Overlay](images/widget-overlay.svg)

<details>
<summary><code>images/widget-overlay.layout</code></summary>

```
// 640x220: Overlay
import "shared/doc.layout";

Column #main {
    padding: 16px;
    gap: 8px;
    Label { text: "The screen behind is veiled and inert."; }
    Row {
        gap: 8px;
        Item { text: "A"; }
        Item { text: "B"; tint: $teal; }
        Item { text: "C"; tint: $violet; }
    }
    Overlay {
        Column {
            width: 260px;
            padding: 16px;
            gap: 16px;
            background: $panel;
            border: 1px border;
            rounding: 8px;
            Label { text: "Delete this song?"; }
            Row {
                gap: 8px;
                justify: end;
                Button { text: "Cancel"; }
                Button { text: "Delete"; background: $red; color: $white; }
            }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `zoom` | [§ 9.55](#955-zoom) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groups**: text (inherited by the child). The other properties, which would have no effect, are
errors on loading: they are written on the child.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `close` | Escape, or click on the backdrop | | |

**State blocks**: none (error on loading).

### 8.13 `Row`

Places its children from left to right, with the flex computation (§ 7.4).

![Row](images/widget-row.svg)

<details>
<summary><code>images/widget-row.layout</code></summary>

```
// 640x110: Row
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Row {{ gap: 8px; align: center; }}"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 40px; }
            Item { text: "grow: 1;"; tint: $violet; grow: 1; }
            Item { text: "C"; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `gap` | [§ 9.18](#918-gap) |
| `align` | [§ 9.1](#91-align) |
| `justify` | [§ 9.24](#924-justify) |

**Groups**: layout, text (inherited by the children), decoration.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

### 8.14 `Scroll`

Scrolling area, with a single child. On a scrolling axis, the child has the size of its content, or
all the space if it is smaller; on the other, all the space.

![Scroll](images/widget-scroll.svg)

<details>
<summary><code>images/widget-scroll.layout</code></summary>

```
// 640x160: Scroll
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "direction: vertical;"; }
        Scroll {
            use frame;
            Column {
                gap: 6px;
                Item { text: "line 1"; tint: $blue; }
                Item { text: "line 2"; tint: $teal; }
                Item { text: "line 3"; tint: $violet; }
                Item { text: "line 4"; tint: $blue; }
                Item { text: "line 5"; tint: $teal; }
                Item { text: "line 6"; tint: $violet; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "direction: horizontal;"; }
        Scroll {
            use frame;
            direction: horizontal;
            Row {
                gap: 6px;
                align: start;
                Item { text: "column 1"; tint: $blue; }
                Item { text: "column 2"; tint: $teal; }
                Item { text: "column 3"; tint: $violet; }
                Item { text: "column 4"; tint: $blue; }
                Item { text: "column 5"; tint: $teal; }
                Item { text: "column 6"; tint: $violet; }
            }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `direction` | [§ 9.11](#911-direction) |

**Groups**: layout, text (inherited by the children), decoration.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: scroll bars `border`, `muted` under the pointer or during the drag.

What overflows is clipped, inside the border; the `padding` scrolls with the child. A bar appears
when the child overflows (interactive output) and takes its space in the area. The wheel scrolls the
deepest area under the pointer that overflows; Shift makes it horizontal.

The `auto` size of a `Scroll` is that of its content: for it to scroll, its parent gives it its size
(`flex: 1 1 0;`, `height: 200px;`…).

### 8.15 `Separator`

Horizontal or vertical line.

![Separator](images/widget-separator.svg)

<details>
<summary><code>images/widget-separator.layout</code></summary>

```
// 640x120: Separator
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "orientation: horizontal;"; }
        Column {
            use frame;
            gap: 8px;
            justify: center;
            Label { text: "above"; }
            Separator { color: muted; }
            Label { text: "below"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "orientation: vertical;"; }
        Row {
            use frame;
            gap: 12px;
            align: center;
            justify: center;
            Label { text: "left"; }
            Separator { orientation: vertical; length: 40px; color: muted; }
            Label { text: "right"; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `orientation` | [§ 9.34](#934-orientation) |
| `thickness` | [§ 9.47](#947-thickness) |
| `length` | [§ 9.25](#925-length) |
| `color` | [§ 9.8](#98-color) |

**Groups**: layout. `color` is that of the line: it is not inherited.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: line `border`.

In a `ContextMenu` or a `Menu` (§ 7.9), it is horizontal, across the menu inside its `padding`, in
a row of the height of its `thickness` plus 8 px, with the line in the middle. Its `orientation`,
its `length` and its layout group have no effect there; it has no event and no state.

### 8.16 `Slider`

Number chosen by dragging. A triangle at each end distinguishes it from a `TextEdit`; the value is
between them. Its `auto` size is 110 px × 16 px, plus the `padding`.

![Slider](images/widget-slider.svg)

<details>
<summary><code>images/widget-slider.layout</code></summary>

```
// 640x100: Slider
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text-align: left;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 100; value: 70; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text-align: center;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 100; value: 70; text-align: center; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `min`, `max` | [§ 9.29](#929-min-max) |
| `step` | [§ 9.42](#942-step) |
| `value` | [§ 9.51](#951-value) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groups**: layout, text.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | press, then each move | value, number | floating point |
| `release` | end of the drag | last value, number | floating point |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`. Both states last until the end of the drag.

**Colors**: border `border`, triangles `muted`, value `color`.

`value` is displayed as it is: it is for the host to round it.

### 8.17 `Spacer`

Empty space, usually with `grow: 1;` to push its neighbors apart.

![Spacer](images/widget-spacer.svg)

<details>
<summary><code>images/widget-spacer.layout</code></summary>

```
// 640x190: Spacer
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Spacer {{ grow: 1; }} between A and B"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Spacer { grow: 1; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Spacer {{ width: 60px; }} between A and B"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Spacer { width: 60px; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

**Groups**: layout.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

### 8.18 `Splitter`

Line to drag between two children of a `Row` or a `Column` (elsewhere: warning when drawing). It
takes the whole length of the cross axis.

![Splitter](images/widget-splitter.svg)

<details>
<summary><code>images/widget-splitter.layout</code></summary>

```
// 640x140: Splitter
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Row: dragging it changes the width of A"; }
        Row {
            use frame;
            Item { text: "A"; width: 120px; }
            Splitter { color: muted; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Column: dragging it changes the height of A"; }
        Column {
            use frame;
            Item { text: "A"; height: 30px; }
            Splitter { color: muted; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `thickness` | [§ 9.47](#947-thickness) |
| `color` | [§ 9.8](#98-color) |

**Groups**: layout. `color` is that of the line: it is not inherited, and `muted` replaces it under
the pointer, unless a state block writes it (§ 5.11).

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | each move | size of the resized node, in px | floating point |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`. Both states last until the end of the drag.

**Colors**: line `border`, `muted` under the pointer or during the drag.

Dragging it changes the size of the previous node, or of the next one if only the previous one grows
(`grow`), between its `min-*` and `max-*` bounds; the nodes that grow give or take the space. The
chosen size wins over `flex`, `width` or `height`, until their value changes; the node no longer
grows, and gives way if space is short.

### 8.19 `Stack`

Stacks its children, the last one on top, each one placed by its `anchor`, `x` and `y`. Its `auto`
size is that of its largest visible child.

![Stack](images/widget-stack.svg)

<details>
<summary><code>images/widget-stack.layout</code></summary>

```
// 640x190: Stack
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "children placed by anchor, x and y, the last one on top"; }
        Stack {
            use frame;
            Item { text: "anchor: center;"; anchor: center; width: 220px; height: 90px; }
            Item { text: "anchor: top-right;"; tint: $teal; anchor: top-right; }
            Item {
                text: "anchor: center; x: 90px; y: 40px;";
                tint: $violet;
                anchor: center;
                x: 90px;
                y: 40px;
            }
        }
    }
}
```

</details>

**Groups**: layout, text (inherited by the children), decoration. The children have `anchor`, `x`
and `y` in addition to the rest.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

A child does not necessarily hide those behind it from the pointer: see § 12.3.

### 8.20 `Tab`

Tab of a `Tabs`: its title in the bar, and its page, its single child, shown when the tab is the
chosen one (§ 8.21). A `Tab` is only written in a `Tabs`.

![Tab](images/widget-tab.svg)

<details>
<summary><code>images/widget-tab.layout</code></summary>

```
// 640x150: Tab
import "shared/doc.layout";

// Tabs drawn as pills: the :checked block replaces the mark.
style pill {
    rounding: 4px;
    :checked { background: primary; color: $white; border: 0; }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "default mark of the chosen tab"; }
        Tabs {
            use frame;
            Tab { title: "Mixer"; Label { text: "Mixer page"; margin: 8px 0; } }
            Tab { title: "Editor"; Label { text: "Editor page"; margin: 8px 0; } }
            Tab { title: "Disabled"; enabled: false; Label { text: "Never chosen"; } }
        }
    }
    Column {
        use cell;
        Label { use caption; text: ":checked {{ background: primary; color: $white; border: 0; }}"; }
        Tabs {
            use frame;
            gap: 4px;
            Tab { title: "Mixer"; use pill; Label { text: "Mixer page"; margin: 8px 0; } }
            Tab { title: "Editor"; use pill; Label { text: "Editor page"; margin: 8px 0; } }
            Tab { title: "Disabled"; use pill; enabled: false; Label { text: "Never chosen"; } }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `title` | [§ 9.48](#948-title) |
| `min-width`, `max-width` | [§ 9.30](#930-min--max-) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groups**: text (inherited by the page).

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`, `:disabled`, `:checked`.

**Colors**: title `color`, mark of the chosen tab `primary`.

The rectangle of a `Tab` is its place in the bar: its title in its `padding`, centered unless the
`Tab` writes `text-align`, truncated if the place is narrower than the title (`max-width`). The
page is placed by the `Tabs`, under the bar: it is not over its `Tab`, which is hovered only when
the pointer is over its place, and a click in the page does not go up to it (§ 12.3). A
`ContextMenu` written in a `Tab` opens with a click on its place.

The chosen tab has a mark: a line of the color `primary`, 2 px thick, at the bottom of its place,
over the line of the bar. A `:checked` block that writes `border` or one of its sides replaces it.

A disabled `Tab` (§ 9.12) is not chosen by a click; its page, if it is shown, is disabled too. A
`Tab` that is not `visible` has no place in the bar, and its page is never shown. A second visible
child of a `Tab` is ignored, with a warning.

### 8.21 `Tabs`

Tabs: a bar with the title of each `Tab`, from left to right, then the page of the chosen tab under
the bar. A click on a tab chooses it.

![Tabs](images/widget-tabs.svg)

<details>
<summary><code>images/widget-tabs.layout</code></summary>

```
// 640x170: Tabs
import "shared/doc.layout";

// Three tabs and their pages.
component Settings($chosen) {
    Tabs {
        use frame;
        value: $chosen;
        Tab {
            title: "General";
            Column {
                padding: 8px 0;
                gap: 6px;
                Toggle { text: "Loop"; value: true; }
                Toggle { text: "Metronome"; value: false; }
            }
        }
        Tab {
            title: "Audio";
            Column {
                padding: 8px 0;
                gap: 6px;
                Label { text: "Volume"; }
                Slider { value: 70; }
            }
        }
        Tab {
            title: "MIDI";
            Column {
                padding: 8px 0;
                Label { text: "No device"; color: muted; }
            }
        }
    }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: 0;"; }
        Settings { chosen: 0; }
    }
    Column {
        use cell;
        Label { use caption; text: "value: 1;"; }
        Settings { chosen: 1; }
    }
}
```

</details>

| Property | § |
|---|---|
| `value` | [§ 9.51](#951-value) |
| `gap` | [§ 9.18](#918-gap) |

**Groups**: layout, text (inherited by the tabs), decoration.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | click on a tab other than the chosen one | index of the tab, integer | integer type, or floating point |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: line of the bar `border`.

The children of a `Tabs` are `Tab` nodes, written or generated by `for` and `if`, and possibly a
`ContextMenu`, an `Overlay` or a `Dialog`. Any other child is an error on loading, as is a `Tab`
outside a `Tabs`. A tab is designated by its index among the `Tab` nodes, from 0, in writing order.

**Chosen tab.** Without `value` (or with `null`), the engine keeps it: the first tab at first, then
the one chosen by a click, which `change` signals to the host. With `value`, the host keeps it, as
for a `Combo` (§ 9.51): a click only emits `change`, and the page changes when the host has
modified its data. `value` is brought back within the bounds of the tabs. If the chosen tab is not
visible, the first visible one is shown. A static output shows the tab of `value`, otherwise the
first one.

The tab kept by the engine follows the path of the `Tabs`, like a scroll position (§ 5.6);
it is kept when the layout is loaded again, not from one run to the next. A host that must keep it,
or choose the tab itself, writes `value`.

**Bar and page.** The places of the tabs follow one another from the left, separated by `gap`, all
with the height of the tallest one. A line of the color `border`, 1 dpx thick, crosses the bottom of
the bar, under the tabs. The page of the chosen tab fills the rest of the content of the `Tabs`,
its `margin` deducted. The `auto` size of the `Tabs` is that of the bar and of its largest page:
all the pages of the visible tabs are measured, so that the size does not change from one tab to
the other, but only the page shown is drawn and receives the pointer.

### 8.22 `TextEdit`

Text input, on one or several lines. Its `auto` size is 150 px × 16 px, on one line as on several,
plus the `padding` (`3px 5px`, that is 160 px × 22 px).

![TextEdit](images/widget-textedit.svg)

<details>
<summary><code>images/widget-textedit.layout</code></summary>

```
// 640x120: TextEdit
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "multiline: false;"; }
        Row {
            use frame centered;
            TextEdit { value: "Autumn Leaves"; width: 180px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "multiline: true;"; }
        Row {
            use frame centered;
            TextEdit {
                multiline: true;
                value: "First line\nSecond line";
                width: 180px;
                height: 44px;
            }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `value` | [§ 9.51](#951-value) |
| `multiline` | [§ 9.31](#931-multiline) |
| `placeholder` | [§ 9.37](#937-placeholder) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groups**: layout, text.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | each modification | whole text, string | `std::string` |
| `submit` | Enter key, except `multiline` | whole text, string | `std::string` |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`, `:focus` while it has the focus.

**Colors**: border `border`, all its sides `primary` with the focus, unless a `:focus` block writes
its `border` or a `border-*`; selection `primary` at 35%; text and caret `color`;
`placeholder` `muted`; scroll bars like those of a `Scroll`.

On a single line, the text is vertically centered and a line break becomes a space. When
`multiline`, it starts at the top, without automatic wrapping; scroll bars appear when it overflows
(interactive output), and the `padding` scrolls with it. A tab becomes four spaces. Escape removes
the focus.

**After `submit`.** As long as it has the focus, a `TextEdit` shows the text being edited, not
`value`. The only exception is the frame that follows a `submit` handled by `on submit`: if the
action has left a `value` different from the text, `value` replaces it, with the caret at its end,
and the focus stays. The host can thus empty the field, or correct what was typed:

```
TextEdit { value: $message; on change: set_message($value); on submit: send(); }
```

Without `on change`, the host does not know the text before `submit`: if the action does not write
it in the data, the field goes back to the former `value`.

### 8.23 `Toggle`

Check box, with an optional text. A 13 px box, on the left and centered in height, is filled (color
`box-color`) when the value is true. The text is placed 5 px further; clicking on it is
the same as clicking on the box.

![Toggle](images/widget-toggle.svg)

<details>
<summary><code>images/widget-toggle.layout</code></summary>

```
// 640x100: Toggle
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: false;"; }
        Row {
            use frame centered;
            Toggle { text: "Loop"; value: false; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: true;"; }
        Row {
            use frame centered;
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "without text"; }
        Row {
            use frame centered;
            Toggle { value: true; }
        }
    }
}
```

</details>

| Property | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `value` | [§ 9.51](#951-value) |
| `box-color` | [§ 9.5](#95-box-color) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |

**Groups**: layout, text.

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | click | new state, boolean | `bool` |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`, `:checked` while its `value` is `true`. A state
changes the box by its `box-color` once checked, by its `color` otherwise.

**Colors**: box `color` at 40%, `box-color` once checked, `primary` by default; text `color`.

### 8.24 `Tooltip`

Text box shown near the pointer when it stays over a node that has a `tooltip` (§ 9.50). `Tooltip`
is only written as a type style, which gives the appearance of all the tooltips; written as a node,
it is an error on loading.

```
style Tooltip {
    background: control;
    padding: 4px 8px;
    rounding: 4px;
    font: ui 11px;
}

Button {
    icon: play;
    tooltip: "Play (Space)";
    on click: transport_play();
}
Label { text: $name; tooltip: "Track {$index}\n{$path}"; }
```

**Node.** The tooltip shown is that of the deepest hovered node (§ 5.11) whose `tooltip` is not
empty. There is therefore none as long as the list of a `Combo` or a context menu is open, nor as
long as the left button is held down (press, drag of a `Slider`, of a `Splitter` or of a `Dialog`);
only the topmost `Overlay`, or the `Dialog` under the pointer, shows one.

**Display.** The tooltip appears when the pointer has stayed over the node for 500 ms, without
moving, without wheel and without key. It disappears when the pointer leaves the node, and on a
press, the wheel or a key; after a press, it only comes back once the pointer has left the node.
While a tooltip is shown, or less than 300 ms after it has disappeared, the tooltip of another node
appears without delay. A text that changes while it is shown is updated in place; an empty text
hides it. The delays are those of the engine, not of the file.

**Place.** Its top left corner is 16 px under the pointer, at the same abscissa. It always stays
entirely in the root: it moves to the left if it goes beyond on the right, and goes above the
pointer if it does not fit under it and there is more room above. Once shown, it does not move: it
does not follow the pointer.

**Content.** The text of `tooltip`, one line per `\n`, inside the `padding`. No automatic wrapping:
a line wider than `max-width`, or than the root, is truncated with "…". The `px` and the font
follow the `zoom` of the node. With `markup` on the node, its tags change the appearance of its
words (§ 9.28).

**Drawing.** In front of everything: root, `Dialog`, `Overlay`, list of a `Combo` and context menu
(it does not appear when one of the last two is open). It does not take the pointer: the hover and
the clicks stay those of the nodes under it.

A static output draws no tooltip (§ 14.3).

| Property | § |
|---|---|
| `min-*`, `max-*` | [§ 9.30](#930-min--max-) |
| `letter-spacing` | [§ 9.26](#926-letter-spacing) |

**Groups**: text, decoration.

No event.

**State blocks**: none.

**Colors**: background `background`, border `border`, text `color`.

### 8.25 `Tree`

Tree: its `TreeItem` nodes, one row under the other, the sub-items of an open item under it,
indented.

![Tree](images/widget-tree.svg)

<details>
<summary><code>images/widget-tree.layout</code></summary>

```
// 640x170: Tree
import "shared/doc.layout";

// Two groups of tracks and a track; the first group opened by `open`.
component Session($open) {
    Tree {
        use frame;
        TreeItem {
            text: "Drums";
            icon: "folder";
            open: $open;
            TreeItem { text: "Kick"; icon: "music"; }
            TreeItem { text: "Snare"; icon: "music"; selected: true; }
            TreeItem { text: "Hats"; icon: "music"; }
        }
        TreeItem {
            text: "Keys";
            icon: "folder";
            TreeItem { text: "Piano"; icon: "music"; }
        }
        TreeItem { text: "Click"; icon: "music"; }
    }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "closed at first"; }
        Session { open: false; }
    }
    Column {
        use cell;
        Label { use caption; text: "open: true; on Drums, Snare selected"; }
        Session { open: true; }
    }
}
```

</details>

| Property | § |
|---|---|
| `gap` | [§ 9.18](#918-gap) |

**Groups**: layout, text (inherited by the items), decoration.

**Events**: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`; `:pressed` with an `on click`.

**Colors**: none of its own, those of its items.

The children of a `Tree` are `TreeItem` nodes, written or generated by `for`, `if` and components,
and possibly a `ContextMenu`, an `Overlay` or a `Dialog`. Any other child is an error on loading,
as is a `TreeItem` outside a `Tree` or another `TreeItem`.

**Rows.** The visible items follow one another from the top in reading order, each one followed by
its sub-items when it is open, separated by `gap`. Each row takes the whole width of the content of
the `Tree`, and its measured height. The `auto` size of the `Tree` is that of its rows: the widest
one, and the sum of their heights; it changes when an item is opened or closed. A `Tree` does not
scroll: a long tree is put in a `Scroll` (§ 8.14).

**Depth.** A tree of the data, of any depth, is drawn by a component that instantiates itself in its
root (§ 5.4):

```
component Folder($folder) {
    TreeItem {
        text: $folder.name;
        for $child in $folder.children {
            Folder { folder: $child; }
        }
    }
}

Tree {
    for $folder in $folders {
        Folder { folder: $folder; }
    }
}
```

All the items are built at each frame, open or not: a very large tree is costly (§ 16).

### 8.26 `TreeItem`

Item of a `Tree`: its row, with an arrow, an icon and a text, then its sub-items, the `TreeItem`
nodes that it contains, shown under it when it is open. A `TreeItem` is only written in a `Tree` or
in another `TreeItem`.

![TreeItem](images/widget-treeitem.svg)

<details>
<summary><code>images/widget-treeitem.layout</code></summary>

```
// 640x130: TreeItem
import "shared/doc.layout";

// Selection drawn by a :checked block instead of the default background.
style chosen {
    :checked { background: primary; color: $white; }
}

// A track: its name, then its mute Toggle at the right edge of the row.
component Track($name, $selected, $muted, $look) {
    TreeItem {
        text: $name;
        icon: "music";
        selected: $selected;
        use $look;
        Spacer { grow: 1; }
        Toggle { text: "Mute"; value: $muted; }
    }
}

// A group with two tracks, the first one selected.
component Group($look) {
    Tree {
        use frame;
        TreeItem {
            text: "Drums";
            icon: "folder";
            open: true;
            Track { name: "Kick"; selected: true; muted: false; look: $look; }
            Track { name: "Snare"; selected: false; muted: true; look: $look; }
        }
    }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "children of the row, default selection"; }
        Group { }
    }
    Column {
        use cell;
        Label { use caption; text: ":checked {{ background: primary; color: $white; }}"; }
        Group { look: chosen; }
    }
}
```

</details>

| Property | § |
|---|---|
| `text` | [§ 9.44](#944-text) |
| `markup` | [§ 9.28](#928-markup) |
| `text-decoration` | [§ 9.46](#946-text-decoration) |
| `icon` | [§ 9.20](#920-icon) |
| `icon-size` | [§ 9.21](#921-icon-size) |
| `gap` | [§ 9.18](#918-gap) |
| `open` | [§ 9.33](#933-open-open-on) |
| `selected` | [§ 9.39](#939-selected) |
| `height` | [§ 9.53](#953-width-height) |
| `min-height`, `max-height` | [§ 9.30](#930-min--max-) |
| `visible` | [§ 9.52](#952-visible) |
| `enabled` | [§ 9.12](#912-enabled) |
| `tooltip` | [§ 9.50](#950-tooltip) |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) |
| `background`, `background-*` | [§ 9.3](#93-background-background-) |
| `border`, `border-*` | [§ 9.4](#94-border-border-) |
| `rounding` | [§ 9.38](#938-rounding) |

**Groups**: text (inherited by its row and its sub-items).

| Event | When | `$value` | C++ parameter |
|---|---|---|---|
| `change` | click on its arrow, double click on its row | new open state, boolean | `bool` |

In addition: `click`, `right-click`, `double-click`.

**State blocks**: `:hover`, `:pressed`, `:disabled`, `:checked`.

**Colors**: text and icon `color`, arrow `muted`, selection `primary` at 30 % opacity.

**Row.** The rectangle of a `TreeItem` is its row, placed by the `Tree`: its whole width, and the
height of its content in its `padding`. In the content, from the left: one step per level, the
width of the arrow and `gap` (none for an item of the `Tree` itself), the place of the arrow, as
wide as the font size, then the `icon` and the `text`, each one after `gap`. The children that are
not `TreeItem` nodes follow in a row, after `gap`, vertically centered: a `Spacer { grow: 1; }`
pushes the next ones to the right edge. The text is always after the arrow and the icon, truncated
with "…" when the row is too narrow.

The sub-items are rows of the `Tree`, under the row of their item, which is not over them: the hover
of a sub-item does not go up to its `TreeItem`, and a click in a sub-item goes up to the `Tree`
without going through it (§ 12.3). A `ContextMenu` written in a `TreeItem` opens with a click on its
row.

**Arrow.** An item that has visible sub-items has an arrow, a triangle of the color `muted`,
pointing to the right when the item is closed, down when it is open; the other items keep its place,
empty, so that the texts of a level are aligned. A click on the arrow opens or closes the item, as
does a double click elsewhere on its row; the `click` of the row is emitted in both cases.

**Open state.** Without `open` (or with `null`), the engine keeps it: closed at first, then opened
or closed by the user, `change` telling the host. With `open`, the host keeps it, as `value` for a
`Tabs` (§ 8.21): a click only emits `change`, and the sub-items are shown when the host has
modified its data. The state kept by the engine follows the path of the item, like the tab of a
`Tabs` (§ 5.6); it is kept when the layout is loaded again, not from one run to the next. A static
output shows the sub-items of the items whose `open` is `true`.

**Selection.** The engine selects nothing: the host writes `selected` from its data, and changes it
on `click`, for example. A selected item is in the state `:checked`; without a `:checked` block that
writes `background`, its row has a background of the color `primary` at 30 % opacity, with its
`rounding`.

A disabled `TreeItem` (§ 9.12) is neither opened nor closed by the user; its sub-items, if they are
shown, are disabled too. A `TreeItem` that is not `visible` has no row, and neither have its
sub-items.

## 9. Properties

The properties and their sections are in alphabetical order. A section that gathers several of them
is at the place of the first one of its title.

| Property | § | Role |
|---|---|---|
| `align` | [§ 9.1](#91-align) | place of the children on the cross axis |
| `anchor` | [§ 9.2](#92-anchor) | place in a `Stack`, or of a `Dialog` in the root |
| `background` | [§ 9.3](#93-background-background-) | shorthand of the `background-*` |
| `background-color` | [§ 9.3](#93-background-background-) | background color |
| `background-image` | [§ 9.3](#93-background-background-) | background images |
| `background-origin` | [§ 9.3](#93-background-background-) | area in which the background images are placed |
| `background-position` | [§ 9.3](#93-background-background-) | place of the background images |
| `background-position-x` | [§ 9.3](#93-background-background-) | place of the background images, horizontal |
| `background-position-y` | [§ 9.3](#93-background-background-) | place of the background images, vertical |
| `background-repeat` | [§ 9.3](#93-background-background-) | repeat of the background images |
| `background-size` | [§ 9.3](#93-background-background-) | size of the background images |
| `border`, `border-*` | [§ 9.4](#94-border-border-) | border, of all the sides or of one |
| `box-color` | [§ 9.5](#95-box-color) | color of the box of a checked `Toggle` |
| `cell-height` | [§ 9.6](#96-cell-height) | height of the rows of a `Grid` |
| `checked` | [§ 9.7](#97-checked) | check mark of a `MenuItem` |
| `color` | [§ 9.8](#98-color) | color of the text, of the icons or of the line |
| `columns` | [§ 9.9](#99-columns) | number of columns of a `Grid` |
| `content-align` | [§ 9.10](#910-content-align) | place of the content of a `Button` |
| `direction` | [§ 9.11](#911-direction) | scrolling axes of a `Scroll` |
| `enabled` | [§ 9.12](#912-enabled) | node usable or not |
| `fit` | [§ 9.13](#913-fit) | place of the image in an `Image` |
| `flex` | [§ 9.14](#914-flex) | shorthand of `flex-grow`, `flex-shrink` and `flex-basis` |
| `flex-basis` | [§ 9.15](#915-flex-basis) | size before the sharing of the free space |
| `flex-grow` | [§ 9.19](#919-grow-flex-grow) | share of the free space |
| `flex-shrink` | [§ 9.16](#916-flex-shrink) | share of the reduction when space is missing |
| `font` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | shorthand of `font-name`, `font-weight`, `font-style` and `font-size` |
| `font-name` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | font family |
| `font-size` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | font size |
| `font-style` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | italic or not |
| `font-weight` | [§ 9.17](#917-font-font-name-font-size-font-style-font-weight) | regular or bold |
| `gap` | [§ 9.18](#918-gap) | space between the children |
| `grow` | [§ 9.19](#919-grow-flex-grow) | shorthand of `flex: N 0 auto;` |
| `height` | [§ 9.53](#953-width-height) | height of the node |
| `icon` | [§ 9.20](#920-icon) | icon shown |
| `icon-size` | [§ 9.21](#921-icon-size) | size of the icon of a `Button` or a `TreeItem` |
| `image` | [§ 9.22](#922-image) | image shown |
| `items` | [§ 9.23](#923-items) | choices of a `Combo` |
| `justify` | [§ 9.24](#924-justify) | distribution of the children on the main axis |
| `length` | [§ 9.25](#925-length) | length of a `Separator` |
| `letter-spacing` | [§ 9.26](#926-letter-spacing) | space between the letters |
| `margin`, `margin-*` | [§ 9.27](#927-margin-margin-) | space around the node |
| `markup` | [§ 9.28](#928-markup) | tags in the texts of the node |
| `max` | [§ 9.29](#929-min-max) | upper bound of a `Slider` |
| `max-height` | [§ 9.30](#930-min--max-) | maximum height |
| `max-width` | [§ 9.30](#930-min--max-) | maximum width |
| `min` | [§ 9.29](#929-min-max) | lower bound of a `Slider` |
| `min-height` | [§ 9.30](#930-min--max-) | minimum height |
| `min-width` | [§ 9.30](#930-min--max-) | minimum width |
| `multiline` | [§ 9.31](#931-multiline) | `TextEdit` on several lines |
| `opacity` | [§ 9.32](#932-opacity) | opacity of the text, of the icon or of the image |
| `open` | [§ 9.33](#933-open-open-on) | sub-items of a `TreeItem` shown, `ContextMenu` open |
| `open-on` | [§ 9.33](#933-open-open-on) | click that opens a `ContextMenu` |
| `orientation` | [§ 9.34](#934-orientation) | direction of a `Separator` |
| `overflow` | [§ 9.35](#935-overflow) | what becomes of a text that is too wide |
| `padding`, `padding-*` | [§ 9.36](#936-padding-padding-) | space between the edge and the content |
| `placeholder` | [§ 9.37](#937-placeholder) | text shown by an empty `TextEdit` |
| `rounding` | [§ 9.38](#938-rounding) | radius of the corners |
| `selected` | [§ 9.39](#939-selected) | `TreeItem` selected by the host |
| `shortcut` | [§ 9.40](#940-shortcut) | keys shown by a `MenuItem` |
| `size` | [§ 9.41](#941-size) | size of an `Icon` |
| `step` | [§ 9.42](#942-step) | gap between two values of a `Slider` |
| `stroke` | [§ 9.43](#943-stroke) | thickness of the strokes of an `Icon` |
| `text` | [§ 9.44](#944-text) | text shown |
| `text-align` | [§ 9.45](#945-text-align) | alignment of the text |
| `text-decoration` | [§ 9.46](#946-text-decoration) | lines under, over or through the text |
| `thickness` | [§ 9.47](#947-thickness) | thickness of a `Separator` or of a `Splitter` |
| `title` | [§ 9.48](#948-title) | text of the title bar of a `Dialog` |
| `title-background` | [§ 9.49](#949-title-background) | background of the title bar of a `Dialog` |
| `tooltip` | [§ 9.50](#950-tooltip) | text of the tooltip of the node |
| `value` | [§ 9.51](#951-value) | value shown by a control |
| `visible` | [§ 9.52](#952-visible) | node shown or not |
| `width` | [§ 9.53](#953-width-height) | width of the node |
| `x` | [§ 9.54](#954-x-y) | horizontal offset from `anchor` |
| `y` | [§ 9.54](#954-x-y) | vertical offset from `anchor` |
| `zoom` | [§ 9.55](#955-zoom) | factor on the `px` and the fonts |

A property written on a type that does not accept it is an error on loading. A value of the wrong
type or of the wrong unit is one too, or a warning when drawing if it is only known then; the
property is then ignored (§ 7.1). **Widgets** gives the types on which the property acts; an
inherited property is accepted by all of them. `Tooltip` is not counted in them: it only accepts the
properties of § 8.24.

`null` is accepted by all the properties. A value read from the data may give a keyword, a color or
a name as a string (`"center"`). A property whose values are booleans also accepts a number, true
when it is not 0; a string is not a boolean, except for `visible` and `enabled`, which read any
value like an `if` (§ 5.5).

An icon name is registered, a font family and an image name are loaded by the host before loading
(§ 13.2); the only color names are the six colors of the engine (`border`, `primary`…, § 11.2).

### 9.1 `align`

- **Values**: `start`, `center`, `end`, `stretch`
- **Widgets**: `Row`, `Column`

Place of the children on the cross axis: the vertical in a `Row`, the horizontal in a `Column`.
`stretch` gives all the space to the children whose size is `auto` on that axis.

![align](images/align.svg)

<details>
<summary><code>images/align.layout</code></summary>

```
// 640x140: align
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "align: stretch;"; }
        Row {
            use frame;
            gap: 6px;
            align: stretch;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "align: start;"; }
        Row {
            use frame;
            gap: 6px;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "align: center;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "align: end;"; }
        Row {
            use frame;
            gap: 6px;
            align: end;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; height: 50px; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.2 `anchor`

- **Values**: `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom`,
  `bottom-right`
- **Widgets**: child of a `Stack`, `Dialog`

Place of the node in the space inside the `padding` of its `Stack`, or of a `Dialog` in the root.
Accepted on the other nodes, where it has no effect.

![anchor](images/anchor.svg)

<details>
<summary><code>images/anchor.layout</code></summary>

```
// 640x190: anchor
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "anchor, in a Stack"; }
        Stack {
            use frame;
            Item { text: "top-left"; anchor: top-left; }
            Item { text: "top"; anchor: top; }
            Item { text: "top-right"; anchor: top-right; }
            Item { text: "left"; anchor: left; }
            Item { text: "center"; tint: $violet; anchor: center; }
            Item { text: "right"; anchor: right; }
            Item { text: "bottom-left"; anchor: bottom-left; }
            Item { text: "bottom"; anchor: bottom; }
            Item { text: "bottom-right"; anchor: bottom-right; }
        }
    }
}
```

</details>

### 9.3 `background`, `background-*`

- **Properties**: `background`, `background-color`, `background-image`, `background-position`,
  `background-position-x`, `background-position-y`, `background-size`, `background-repeat`,
  `background-origin`
- **Values**: color, or images and color, see below
- **Widgets**: `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Overlay`, `Dialog`, `Button`,
  `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`, `Menu`, `MenuItem`

Fill of the rectangle of the node, rounded by `rounding`. That of an `Overlay` covers the whole
root.

![background](images/background.svg)

<details>
<summary><code>images/background.layout</code></summary>

```
// 640x110: background
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "background: $teal;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $teal;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "background: #2f5fb3;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: #2f5fb3;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "background: rgb(60, 198, 180, 0.4);"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: rgb(60, 198, 180, 0.4);
                Label { text: "Row"; }
            }
        }
    }
}
```

</details>

#### Properties

As in CSS, the background of a node is a color under any number of images, and `background` is the
**shorthand** of the properties that describe them, with the names, the values and the initial
values of CSS:

| Property | Values | Initial value |
|---|---|---|
| `background-color` | color (§ 11.1) | transparent |
| `background-image` | image, as `image` (§ 9.22); `null`: none | `null` |
| `background-position` | shorthand of `background-position-x` and `background-position-y` | `0% 0%` |
| `background-position-x` | `left`, `center`, `right`, length or `%`; `left` or `right`, then a length or `%` | `0%` |
| `background-position-y` | `top`, `center`, `bottom`, length or `%`; `top` or `bottom`, then a length or `%` | `0%` |
| `background-size` | `cover`, `contain`; `width`, or `width height`: length, `%` or `auto` | `auto` |
| `background-repeat` | `repeat`, `repeat-x`, `repeat-y`, `no-repeat` | `repeat` |
| `background-origin` | `padding-box`, `content-box` | `padding-box` |

```
Column {
    background: #202020;                                    // color alone
}

Column {
    background:
        image("images/logo.png") right 8px bottom 8px / 48px no-repeat,
        image("images/wood.png"),                           // repeated from the top left corner
        #202020;
}

Button {
    background-image: image("images/key.png");              // color of the type kept
    background-size: cover;
    background-position: center;
    :hover { background-color: $blue; }                     // image kept
    :pressed { background-position: center 1px; }
    on click: play();
}
```

The lengths are in `px` or `dpx`. The images are drawn over the color, under the border and the
content; the color is seen where they do not cover it.

#### Place and size

- **Area**: the images are placed in the rectangle given by `background-origin`: the whole node for
  `padding-box`, the inside of its `padding` for `content-box`. There is no `border-box`: the border
  takes no space (§ 7.2), it would be the same as `padding-box`. For an `Overlay`, the node is the
  whole root.
- **Size**: `auto` is the natural size of the image (§ 8.8). A dimension that is `auto` or not
  written follows the proportions; `%` refers to the area. `cover` and `contain` keep the
  proportions, as in § 9.13; `100% 100%` stretches the image to the area.
- **Position**: a length is the distance from the left or from the top. After a side, it is the
  distance from that side, inwards: `right 8px bottom 8px`. `%` puts the same point of the image and
  of the area together: `100%` is `right`, `50%` is `center`. Negative values are allowed.
- **Notation of `background-position`**: one value, the other axis being `center`; two values,
  `x y`, where two keywords may be in any order (`top right`); three or four values, each side
  followed by its distance (`right 8px center`). With two values, `left 8px` is therefore `x` then
  `y`.
- **Repeat**: from its place, on both axes or on a single one, up to the edges of the node,
  `padding` included.
- Color and images are cut at the rectangle of the node and at its corners (`rounding`). They never
  change its size.

![background-image](images/background-image.svg)

<details>
<summary><code>images/background-image.layout</code></summary>

```
// 640x330: background-image, position, size and repeat
import "shared/doc.layout";

$landscape = image("shared/landscape.png");
$logo = image("shared/logo.png");
$dots = image("shared/dots.png");

Column #main {
    padding: 16px;
    gap: 12px;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "background: $dots, $blue;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $dots, $blue;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "background: $landscape center / cover;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $landscape center / cover;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "background: $logo center / contain no-repeat $panel;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo center / contain no-repeat $panel;
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "position: right 8px bottom 8px;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo right 8px bottom 8px / 32px no-repeat $panel;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "repeat: repeat-x;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo left / 24px repeat-x $panel;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "origin: content-box;"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                padding: 12px;
                background: $logo right top / 24px no-repeat content-box $panel;
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "three layers"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background: $logo right 8px bottom 8px / 32px no-repeat, $dots, $landscape center / cover;
            }
        }
        Column {
            use cell;
            Label { use caption; text: "background-image, background-size, …"; }
            Row {
                flex: 1 1 0;
                rounding: 6px;
                background-color: $panel;
                background-image: $logo, $logo, $logo;
                background-position: left 8px center, center, right 8px center;
                background-size: 24px, 40px;
                background-repeat: no-repeat;
            }
        }
    }
}
```

</details>

#### Several images

`background-image: image("a.png"), image("b.png");` draws several images, separated by commas: the
first one in front, the last one at the back. Their number is that of `background-image`. The other
properties, except `background-color`, are lists too: the first value goes with the first image, and
so on. A list that is too short starts again from its first value: a single value goes for all the
images. The values in excess are ignored. A `null` image keeps its place in the list and is not
drawn.

#### Shorthand

`background: layer, layer, …;`, each layer being
`[image] [position [/ size]] [repeat] [origin] [color]`:

- The parts of a layer are in any order, all optional, at least one being written; a size is written
  after a position, separated by `/`. The color is only allowed in the last layer.
- As in CSS, a part that is not written is set back to its initial value, that of the table above
  and not the fallback of the type: `background: $blue;` removes the images, and
  `background: image("a.png");` makes the color transparent. To change only one of them, for example
  in a state block, write its own property.
- In `background`, a lone name (`primary`) or a string is always a color. An image loaded by the
  host is given by its name in `background-image`.
- A variable may hold parts of a layer, but neither `,` nor `/`.

In this document, "a block writes its `background`" also stands for any of these properties.

### 9.4 `border`, `border-*`

- **Properties**: `border`, `border-top`, `border-right`, `border-bottom`, `border-left`
- **Values**: `thickness color`, or `thickness` alone; `0`: none
- **Widgets**: `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Button`, `Dialog`, `Combo`, `Slider`,
  `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`

Line drawn inside the node, along its edge, without taking space (§ 7.2). A uniform border follows
the rounded corners; a per-side border is a straight line. `1px` grows with the scale and the
`zoom`, `1dpx` remains one output pixel. A missing color is the inherited text color. `border` is a
shorthand for the four sides (§ 5.3); a written side only replaces its own side.

![border](images/border.svg)

<details>
<summary><code>images/border.layout</code></summary>

```
// 640x110: border
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "border: 1px muted;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border: 1px muted;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "border: 3px $amber;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border: 3px $amber;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "border-bottom: 2px $teal;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border-bottom: 2px $teal;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "border-left: 4px red;"; }
        Row {
            use frame centered;
            Row {
                use box;
                border-left: 4px $red;
                Label { text: "Row"; }
            }
        }
    }
}
```

</details>

### 9.5 `box-color`

- **Values**: color
- **Widgets**: `Toggle`

Color that fills the box when `value` is `true`. The frame of the unchecked box is not concerned: it
follows `color` (§ 8.23).

![box-color](images/box-color.svg)

<details>
<summary><code>images/box-color.layout</code></summary>

```
// 640x100: box-color
import "shared/doc.layout";

style warning {
    box-color: $amber;
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "box-color: primary;"; }
        Row {
            use frame centered;
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "box-color: $amber;"; }
        Row {
            use frame centered;
            Toggle { use warning; text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "box-color: $amber; value: false;"; }
        Row {
            use frame centered;
            Toggle { use warning; text: "Loop"; value: false; }
        }
    }
}
```

</details>

### 9.6 `cell-height`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Grid`

Height of all the rows. It must be written: there is no automatic height.

![cell-height](images/cell-height.svg)

<details>
<summary><code>images/cell-height.layout</code></summary>

```
// 640x150: cell-height
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "cell-height: 24px;"; }
        Grid {
            use frame;
            gap: 6px;
            columns: 2;
            cell-height: 24px;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "cell-height: 36px;"; }
        Grid {
            use frame;
            gap: 6px;
            columns: 2;
            cell-height: 36px;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
        }
    }
}
```

</details>

### 9.7 `checked`

- **Values**: boolean, or `null`
- **Widgets**: `MenuItem`

Check mark of a `MenuItem`, written by the host: `true` draws a check mark in the column of the
icons, in place of the icon, and puts the item in the state `:checked`; `false` draws nothing there.
With `null`, the default, the item has no check mark. As soon as an item of a menu writes `true` or
`false`, the menu keeps the column of the icons, so that the texts stay aligned. The click emits
`click` and closes the menus as for any item: the engine never changes the value, the host writes it
from its data. A choice among several is written the same way, `true` on a single item.

```
MenuItem { text: "Snap to grid"; checked: $snap; on click: toggle_snap(); }
```

### 9.8 `color`

- **Values**: color (§ 11.1)
- **Widgets**: all

Color of the texts and icons of the node and of its descendants, and of a border written without a
color. That of a `Separator` or a `Splitter` is the color of its line: it is not inherited. The
controls (`Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`) do not inherit it either: without a
written value, they take that of the virtual root (§ 10), as in CSS; their descendants inherit
theirs.

![color](images/color.svg)

<details>
<summary><code>images/color.layout</code></summary>

```
// 640x100: color
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "color: $amber; on the Row, color: $teal; on the last Label"; }
        Row {
            use frame;
            color: $amber;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; }
            Label { text: "inherited"; }
            Label { text: "color: teal;"; color: $teal; }
        }
    }
}
```

</details>

### 9.9 `columns`

- **Values**: number
- **Widgets**: `Grid`

Number of columns, of the same width. At least one.

![columns](images/columns.svg)

<details>
<summary><code>images/columns.layout</code></summary>

```
// 640x130: columns
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "columns: 1;"; }
        Grid {
            use frame;
            gap: 6px;
            cell-height: 28px;
            columns: 1;
            Item { text: "1"; }
            Item { text: "2"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "columns: 2;"; }
        Grid {
            use frame;
            gap: 6px;
            cell-height: 28px;
            columns: 2;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "columns: 3;"; }
        Grid {
            use frame;
            gap: 6px;
            cell-height: 28px;
            columns: 3;
            Item { text: "1"; }
            Item { text: "2"; }
            Item { text: "3"; }
            Item { text: "4"; }
            Item { text: "5"; }
            Item { text: "6"; }
        }
    }
}
```

</details>

### 9.10 `content-align`

- **Values**: `center`, `left`
- **Widgets**: `Button`

Place of the content of the `Button`: icon and text, or children. `text-align` written on a `Button`
without children wins.

![content-align](images/content-align.svg)

<details>
<summary><code>images/content-align.layout</code></summary>

```
// 640x100: content-align
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "content-align: center;"; }
        Column {
            use frame;
            justify: center;
            Button { icon: play; text: "Play"; content-align: center; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "content-align: left;"; }
        Column {
            use frame;
            justify: center;
            Button { icon: play; text: "Play"; content-align: left; }
        }
    }
}
```

</details>

### 9.11 `direction`

- **Values**: `vertical`, `horizontal`, `both`
- **Widgets**: `Scroll`

Scrolling axes. On the others, the child has exactly the space of the `Scroll`.

![direction](images/direction.svg)

<details>
<summary><code>images/direction.layout</code></summary>

```
// 640x170: direction
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "direction: vertical;"; }
        Scroll {
            use frame;
            direction: vertical;
            Grid {
                width: 300px;
                columns: 4;
                gap: 6px;
                cell-height: 40px;
                Item { text: "1"; }
                Item { text: "2"; }
                Item { text: "3"; }
                Item { text: "4"; }
                Item { text: "5"; }
                Item { text: "6"; }
                Item { text: "7"; }
                Item { text: "8"; }
                Item { text: "9"; }
                Item { text: "10"; }
                Item { text: "11"; }
                Item { text: "12"; }
                Item { text: "13"; }
                Item { text: "14"; }
                Item { text: "15"; }
                Item { text: "16"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "direction: horizontal;"; }
        Scroll {
            use frame;
            direction: horizontal;
            Grid {
                width: 300px;
                columns: 4;
                gap: 6px;
                cell-height: 40px;
                Item { text: "1"; }
                Item { text: "2"; }
                Item { text: "3"; }
                Item { text: "4"; }
                Item { text: "5"; }
                Item { text: "6"; }
                Item { text: "7"; }
                Item { text: "8"; }
                Item { text: "9"; }
                Item { text: "10"; }
                Item { text: "11"; }
                Item { text: "12"; }
                Item { text: "13"; }
                Item { text: "14"; }
                Item { text: "15"; }
                Item { text: "16"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "direction: both;"; }
        Scroll {
            use frame;
            direction: both;
            Grid {
                width: 300px;
                columns: 4;
                gap: 6px;
                cell-height: 40px;
                Item { text: "1"; }
                Item { text: "2"; }
                Item { text: "3"; }
                Item { text: "4"; }
                Item { text: "5"; }
                Item { text: "6"; }
                Item { text: "7"; }
                Item { text: "8"; }
                Item { text: "9"; }
                Item { text: "10"; }
                Item { text: "11"; }
                Item { text: "12"; }
                Item { text: "13"; }
                Item { text: "14"; }
                Item { text: "15"; }
                Item { text: "16"; }
            }
        }
    }
}
```

</details>

### 9.12 `enabled`

- **Values**: expression (§ 5.5)
- **Widgets**: all, except `ContextMenu`

A disabled node, and all the nodes it contains, stays drawn and keeps its place, but the clicks do
nothing: neither its handlers, nor its controls, nor its context menu. It still takes the pointer:
the click does not go up to the nodes that contain it, nor to those behind it in a `Stack`. It
keeps its tooltip; a `Scroll` still scrolls; the text of a `TextEdit` can still be selected and
copied, not modified. A disabled `MenuItem` or `Menu` is shown, neither highlighted nor chosen, and
opens no submenu (§ 7.9).

`enabled: true;` in a disabled node has no effect: the content cannot be enabled again. The node has
the state `:disabled` (§ 5.11), static output included. Without a `:disabled` block on the outermost
disabled node, the engine draws it with its content at half opacity; with one, the block gives its
appearance, and its content is drawn as it is. `enabled` is not written in a state block.

![enabled](images/enabled.svg)

<details>
<summary><code>images/enabled.layout</code></summary>

```
// 640x110: enabled
import "shared/doc.layout";

style save {
    background: primary;
    color: #ffffff;
    :disabled { background: control; color: muted; }
}

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "enabled: true;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Button { text: "Play"; }
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "enabled: false; on the Row"; }
        Row {
            use frame;
            enabled: false;
            gap: 8px;
            align: center;
            Button { text: "Play"; }
            Toggle { text: "Loop"; value: true; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "enabled: false; with :disabled"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Button { use save; text: "Save"; }
            Button { use save; text: "Save"; enabled: false; }
        }
    }
}
```

</details>

### 9.13 `fit`

- **Values**: `contain`, `cover`, `fill`
- **Widgets**: `Image`

Place of the image in the rectangle of the node, when their proportions differ:

| Value | Proportions | Drawing |
|---|---|---|
| `contain` | kept | whole image, as large as possible, centered; empty space on two sides |
| `cover` | kept | whole rectangle covered, centered; what goes beyond is cut |
| `fill` | lost | image stretched to the rectangle |

`contain` and `cover` also enlarge an image smaller than the rectangle.

![fit](images/fit.svg)

<details>
<summary><code>images/fit.layout</code></summary>

```
// 640x110: fit
import "shared/doc.layout";

$landscape = image("shared/landscape.png");

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "fit: contain;"; }
        Row {
            flex: 1 1 0;
            background: $panel;
            border: 1px border;
            Image { image: $landscape; fit: contain; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "fit: cover;"; }
        Row {
            flex: 1 1 0;
            background: $panel;
            border: 1px border;
            Image { image: $landscape; fit: cover; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "fit: fill;"; }
        Row {
            flex: 1 1 0;
            background: $panel;
            border: 1px border;
            Image { image: $landscape; fit: fill; grow: 1; }
        }
    }
}
```

</details>

### 9.14 `flex`

- **Values**: `grow shrink basis`, or a number written alone, `N`
- **Widgets**: all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` and
  `TreeItem`

Shorthand for `flex-grow`, `flex-shrink` and `flex-basis` (§ 5.3), in a `Row` or a `Column`.
`flex: N;` is the same as `flex: N 0 auto;`: the nodes keep the size of their content and share the
rest. With `flex: N 1 0;`, they share the whole space.

![flex](images/flex.svg)

<details>
<summary><code>images/flex.layout</code></summary>

```
// 640x270: flex
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "A: flex: 1 1 0;  B: flex: 2 1 0;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex: 1 1 0; }
            Item { text: "B"; tint: $teal; flex: 2 1 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "A: flex: 0 0 160px;  B: flex: 1 1 0;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex: 0 0 160px; }
            Item { text: "B"; tint: $teal; flex: 1 1 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "A: flex: 1;  B: flex: 1;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A, longer text"; flex: 1; }
            Item { text: "B"; tint: $teal; flex: 1; }
        }
    }
}
```

</details>

### 9.15 `flex-basis`

- **Values**: length (`px`, `dpx`, `%`), `auto`
- **Widgets**: all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` and
  `TreeItem`

Size on the main axis before the free space is shared or the reduction is made. `auto` is that of
`width` or `height`, otherwise that of the content.

![flex-basis](images/flex-basis.svg)

<details>
<summary><code>images/flex-basis.layout</code></summary>

```
// 640x190: flex-basis
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "A: flex-basis: 25%;  B: grow: 1;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex-basis: 25%; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "A: flex-basis: 200px;  B: flex-basis: auto;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; flex-basis: 200px; }
            Item { text: "B"; tint: $teal; flex-basis: auto; }
        }
    }
}
```

</details>

### 9.16 `flex-shrink`

- **Values**: number
- **Widgets**: all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` and
  `TreeItem`

Share of the reduction when space is short, weighted by the base size. Unlike CSS, a node does not
shrink by default: it overflows.

![flex-shrink](images/flex-shrink.svg)

<details>
<summary><code>images/flex-shrink.layout</code></summary>

```
// 640x190: flex-shrink
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label {
            use caption;
            text: "A, B: width: 400px;  (B overflows, clipped here by a Scroll)";
        }
        Scroll {
            use frame;
            padding: 0;
            direction: horizontal;
            Row {
                padding: 8px;
                gap: 8px;
                align: center;
                Item { text: "A"; width: 400px; }
                Item { text: "B"; tint: $teal; width: 400px; }
            }
        }
    }
    Column {
        use cell;
        Label {
            use caption;
            text: "A: width: 400px; flex-shrink: 1;  B: width: 400px; flex-shrink: 3;";
        }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; width: 400px; flex-shrink: 1; }
            Item { text: "B"; tint: $teal; width: 400px; flex-shrink: 3; }
        }
    }
}
```

</details>

### 9.17 `font`, `font-name`, `font-size`, `font-style`, `font-weight`

- **Values**: `font`: `[family] [weight] [style] [size]`, in this order, at least one of them;
  `font-name`: family loaded by the host; `font-weight`: `regular` or `bold`; `font-style`:
  `normal` or `italic`; `font-size`: size (`px`, `dpx`, `em`)
- **Widgets**: all

Font of the node and of its descendants. The controls (`Button`, `Toggle`, `Combo`, `Slider`,
`TextEdit`) do not inherit it: without a written value, they take that of the virtual root (§ 10),
as in CSS. The size is the line height (§ 14.2), rounded to the output pixel (§ 7.1). `em`
multiplies the size of the parent. A zero or negative size is ignored, with a warning.

`font-weight` and `font-style` choose a face of the family (§ 11.3). A face that the family does not
have is replaced by its regular face, with a warning when drawing; there is no synthetic bold or
italic.

`font` is a shorthand for the four others (§ 5.3). As in CSS, a weight or a style that it does not
write is set back to `regular` or `normal`. A family or a size that it does not write is not
written: it keeps a value written before it in the block, otherwise its fallback (inherited).
Another order, a repeated part or an unknown symbol is an error on loading; `regular`, `bold`,
`normal` and `italic` are thus not family names.

```
Label { font: ui 12px; }                 // ui, regular, normal, 12px
Label { font: ui bold italic 12px; }     // ui, bold, italic, 12px
Column {
    font: ui italic 12px;
    Label { font: bold; }                // ui, bold, normal, 12px
    Label { font-weight: bold; }         // ui, bold, italic, 12px
    Label { font: 1.5em; }               // ui, regular, normal, 18px
}
```

![font](images/font.svg)

<details>
<summary><code>images/font.layout</code></summary>

```
// 640x230: font, font-name, font-size, font-style, font-weight
import "shared/doc.layout";

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "font: ui 10px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui 10px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: ui 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font-size: 32px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font-size: 32px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font-size: 1.5em;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font-size: 1.5em; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "font: ui bold 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui bold 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: ui italic 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui italic 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: ui bold italic 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: ui bold italic 20px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "font: mono bold 20px;"; }
            Row {
                use frame centered;
                Label { text: "Aa"; font: mono bold 20px; }
            }
        }
    }
}
```

</details>

### 9.18 `gap`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Row`, `Column`, `Grid`, `Button`, `Tabs`, `Tree`, `TreeItem`

Space between two visible children; in a `Grid`, between the cells of the two axes; in a `Button`
without children, between the icon and the text; in a `Tabs`, between the places of the tabs in
the bar.

![gap](images/gap.svg)

<details>
<summary><code>images/gap.layout</code></summary>

```
// 640x100: gap
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "gap: 0;"; }
        Row {
            use frame;
            align: center;
            gap: 0;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "gap: 8px;"; }
        Row {
            use frame;
            align: center;
            gap: 8px;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "gap: 24px;"; }
        Row {
            use frame;
            align: center;
            gap: 24px;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.19 `grow`, `flex-grow`

- **Values**: number
- **Widgets**: all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` and
  `TreeItem`

Share of the free space taken on the main axis of a `Row` or a `Column`. `grow: N;` is a shorthand
for `flex: N 0 auto;`: it also resets `flex-shrink` and `flex-basis`.

![grow](images/flex-grow.svg)

<details>
<summary><code>images/flex-grow.layout</code></summary>

```
// 640x190: grow, flex-grow
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "flex-grow: 0;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: flex-grow: 1;  C: flex-grow: 2;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; flex-grow: 1; }
            Item { text: "C"; tint: $violet; flex-grow: 2; }
        }
    }
}
```

</details>

### 9.20 `icon`

- **Values**: name of an icon registered by the host
- **Widgets**: `Icon`, `Button`, `MenuItem`, `Menu`, `TreeItem`

Displayed icon, drawn with the text color. A `Button` with children does not show its `icon`.

![icon](images/widget-icon.svg)

<details>
<summary><code>images/widget-icon.layout</code></summary>

```
// 640x100: Icon
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "icons registered by the host"; }
        Row {
            use frame;
            gap: 16px;
            align: center;
            justify: center;
            Icon { icon: play; size: 24px; }
            Icon { icon: pause; size: 24px; }
            Icon { icon: stop; size: 24px; }
            Icon { icon: plus; size: 24px; }
            Icon { icon: close; size: 24px; }
            Icon { icon: search; size: 24px; }
            Icon { icon: star; size: 24px; }
            Icon { icon: home; size: 24px; }
            Icon { icon: music; size: 24px; }
            Icon { icon: bell; size: 24px; }
        }
    }
}
```

</details>

### 9.21 `icon-size`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Button`, `TreeItem`

Size of the icon of a `Button` without children.

![icon-size](images/icon-size.svg)

<details>
<summary><code>images/icon-size.layout</code></summary>

```
// 640x100: icon-size
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "icon-size: 8px;"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; icon-size: 8px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon-size: 13px;"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; icon-size: 13px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "icon-size: 20px;"; }
        Row {
            use frame centered;
            Button { icon: play; text: "Play"; icon-size: 20px; }
        }
    }
}
```

</details>

### 9.22 `image`

- **Values**: `image("path")`, name of an image loaded by the host, `null`
- **Widgets**: `Image`

Image shown. The notation alone tells a file from a name, without any search from one to the other:

| Notation | Image |
|---|---|
| `image: image("cover.png");` | file |
| `image: $logo;`, with `$logo = image("logo.png");` | file: the variable keeps the image |
| `image: placeholder;`, `image: "placeholder";` | image loaded by the host under this name |
| `image: $track.cover;` | image loaded by the host, whose name is read from the data |
| `image: null;` | none |

A string is always a name, never a path: `image: "logo.png";` is the image loaded under the name
`logo.png`. If there is none, the diagnostic suggests `image("logo.png")`.

### 9.23 `items`

- **Values**: array of the data, of strings, numbers or booleans
- **Widgets**: `Combo`

Choices of the list, in order; a number or a boolean is displayed as in JSON. `value` is an index in
this array, starting at 0. With `markup: true;` on the `Combo`, the tags of each choice are read
(§ 9.28).

![items](images/widget-combo.svg)

<details>
<summary><code>images/widget-combo.layout</code></summary>

```
// 640x100: Combo
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: 0;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 0; width: 120px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: 2;"; }
        Row {
            use frame centered;
            Combo { items: $keys; value: 2; width: 120px; }
        }
    }
}
```

</details>

<details>
<summary><code>images/widget-combo.json</code></summary>

```
{
    "keys": ["C major", "F major", "G major"]
}
```

</details>

### 9.24 `justify`

- **Values**: `start`, `center`, `end`, `space-between`
- **Widgets**: `Row`, `Column`

Distribution of the remaining space on the main axis. No effect if a child grows (`grow`).

![justify](images/justify.svg)

<details>
<summary><code>images/justify.layout</code></summary>

```
// 640x330: justify
import "shared/doc.layout";

Column #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "justify: start;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "justify: center;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "justify: end;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: end;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "justify: space-between;"; }
        Row {
            use frame;
            gap: 6px;
            align: center;
            justify: space-between;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.25 `length`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Separator`

`auto` size along the line. Often left out: `align: stretch;` of the parent gives it.

![length](images/length.svg)

<details>
<summary><code>images/length.layout</code></summary>

```
// 640x90: length
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "length: 30px;"; }
        Row {
            use frame centered;
            Separator { length: 30px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "length: 80px;"; }
        Row {
            use frame centered;
            Separator { length: 80px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "length: 140px;"; }
        Row {
            use frame centered;
            Separator { length: 140px; color: $amber; }
        }
    }
}
```

</details>

### 9.26 `letter-spacing`

- **Values**: number, in em
- **Widgets**: `Label`

Space added between two letters, as a factor of the font size: it counts in the `auto` width and in
the truncation with "…", and is drawn.

### 9.27 `margin`, `margin-*`

- **Properties**: `margin`, `margin-top`, `margin-right`, `margin-bottom`, `margin-left`
- **Values**: `all`, `vertical horizontal` or `top right bottom left`, lengths (`px`, `dpx`); one
  length for a side
- **Widgets**: all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu`, `MenuItem`, `Tab` and
  `TreeItem`

Space around the node, outside its rectangle. Margins add up, with each other and with `gap`.
`margin` is a shorthand for the four sides (§ 5.3). In a `Grid`, the child fills its cell minus its
margin; in a `Stack`, it is placed by its `anchor` in the `Stack` minus its margin, and the margin
counts in the size of the `Stack`. Ignored on the root (§ 7.5).

![margin](images/margin.svg)

<details>
<summary><code>images/margin.layout</code></summary>

```
// 640x120: margin
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "B: margin: 0;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: margin: 12px;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; margin: 12px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: margin: 4px 24px;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; margin: 4px 24px; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: margin-left: 40px;"; }
        Row {
            use frame;
            padding: 0;
            align: start;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; margin-left: 40px; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.28 `markup`

- **Values**: `true`, `false`
- **Widgets**: `Menu`, `MenuItem`, and all those that accept `tooltip` (§ 9.50)

With `true`, the tags `<name>` … `</name>` of `text`, of `items` and of `tooltip` change the
appearance of a part of it, a **run**. The text, often read from the data, says which words stand out; the styles
of the layout say how. Fallback `false`: the text is shown as it is. Not inherited.

```
// data: { "text": "Press <b>Record</b> or <key>Ctrl+R</key>, <big>take 3</big>" }
style key {
    font: mono 12px;
    background: control;
    border: 1dpx border;
    rounding: 3px;
    padding: 0 4px;
}
style big {
    font-size: 20px;
    color: primary;
}

Label { text: $text; markup: true; }
```

**Tags.** The name of a tag is that of a named style (§ 5.3), without attributes or spaces; only
`<style …>` contains properties (below). Four tags exist without a style; a style of the same name
replaces them:

| Tag | Same as |
|---|---|
| `<b>` | `font-weight: bold;` |
| `<i>` | `font-style: italic;` |
| `<u>` | `text-decoration: underline;` |
| `<s>` | `text-decoration: line-through;` |

- Tags are nested: `<b>very <i>important</i></b>`. A closing tag closes the last open one. A run may
  go over a `\n`.
- An unknown tag, an opening tag never closed, or a closing tag that does not match the last open
  one is shown as it is, with a warning when drawing. A `<` that does not start a tag (`a < b`) is
  an ordinary character, without a warning.
- `&lt;` gives `<` and `&amp;` gives `&`; any other `&` is an ordinary character.
- An interpolated value is part of the text: its tags are read too. A host that inserts a file name
  or a typed text must escape its `&` and its `<`.

**Properties in the tag.** `<style …>` … `</style>` writes the properties itself, for an appearance
that no style of the layout foresees, such as a color chosen by the data. The named styles remain
the usual form: they keep the appearance in the layout.

```
Label { text: "Level <style color: #e04040; font-size: 20px;>-3 dB</style>"; markup: true; }
Label { text: "Level <style color: {$level_color};>{$level} dB</style>"; markup: true; }
```

- Between `style` and `>`, the properties are written as in a style, each one ended by `;`. `style`
  is a keyword: no named style has this name.
- The values are literal (`20px`, `#e04040`, `rgb(224, 64, 64)`, `bold`, `primary`): no variable, no
  computation, no `use`. In a string of the layout, an interpolation may insert them.
- A property that is unknown, badly written or of a wrong value is ignored, with a warning when
  drawing; the others apply.

**Properties of a run.** A run takes the values of the text around it, then those of its tag:

| Property | Effect on a run |
|---|---|
| `font`, `font-name`, `font-size`, `font-style`, `font-weight` | font; `em` multiplies the size of the text around |
| `color` | color of the text and of its decorations |
| `letter-spacing` | space between the letters, in em of the font of the run |
| `opacity` | multiplied by that of the text around; also applies to the frame |
| `text-decoration` | lines, added to those of the text around (§ 9.46) |
| `background`, `background-color` | background of the frame, a color only |
| `border`, `border-*` | border of the frame; a missing color is that of the run |
| `rounding` | corners of the frame |
| `padding`, `padding-*` | space between the text and the edge of the frame |

The other properties, the background images and the state blocks of a style have no effect on a run:
they are ignored, with a warning when drawing. As everywhere, `font` sets back the weight and the
style that it does not write: in `<b><key>R</key></b>`, `font: mono 12px;` removes the bold.

**Frame.** The background, the border, the corners and the padding make a frame behind the text of
the run; that of a nested run is drawn over that of the run that contains it. It is as high as the
font of its run, plus its vertical padding. As for an inline element in CSS, its horizontal padding
moves the text around it and counts in the width of the line, while its vertical padding changes
neither the height of the line nor its position: the frame may go over the neighboring lines and out
of the node. The border takes no space (§ 7.2). A run on several lines has one frame per line, each
with its padding and its border. The frame properties are not inherited by a nested run. A `Label`
itself has no frame: it is put in a `Row`.

**Lines.** The lines still end only at a `\n`. The runs of a line share the same baseline; the line
goes from the highest ascent to the lowest descent of its fonts, that of the node always included.
`text-align` and `overflow` act on the whole line: the "…" takes the appearance of the run that it
cuts, and closes its frame.

**Types.** All the types that have a `text` read its tags in the same way. The text around the runs
is that of the node: its font, and its color, that of its state blocks included (`:hover`,
`:checked`…). Outside a `Label`, the text stays on a single line, centered vertically in its place,
cut or not as without tags (a `Button` does not cut its text); a `\n` between two runs is a space.
A height given by the type does not change (`28px` for a `Button`, `24px` for a row of a menu): a
larger run needs a `height`. A `Toggle` or a `TreeItem`, of height `auto`, follows its line. The
other texts (`shortcut`, `title`, `value` and `placeholder` of a `TextEdit`) have no tags: they are
shown as they are.

```
Button { text: "Save <key>Ctrl+S</key>"; markup: true; }
TreeItem { text: "Drums <style opacity: 0.6;>{$count} clips</style>"; markup: true; }
```

**Items.** With the `markup` of a `Combo`, each one of its `items` is a text with its own tags,
shown in the same way in the field and in the open list, on a single line cut with "…". A tag does
not go from one item to the next. The `auto` size is that of the widest and of the highest item: it
does not depend on the choice. The rows of the list are as high as the field, `22px` by default.
`$value` stays the index of the item.

```
// data: { "keys": ["C major", "G major <note>1 sharp</note>", "D major <note>2 sharps</note>"] }
Combo { items: $keys; markup: true; value: $key; on change: set_key($value); }
```

**Tooltip.** The `markup` of a node is that of its `text` or of its `items`, and of its `tooltip`,
whatever its type; a node that has neither `text` nor `items` has it for its `tooltip` only. The text around the runs is that of the
tooltip: the font and the color of the type style `Tooltip`, not those of the node. Its lines are
those of a `Label` (above).

```
Icon { icon: play; tooltip: "Play <key>Space</key>\n<i>from the cursor</i>"; markup: true; }
```

A run is not a node: it has no place of its own in the layout, no identifier, no event and no state.
A click on it is a click on the node that contains it.

![markup](images/markup.svg)

<details>
<summary><code>images/markup.layout</code></summary>

```
// 640x200: markup
import "shared/doc.layout";

style key {
    font: mono 12px;
    background: control;
    border: 1dpx border;
    rounding: 3px;
    padding: 0 4px;
}
style big {
    font-size: 24px;
    color: $amber;
}

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "<b>, <i>, <u>, <s>"; }
            Column {
                use frame;
                justify: center;
                Label { text: "<b>bold</b> <i>italic</i> <u>under</u> <s>struck</s>"; markup: true; font-size: 14px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "<key>, <big>"; }
            Column {
                use frame;
                justify: center;
                Label { text: "Press <key>Ctrl+R</key>, <big>take 3</big>"; markup: true; font-size: 14px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "<style …>"; }
            Column {
                use frame;
                justify: center;
                Label { text: "Level <style color: #e5534b; font-size: 20px;>-3 dB</style>"; markup: true; font-size: 14px; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "two lines, text-align: center;"; }
            Column {
                use frame;
                justify: center;
                Label { text: "<big>Title</big>\n<i>on two lines</i>"; markup: true; text-align: center; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "text too long"; }
            Column {
                use frame;
                justify: center;
                Label { text: "The frame is closed: <key>record the take</key>"; markup: true; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "markup: false;"; }
            Column {
                use frame;
                justify: center;
                Label { text: "<b>bold</b>"; }
            }
        }
    }
}
```

</details>

### 9.29 `min`, `max`

- **Values**: number
- **Widgets**: `Slider`

Bounds of the value chosen with the mouse. `max - min` must be a multiple of `step` (§ 9.42): with
the default `step: 1;`, `min: 0.5; max: 10.5;` is valid, `min: 0.5; max: 10;` is not. When the three
values are written in the node, or are defaults that nothing else can change, a wrong range is an
error on loading; otherwise it is a warning when drawing, and `step` is ignored, then the bounds if
the range is still wrong.

![min](images/value.svg)

<details>
<summary><code>images/value.layout</code></summary>

```
// 640x100: min, max, value
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 0;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 5;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 5; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 10;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 10; }
        }
    }
}
```

</details>

### 9.30 `min-*`, `max-*`

- **Properties**: `min-width`, `max-width`, `min-height`, `max-height`
- **Values**: length (`px`, `dpx`, `%`)
- **Widgets**: all, except `Overlay`, `Menu` and `MenuItem`; only `min-width` and `max-width` for a
  `ContextMenu` and a `Tab`, only `min-height` and `max-height` for a `TreeItem`

Bounds of the size, whether it is written, computed from the content or changed by `flex`. A
`Splitter` respects them too. In a `Grid`, they have no effect.

![min-width](images/min-max.svg)

<details>
<summary><code>images/min-max.layout</code></summary>

```
// 640x230: min-width, max-width, min-height, max-height
import "shared/doc.layout";

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "grow: 1; max-width: 120px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; grow: 1; max-width: 120px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "min-width: 120px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; min-width: 120px; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "min-height: 45px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; min-height: 45px; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "height: 100%; max-height: 30px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; height: 100%; max-height: 30px; }
            }
        }
    }
}
```

</details>

### 9.31 `multiline`

- **Values**: boolean
- **Widgets**: `TextEdit`

Text on several lines, one per `\n`, without automatic wrapping; Enter inserts a line break instead
of emitting `submit`.

![multiline](images/widget-textedit.svg)

<details>
<summary><code>images/widget-textedit.layout</code></summary>

```
// 640x120: TextEdit
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "multiline: false;"; }
        Row {
            use frame centered;
            TextEdit { value: "Autumn Leaves"; width: 180px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "multiline: true;"; }
        Row {
            use frame centered;
            TextEdit {
                multiline: true;
                value: "First line\nSecond line";
                width: 180px;
                height: 44px;
            }
        }
    }
}
```

</details>

### 9.32 `opacity`

- **Values**: number from 0 to 1
- **Widgets**: `Label`, `Icon`, `Image`

Opacity of the text or of the icon, multiplied by that of its color; opacity of the image,
multiplied by that of its pixels.

![opacity](images/opacity.svg)

<details>
<summary><code>images/opacity.layout</code></summary>

```
// 640x100: opacity
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "opacity: 1;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; opacity: 1; }
            Label { text: "Label"; opacity: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "opacity: 0.5;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; opacity: 0.5; }
            Label { text: "Label"; opacity: 0.5; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "opacity: 0.2;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            justify: center;
            Icon { icon: star; opacity: 0.2; }
            Label { text: "Label"; opacity: 0.2; }
        }
    }
}
```

</details>

### 9.33 `open`, `open-on`

- **Values**: `open` boolean, or `null`; `open-on` `right-click`, `click`
- **Widgets**: `open` for `TreeItem` and `ContextMenu`; `open-on` for `ContextMenu`

`open`: open state, kept by the host. Without `open`, or with `null`, the engine keeps the state
itself, closed at first; with it, the host keeps it: the user only emits `change` with the new
state, and the node follows when the host has modified its data. For a `TreeItem`, its sub-items
shown (`true`) or not, changed by a click on its arrow (§ 8.26); for a `ContextMenu`, its menu open
or not, asked for by the click on its parent, closed by a choice, Escape or a press outside (§ 7.9).

```
TreeItem { text: $folder.name; open: $folder.open; on change: folder_open($folder.id, $value); }
```

`open-on`: click on its parent that opens a `ContextMenu`, the right one (`right-click`) or the left
one (`click`), for a "⋮" button (§ 7.9).

```
Button { icon: more; ContextMenu { open-on: click; MenuItem { text: "Delete"; on click: remove(); } } }
```

### 9.34 `orientation`

- **Values**: `horizontal`, `vertical`
- **Widgets**: `Separator`

Direction of the line.

![orientation](images/orientation.svg)

<details>
<summary><code>images/orientation.layout</code></summary>

```
// 640x120: orientation
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "orientation: horizontal;"; }
        Row {
            use frame centered;
            Separator { orientation: horizontal; length: 60px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "orientation: vertical;"; }
        Row {
            use frame centered;
            Separator { orientation: vertical; length: 60px; color: $amber; }
        }
    }
}
```

</details>

### 9.35 `overflow`

- **Values**: `ellipsis`, `clip`
- **Widgets**: `Label`

What happens to a line wider than the node: truncated with "…", or clipped to its rectangle;
each line of a `Label` on its own.

![overflow](images/overflow.svg)

<details>
<summary><code>images/overflow.layout</code></summary>

```
// 640x100: overflow
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "overflow: ellipsis;"; }
        Column {
            use frame centered;
            Label { width: 90px; overflow: ellipsis; text: "A text too long for its width"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "overflow: clip;"; }
        Column {
            use frame centered;
            Label { width: 90px; overflow: clip; text: "A text too long for its width"; }
        }
    }
}
```

</details>

### 9.36 `padding`, `padding-*`

- **Properties**: `padding`, `padding-top`, `padding-right`, `padding-bottom`, `padding-left`
- **Values**: like `margin`
- **Widgets**: `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Overlay`, `Dialog`, `Button`, `Toggle`,
  `Combo`, `Slider`, `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`, `Menu`,
  `MenuItem`

Space between the edge of the node and its content, included in its `auto` size. It is measured from
the outer edge: the border takes no space (§ 7.2). `padding` is a shorthand for the four sides
(§ 5.3).

![padding](images/padding.svg)

<details>
<summary><code>images/padding.layout</code></summary>

```
// 640x120: padding
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "padding: 0;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding: 0;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "padding: 12px;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding: 12px;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "padding: 4px 24px;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding: 4px 24px;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "padding-left: 40px;"; }
        Row {
            use frame centered;
            padding: 0;
            Row {
                background: $blue;
                padding-left: 40px;
                Item { text: "A"; tint: $teal; }
            }
        }
    }
}
```

</details>

### 9.37 `placeholder`

- **Values**: string
- **Widgets**: `TextEdit`

Text shown in place of an empty text, with or without the focus, until something is typed. It has
the font of the `TextEdit` and the color `muted` (§ 11.2), follows `text-align`, and is cut with "…"
if it is too wide. A `\n` starts a new line when `multiline`, and is a space otherwise. It is never
the value: neither `change` nor `submit` gives it.

![placeholder](images/placeholder.svg)

<details>
<summary><code>images/placeholder.layout</code></summary>

```
// 640x120: placeholder
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "value: \"\";"; }
        Row {
            use frame centered;
            TextEdit { placeholder: "Search a song…"; value: ""; width: 180px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "value: \"Autumn Leaves\";"; }
        Row {
            use frame centered;
            TextEdit { placeholder: "Search a song…"; value: "Autumn Leaves"; width: 180px; }
        }
    }
}
```

</details>

### 9.38 `rounding`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Row`, `Column`, `Stack`, `Grid`, `Scroll`, `Button`, `Dialog`, `Combo`, `Slider`,
  `TextEdit`, `Tabs`, `Tab`, `Tree`, `TreeItem`, `ContextMenu`, `Menu`, `MenuItem`, `Image`

Radius of the corners of the background, color and images, and of a uniform border. It does not clip
the children. In an `Image`, the corners are those of the drawn part, smaller than the node with
`contain`.

![rounding](images/rounding.svg)

<details>
<summary><code>images/rounding.layout</code></summary>

```
// 640x110: rounding
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "rounding: 0;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $blue;
                rounding: 0;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rounding: 6px;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $blue;
                rounding: 6px;
                Label { text: "Row"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rounding: 22px;"; }
        Row {
            use frame centered;
            Row {
                use box;
                background: $blue;
                rounding: 22px;
                Label { text: "Row"; }
            }
        }
    }
}
```

</details>

### 9.39 `selected`

- **Values**: boolean
- **Widgets**: `TreeItem`

Item selected by the host: it is in the state `:checked`, otherwise its row has a background of the
color `primary` (§ 8.26). The engine never changes it: the host writes it from its data.

```
TreeItem { text: $track.name; selected: $track.id == $selected; on click: select($track.id); }
```

### 9.40 `shortcut`

- **Values**: string
- **Widgets**: `MenuItem`

Text shown at the right of the row of a `MenuItem`, with the color `muted` (§ 7.9). It only
displays the keys: the engine does not interpret them, the host does.

```
MenuItem { text: "Undo"; shortcut: "Ctrl+Z"; on click: undo(); }
```

### 9.41 `size`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Icon`

`auto` size of the icon, a square. Written, `width` and `height` win: the icon is centered in the
node, as large as possible.

![size](images/size.svg)

<details>
<summary><code>images/size.layout</code></summary>

```
// 640x110: size
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "size: 16px;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 16px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "size: 24px;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 24px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "size: 40px;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; }
        }
    }
}
```

</details>

### 9.42 `step`

- **Values**: number > 0, with at most 6 decimals
- **Widgets**: `Slider`

Gap between two values. The value chosen with the mouse is `min` plus a multiple of `step`, and
`max - min` must be a multiple of `step` (§ 9.29). The text of the `Slider` shows the decimals of
`step` or of `min`, the larger number of them (`step: 0.25;` shows `0.75`), always the same during
the drag; the value sent by `change` and `release` is rounded to them (`3 × 0.1` gives `0.3`). A
value given by the data (`value: $gain;`) is shown with these decimals, and written again only when
the user changes it. Another value is an error, or a warning when drawing if it comes from a
variable; the default is then used.

![step](images/step.svg)

<details>
<summary><code>images/step.layout</code></summary>

```
// 640x100: step
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "step: 1;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 1; value: 0.6; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "step: 0.25;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 1; value: 0.6; step: 0.25; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "step: 0.1;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 1; value: 0.6; step: 0.1; }
        }
    }
}
```

</details>

### 9.43 `stroke`

- **Values**: number, on the 24 × 24 grid of the icon
- **Widgets**: `Icon`

Thickness of the lines of the icon, at least one output pixel. The filled shapes do not change.

![stroke](images/stroke.svg)

<details>
<summary><code>images/stroke.layout</code></summary>

```
// 640x110: stroke
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "stroke: 1;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; stroke: 1; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "stroke: 2;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; stroke: 2; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "stroke: 4;"; }
        Row {
            use frame centered;
            Icon { icon: home; size: 40px; stroke: 4; }
        }
    }
}
```

</details>

### 9.44 `text`

- **Values**: string, or any value shown as text, except an array or an object
- **Widgets**: `Label`, `Button`, `Toggle`, `MenuItem`, `Menu`, `TreeItem`

Displayed text: one line per `\n` in a `Label` (§ 8.9), a single line in a `Button`, a `Toggle`, a
`MenuItem` and a `Menu`. Interpolation builds it from data: `"{$tempo} BPM"` (§ 3.3). A `Button`
with children does not show its `text`. With `markup: true;`, its tags change the appearance of a
part of it (§ 9.28).

![text](images/widget-label.svg)

<details>
<summary><code>images/widget-label.layout</code></summary>

```
// 640x100: Label
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text too long"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text too long for its width is truncated"; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "font, color"; }
        Column {
            use frame;
            justify: center;
            Label { text: "A text"; font: ui 20px; color: $amber; }
        }
    }
}
```

</details>

### 9.45 `text-align`

- **Values**: `left`, `center`, `right`
- **Widgets**: all

Alignment of the text of `Label`, `Toggle`, `Combo` (open list included), `Slider` and `TextEdit`.
In a `TextEdit`, each line is aligned in the visible width; a wider line starts at the left. A
`Button` does not follow the inherited alignment: it is placed by `content-align`, unless
`text-align` is written on the `Button` without children or in its style. In a `Button` with
children, `text-align` is only inherited by them.

![text-align](images/text-align.svg)

<details>
<summary><code>images/text-align.layout</code></summary>

```
// 640x170: text-align
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "text-align: left;"; }
        Column {
            use frame;
            text-align: left;
            gap: 8px;
            justify: center;
            Label { text: "Label"; }
            TextEdit { value: "TextEdit"; }
            Slider { value: 5; max: 10; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text-align: center;"; }
        Column {
            use frame;
            text-align: center;
            gap: 8px;
            justify: center;
            Label { text: "Label"; }
            TextEdit { value: "TextEdit"; }
            Slider { value: 5; max: 10; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "text-align: right;"; }
        Column {
            use frame;
            text-align: right;
            gap: 8px;
            justify: center;
            Label { text: "Label"; }
            TextEdit { value: "TextEdit"; }
            Slider { value: 5; max: 10; }
        }
    }
}
```

</details>

### 9.46 `text-decoration`

- **Values**: `none`, or one or more of `underline`, `overline` and `line-through`
- **Widgets**: `Label`, `Button`, `Toggle`, `MenuItem`, `Menu`, `TreeItem`

Lines drawn with the text, in its color and its opacity: under it, over it or through it.

```
Label { text: "Read the manual"; text-decoration: underline; }
Label { text: "Old price"; text-decoration: line-through; }
Label { text: "Both"; text-decoration: underline line-through; }
```

The lines go over the whole width of the text, spaces included, and take no space. Their thickness
is 1/14 of the font size, rounded to the output pixel, at least one pixel. They are placed by the
engine, at the same place in all the outputs: `underline` just under the baseline, `overline` at the
top of the line of text, `line-through` at half the height of the lowercase letters.

Fallback `none`. Not inherited by the other nodes, but in a text with `markup` (§ 9.28), the lines
of the node, then those of each tag, add up: each one keeps the color and the thickness of the text
that writes it, and `none` in a style removes nothing.

![text-decoration](images/text-decoration.svg)

<details>
<summary><code>images/text-decoration.layout</code></summary>

```
// 640x100: text-decoration
import "shared/doc.layout";

component Case($decoration) {
    Column {
        use cell;
        Label { use caption; text: $decoration; }
        Column {
            use frame;
            align: center;
            justify: center;
            Label { text: "Example text"; text-decoration: $decoration; font-size: 16px; }
        }
    }
}

Row #main {
    use page;
    Case { decoration: none; }
    Case { decoration: underline; }
    Case { decoration: overline; }
    Case { decoration: line-through; }
}
```

</details>

### 9.47 `thickness`

- **Values**: length (`px`, `dpx`)
- **Widgets**: `Separator`, `Splitter`

Thickness of the line of a `Separator`; width of the grab area of a `Splitter`, whose line keeps its
thickness.

![thickness](images/thickness.svg)

<details>
<summary><code>images/thickness.layout</code></summary>

```
// 640x110: thickness
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "Separator: thickness: 1px;"; }
        Row {
            use frame centered;
            Separator { length: 140px; thickness: 1px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Separator: thickness: 4px;"; }
        Row {
            use frame centered;
            Separator { length: 140px; thickness: 4px; color: $amber; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "Splitter: thickness: 24px;"; }
        Row {
            use frame;
            Item { text: "A"; width: 60px; }
            Splitter { thickness: 24px; color: muted; }
            Item { text: "B"; tint: $teal; grow: 1; }
        }
    }
}
```

</details>

### 9.48 `title`

- **Values**: string
- **Widgets**: `Dialog`, `Tab`

Text of the title bar of a `Dialog`, or of the place of a `Tab` in the bar, truncated if it is too
long.

![title](images/title.svg)

<details>
<summary><code>images/title.layout</code></summary>

```
// 640x150: title, title-background
import "shared/doc.layout";

Row #main {
    Dialog {
        title: "Mixer";
        anchor: left;
        x: 16px;
        width: 290px;
        on close: click();
        Label { text: "title: \"Mixer\";"; }
    }
    Dialog {
        title: "Mixer";
        title-background: $blue;
        anchor: right;
        x: -16px;
        width: 290px;
        Label { text: "title-background: blue;"; }
    }
}
```

</details>

### 9.49 `title-background`

- **Values**: color (§ 11.1)
- **Widgets**: `Dialog`

Background of the title bar.

![title-background](images/title.svg)

<details>
<summary><code>images/title.layout</code></summary>

```
// 640x150: title, title-background
import "shared/doc.layout";

Row #main {
    Dialog {
        title: "Mixer";
        anchor: left;
        x: 16px;
        width: 290px;
        on close: click();
        Label { text: "title: \"Mixer\";"; }
    }
    Dialog {
        title: "Mixer";
        title-background: $blue;
        anchor: right;
        x: -16px;
        width: 290px;
        Label { text: "title-background: blue;"; }
    }
}
```

</details>

### 9.50 `tooltip`

- **Values**: string
- **Widgets**: all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu` and `MenuItem`

Text of the tooltip of the node, shown when the pointer stays over it (§ 8.24). An empty string
shows none: `tooltip: $hint;` or an `if` make it conditional. A `\n` starts a new line. With
`markup: true;` on the node, its tags are read (§ 9.28).

### 9.51 `value`

- **Values**: boolean (`Toggle`), index (`Combo`, `Tabs`), number (`Slider`), string (`TextEdit`)
- **Widgets**: `Toggle`, `Combo`, `Slider`, `TextEdit`, `Tabs`

Displayed value. The widget does not keep it: a change goes to the host by `on change`, and is
displayed when the host has modified its data. A `TextEdit` keeps the text being edited as long as
it has the focus, except after a `submit` (§ 8.22). A `Tabs` without `value` keeps its
chosen tab itself (§ 8.21).

![value](images/value.svg)

<details>
<summary><code>images/value.layout</code></summary>

```
// 640x100: min, max, value
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 0;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 0; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 5;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 5; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "min: 0; max: 10; value: 10;"; }
        Row {
            use frame centered;
            Slider { min: 0; max: 10; value: 10; }
        }
    }
}
```

</details>

### 9.52 `visible`

- **Values**: expression (§ 5.5)
- **Widgets**: all, except `ContextMenu`

An invisible node is neither drawn nor hovered, and takes no space. It opens an `Overlay` or a
`Dialog`. The difference with `if` is that the node stays in the tree: its properties are evaluated.

![visible](images/visible.svg)

<details>
<summary><code>images/visible.layout</code></summary>

```
// 640x100: visible
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "B: visible: true;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; }
            Item { text: "C"; tint: $violet; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "B: visible: false;"; }
        Row {
            use frame;
            gap: 8px;
            align: center;
            Item { text: "A"; }
            Item { text: "B"; tint: $teal; visible: false; }
            Item { text: "C"; tint: $violet; }
        }
    }
}
```

</details>

### 9.53 `width`, `height`

- **Values**: length (`px`, `dpx`, `%`), `auto`
- **Widgets**: all, except `Overlay`, `ContextMenu` and `Tab`; only `height` for a `Menu`, a
  `MenuItem` and a `TreeItem`
Size of the node, `padding` included and `margin` excluded. `auto` is the size of the content
(§ 7.4). `%` refers to the inner size of the parent on the same axis; in a `Dialog` or an `Overlay`,
see § 7.7 and § 7.8. In a `Row` or a `Column`, `flex-basis` wins over the size on the main axis, and
`align: stretch;` fills the other axis when the size is `auto`. In a `Grid`, the cell gives the
size. Ignored on the root (§ 7.5).

![width](images/width-height.svg)

<details>
<summary><code>images/width-height.layout</code></summary>

```
// 640x230: width, height
import "shared/doc.layout";

Column #main {
    use page;
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "width: auto; height: auto;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "width: 120px; height: 50px;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; width: 120px; height: 50px; }
            }
        }
    }
    Row {
        use line;
        Column {
            use cell;
            Label { use caption; text: "width: 50%;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; width: 50%; }
            }
        }
        Column {
            use cell;
            Label { use caption; text: "height: 100%;"; }
            Row {
                use frame;
                align: start;
                Item { text: "A"; height: 100%; }
            }
        }
    }
}
```

</details>

### 9.54 `x`, `y`

- **Values**: length (`px`, `dpx`)
- **Widgets**: child of a `Stack`, `Dialog`

Offset from the place given by `anchor`, to the right and downwards. Negative values are allowed.

![x](images/x-y.svg)

<details>
<summary><code>images/x-y.layout</code></summary>

```
// 640x130: x, y
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "anchor: top-left;"; }
        Stack {
            use frame;
            Item { text: "A"; anchor: top-left; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "x: 40px; y: 20px;"; }
        Stack {
            use frame;
            Item { text: "A"; x: 40px; y: 20px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "anchor: bottom-right; x: -40px;"; }
        Stack {
            use frame;
            Item { text: "A"; anchor: bottom-right; x: -40px; }
        }
    }
}
```

</details>

### 9.55 `zoom`

- **Values**: number
- **Widgets**: all, except `ContextMenu`, `Menu` and `MenuItem`, which follow that of the parent of
  the menu, `Tab`, which follows that of its `Tabs`, and `TreeItem`, which follows that of its
  `Tree`

Factor on the `px` and the fonts of the node and its descendants. Factors are multiplied from a node
to its descendants. `dpx` lengths do not follow it.

![zoom](images/zoom.svg)

<details>
<summary><code>images/zoom.layout</code></summary>

```
// 640x130: zoom
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "zoom: 0.75;"; }
        Row {
            use frame centered;
            Row {
                gap: 6px;
                align: center;
                zoom: 0.75;
                Icon { icon: music; }
                Button { text: "Play"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "zoom: 1;"; }
        Row {
            use frame centered;
            Row {
                gap: 6px;
                align: center;
                zoom: 1;
                Icon { icon: music; }
                Button { text: "Play"; }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "zoom: 1.5;"; }
        Row {
            use frame centered;
            Row {
                gap: 6px;
                align: center;
                zoom: 1.5;
                Icon { icon: music; }
                Button { text: "Play"; }
            }
        }
    }
}
```

</details>

## 10. Fallbacks

A property that nothing writes on a node (type style, named style, block of the node, state block)
takes its **fallback**, given by the type of the node. Every property of every type has one,
written explicitly, even when it seems obvious; the engine has no implicit value. A fallback is one
of:

- a value, that of the type: `28px` for the `height` of a `Button`;
- `inherited`: the value of the parent node, written on it or itself coming from its fallback. The
  parent of a `Dialog` or of an `Overlay` is the node in which it is written; that of the root is
  the virtual root;
- `default`: the value of the virtual root.

The **virtual root** is not drawn and has no fallback: it has a value for every property, given by
the column *virtual root* of the table below, except `font-name` and `font-size`, which are the
default font registered by the host (§ 11.3); the column gives those of the C++ engine. A color of
the table that is a name (`foreground`, `control`, `border`) is a color of the engine (§ 11.2). A
value given by a type wins over the inherited value, as in CSS: the `color` of a `Separator` is
`border`, whatever the color of its parent, and a control takes the `color` and the font of the
virtual root rather than those of its parent; `text-align` stays inherited.

The table gives the fallback of each property for each builtin type; an empty cell is a property
that the type does not accept (§ 9). The properties are those that a node keeps: a shorthand has no
fallback of its own (`font`, `flex`, `grow`, `background`), and a side of `margin`, `padding` or
`border` without a value takes that of the shorthand.

| Property | virtual root | `Button` | `Column` | `Combo` | `ContextMenu` | `Dialog` | `Grid` | `Icon` | `Image` | `Label` | `Menu` | `MenuItem` | `Overlay` | `Row` | `Scroll` | `Separator` | `Slider` | `Spacer` | `Splitter` | `Stack` | `Tab` | `Tabs` | `TextEdit` | `Toggle` | `Tooltip` | `Tree` | `TreeItem` |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `align` | `stretch` |  | `default` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `anchor` | `top-left` | `default` | `default` | `default` |  | `center` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `background-color` | `rgb(0, 0, 0, 0)` | `control` | `default` |  | `control` | `background` | `default` |  |  |  | `default` | `default` | `rgb(0, 0, 0, 0.5)` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `background` | `default` | `default` |
| `background-image` | `null` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-origin` | `padding-box` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-position-x` | `0%` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-position-y` | `0%` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-repeat` | `repeat` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `background-size` | `auto` | `default` | `default` |  | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` |  |  |  |  | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |
| `border` | `0` | `1dpx border` | `default` | `1dpx border` | `1dpx border` | `1dpx border` | `default` |  |  |  |  |  |  | `default` | `default` |  | `1dpx border` |  |  | `default` | `default` | `default` | `1dpx border` |  | `1dpx border` | `default` | `default` |
| `box-color` | `primary` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |
| `cell-height` | `0` |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `checked` | `null` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `color` | `foreground` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `border` | `default` | `inherited` | `border` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `columns` | `1` |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `content-align` | `center` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `direction` | `vertical` |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |
| `enabled` | `true` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `fit` | `contain` |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `flex-basis` | `auto` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `flex-grow` | `0` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `flex-shrink` | `0` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `font-name` | `ui` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `font-size` | `14px` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `font-style` | `normal` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `font-weight` | `regular` | `default` | `inherited` | `default` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `default` | `default` | `inherited` | `inherited` |
| `gap` | `0` | `5px` | `default` |  |  |  | `default` |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  | `default` |  |  |  | `default` | `4px` |
| `height` | `auto` | `28px` | `default` | `22px` |  | `default` | `default` | `default` | `default` | `default` | `24px` | `24px` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` | `default` |
| `icon` | `null` | `default` |  |  |  |  |  | `default` |  |  | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `icon-size` | `13px` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `image` | `null` |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `items` | `null` |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `justify` | `start` |  | `default` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `length` | `0` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |
| `letter-spacing` | `0` |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |
| `margin` | `0` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `markup` | `false` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `max` | `100` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |
| `max-height` | `null` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` |
| `max-width` | `null` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |
| `min` | `0` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |
| `min-height` | `0` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` |
| `min-width` | `0` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  |
| `multiline` | `false` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |
| `opacity` | `1` |  |  |  |  |  |  | `default` | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `open` | `null` |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `open-on` | `right-click` |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `orientation` | `horizontal` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |
| `overflow` | `ellipsis` |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `padding` | `0` | `0 8px` | `default` | `0 5px` | `4px` | `14px` | `default` |  |  |  | `0 8px` | `0 8px` | `default` | `default` | `default` |  | `0 5px` |  |  | `default` | `4px 12px` | `default` | `3px 5px` | `0 5px` | `4px 8px` | `default` | `2px 4px` |
| `placeholder` | `""` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |
| `rounding` | `0` | `6px` | `default` | `6px` | `4px` | `8px` | `default` |  | `default` |  | `3px` | `3px` |  | `default` | `default` |  | `3px` |  |  | `default` | `default` | `default` | `3px` |  | `4px` | `default` | `3px` |
| `selected` | `false` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |
| `shortcut` | `""` |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `size` | `16px` |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `step` | `1` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |
| `stroke` | `2` |  |  |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `text` | `""` | `default` |  |  |  |  |  |  |  | `default` | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  | `default` |
| `text-align` | `left` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `inherited` | `default` | `inherited` | `inherited` |
| `text-decoration` | `none` | `default` |  |  |  |  |  |  |  | `default` | `default` | `default` |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  | `default` |
| `thickness` | `1px` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  | `8px` |  |  |  |  |  |  |  |  |
| `title` | `""` |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  |  |  |
| `title-background` | `control` |  |  |  |  | `default` |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |
| `tooltip` | `""` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `value` | `null` |  |  | `0` |  |  |  |  |  |  |  |  |  |  |  |  | `default` |  |  |  |  | `default` | `""` | `false` |  |  |  |
| `visible` | `true` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` |
| `width` | `auto` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `x` | `0` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `y` | `0` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |
| `zoom` | `1` | `default` | `default` | `default` |  | `default` | `default` | `default` | `default` | `default` |  |  | `default` | `default` | `default` | `default` | `default` | `default` | `default` | `default` |  | `default` | `default` | `default` |  | `default` |  |

## 11. Colors, fonts, icons and images

### 11.1 Colors

| Notation | Meaning |
|---|---|
| `#rrggbb` | red, green and blue in hexadecimal, opaque |
| `#rrggbbaa` | the same, with the opacity, from `00` to `ff` |
| `rgb(r, g, b)` | `r`, `g` and `b` from 0 to 255, opaque |
| `rgb(r, g, b, a)` | the same, with the opacity, from 0 (transparent) to 1 (opaque), as in CSS |
| `lighten(c, n)` | color `c` brought closer to white by `n`, a percentage: `0%` changes nothing, `100%` gives white |
| `darken(c, n)` | the same, toward black |
| `mix(c1, c2, n)` | mix of `c1` and `c2`, with `n` (a percentage) of `c2` |
| `contrast(c)` | color of a text over `c`: white if its contrast ratio with `c` is above 4.5, otherwise black |
| `control` | one of the six colors of the engine (§ 11.2) |
| `$accent` | variable whose value is a color |

![colors](images/colors.svg)

<details>
<summary><code>images/colors.layout</code></summary>

```
// 640x110: colors
import "shared/doc.layout";

$accent = #f2a541;

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "#4c8df6"; }
        Row {
            use frame;
            Row { grow: 1; background: #4c8df6; rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "#4c8df680"; }
        Row {
            use frame;
            Row { grow: 1; background: #4c8df680; rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rgb(76, 141, 246)"; }
        Row {
            use frame;
            Row { grow: 1; background: rgb(76, 141, 246); rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "rgb(…, 0.5)"; }
        Row {
            use frame;
            Row { grow: 1; background: rgb(76, 141, 246, 0.5); rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "$teal"; }
        Row {
            use frame;
            Row { grow: 1; background: $teal; rounding: 3px; }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "$accent"; }
        Row {
            use frame;
            Row { grow: 1; background: $accent; rounding: 3px; }
        }
    }
}
```

</details>

The arguments of `rgb(…)` are expressions (arithmetic allowed, as between parentheses):
`rgb(242, 165, 65, 0.8)`, `rgb($r, $g, $b, $alpha)`. A value out of bounds is clamped to the
interval, with a warning. The short notations (`#rgb`) are an error on loading, like a name that
is not a color of the engine.

`lighten`, `darken`, `mix` and `contrast` compute a color from others: the shades of a theme are
derived from a few colors. They are the only functions that compute. Their arguments are
expressions too: a color is any notation of this table, a color read from the global scope or the
result of another function (`darken(mix($accent, control, 30%), 10%)`); the amount is a percentage,
from `0%` to `100%`. `lighten` and `darken` move the lightness of OKLCH, where equal steps look
equal, and keep the hue and the opacity; the chroma is reduced when no RGB color has it. `mix` mixes
the red, green and blue components and the opacity. With a color of the engine, the result follows
the colors given to the engine (§ 11.2): `lighten(control, 10%)` is lighter than the background of a
`Button`, whatever the theme. `contrast` gives white if its contrast ratio with `c` (WCAG) is above
4.5, the threshold of WCAG for a text, otherwise black. Below 4.5 for white, black is always the
more readable. The opacity of `c` is ignored: over a translucent color, the color seen depends on
what is behind it, and the result may not be the more readable. The texts of the image below use
it.

![color-functions](images/color-functions.svg)

<details>
<summary><code>images/color-functions.layout</code></summary>

```
// 640x110: color functions
import "shared/doc.layout";

Row #main {
    use page;
    Column {
        use cell;
        Label { use caption; text: "lighten($blue, 30%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: lighten($blue, 30%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(lighten($blue, 30%)); }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "darken($blue, 30%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: darken($blue, 30%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(darken($blue, 30%)); }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "mix($blue, $red, 50%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: mix($blue, $red, 50%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(mix($blue, $red, 50%)); }
            }
        }
    }
    Column {
        use cell;
        Label { use caption; text: "lighten(control, 20%)"; }
        Row {
            use frame;
            Row {
                grow: 1;
                background: lighten(control, 20%);
                rounding: 3px;
                use centered;
                Label { text: "Aa"; color: contrast(lighten(control, 20%)); }
            }
        }
    }
}
```

</details>

On loading, a name that is not a color of the engine, or an amount whose unit is known and is not
`%`, is an error. At run time, an amount out of bounds is clamped to the interval, with a warning;
an argument that is not a color, or an amount that is not a percentage, gives a warning and the
default color.

A color read from the global scope is a string `"#rrggbb"`, `"#rrggbbaa"`, `"rgb(r, g, b)"`,
`"rgb(r, g, b, a)"` or the name of a color of the engine; otherwise, warning and default color. In
the string, the arguments of `rgb(…)` are numbers, not expressions; a value out of bounds is
clamped to the interval, with a warning. The functions are not read in a string.

```
$accent = #4c8df6;

style primary {
    background: $accent;
    border: 1dpx rgb(255, 255, 255, 0.3);
    color: #ffffff;
    :hover { background: lighten($accent, 15%); }
    :pressed { background: darken($accent, 15%); }
}

style quiet { background: mix(control, background, 50%); }

Label { text: "Playing"; color: ($playing ? primary : muted); }
```

**Properties.** `color` is the color of the text, of the icons and of a border written without a
color; it is inherited, except by `Separator` and `Splitter`. `background`, `border` and
`title-background` are not: with their fallback (§ 10), a container is transparent and has no
border.

### 11.2 Colors of the engine

The engine has six colors, named by their role. Their names are the only color names of the
language: a file writes them like a color (`background: control;`), and the engine uses them in the
fallbacks of the properties (§ 10) and for the parts that it draws without a property (arrow of a
`Combo`, scroll bars…). Any other color is written with its value or with a variable
(`$accent = #f2a541;`), in a file that the layouts import if several of them share it.

The host gives the values of the six colors when it creates the engine; without them, they are those
of the last column, the dark colors of Dear ImGui. They do not change afterwards: other colors need
another engine.

| Name | Use | Default |
|---|---|---|
| `background` | background of the window of `Engine::run()`, of a `Dialog` and of a tooltip | `#0f0f0f` |
| `foreground` | `color` of the virtual root, inherited by the nodes | `#ffffff` |
| `control` | background of a `Button`, of a `Combo` and of its list, of a `ContextMenu`; title bar of a `Dialog` | `#23456d` |
| `border` | border of a `Button`, of a `Dialog`, of a `ContextMenu`, of a tooltip, of a `Combo` and of its list, of a `Slider` and of a `TextEdit`; line under the bar of a `Tabs`; `Separator`, `Splitter`; hovered and chosen items of a `Combo`; highlighted `Menu` and `MenuItem`; scroll bars | `#3f3f48` |
| `primary` | checked box of a `Toggle`; `TextEdit` with the focus: border, and selection at 35%; mark of the chosen `Tab`; selected `TreeItem`, at 30% | `#4296fa` |
| `muted` | arrow of a `Combo`, triangles of a `Slider`, `placeholder` of a `TextEdit`, cross of a `Dialog`, arrow of a `TreeItem`, chevron of a `Menu`, `shortcut` of a `MenuItem`; hovered `Splitter` and scroll bar | `#808080` |

![colors of the engine](images/theme-colors.svg)

<details>
<summary><code>images/theme-colors.layout</code></summary>

```
// 640x170: colors of the engine
import "shared/doc.layout";

component Swatch($name, $color) {
    Column {
        use cell;
        Label { use caption; text: $name; }
        Row { flex: 1 1 0; background: $color; border: 1px border; rounding: 4px; }
    }
}

Column #main {
    use page;
    Row {
        use line;
        Swatch { name: "background"; color: #0f0f0f; }
        Swatch { name: "foreground"; color: #ffffff; }
        Swatch { name: "control"; color: #23456d; }
    }
    Row {
        use line;
        Swatch { name: "border"; color: #3f3f48; }
        Swatch { name: "primary"; color: #4296fa; }
        Swatch { name: "muted"; color: #808080; }
    }
}
```

</details>

The frame of an unchecked `Toggle` is the text color of the node, at 40% opacity: it follows
`color`. The backgrounds, the borders, `color`, `box-color` and `title-background` are changed by
the properties of the widgets that accept them, those of the tooltips by the type style `Tooltip`. A
state block replaces the border of a `TextEdit` with the focus (`:focus`), the mark of a `Tab` and
the selection of a `TreeItem` (`:checked`), and the background of a highlighted `Menu` or `MenuItem`
(`:hover`). The other colors are only changed with the colors of the engine: background of a `Combo`
and parts that no property gives (arrows, cross, scroll bars…).

A layout changes the appearance of a type with a type style, and that of a node with a named style
or a property (§ 5.3). The styles shared by an application go in a file that its layouts import:

```
$accent = #f2a541;

style Button {
    background: #2a2e35;
    :hover { background: #343a42; }
}

style Toggle {
    color: $accent;
}
```

In C++, the six colors are a `sle::ThemeOptions`, given to the constructor of the engine:

```cpp
sle::Engine engine;   // colors of Dear ImGui
sle::Engine light(sle::ThemeOptions{
    .background = sle::Colors::White,
    .foreground = sle::Colors::Gray900,
    .control = sle::Colors::Gray200,
    .border = sle::Colors::Gray300,
});
```

### 11.3 Fonts, icons and images

Before loading, the host loads the fonts and registers the default font and the icons (name and
shapes on a 24 × 24 grid, used by `icon`). The language predefines none of these names: a written
name that is not loaded or registered is an error on loading.

- A **family**, name used by `font` and `font-name`, groups up to four **faces**: regular, bold,
  italic and bold italic, each one from a font file, and **fallback fonts**, which give the
  characters missing from its faces (♭, ♯…). The host loads one face per call, from a file or from
  bytes in memory, with its family, its weight and its style, or as a fallback of the family. A
  face loaded again replaces the previous one.
- A family has a regular face, the other faces are optional (§ 9.17). A family without a regular
  face is an error on loading the layout that names it.
- `regular`, `bold`, `normal` and `italic` are not family names: loading a face under one of them
  fails.
- The **default font** is the family and the size of the virtual root, inherited by the root and
  its descendants, in its regular face.

The engine itself uses the icon `chevron`, arrow of a `Combo`, and the icon `close`, cross of a
`Dialog`, replaced by two lines if it is missing. The C++ engine has the family `ui` at 14 px, whose
regular face is the vector font embedded in Dear ImGui, and the icon `chevron`. Loading a face
returns `false`, with a diagnostic, if the file cannot be read or is not a TrueType font:

```cpp
engine.load_font_file("Inter-Regular.ttf", {.family = "ui"});
engine.load_font_file("Inter-Bold.ttf", {.family = "ui", .weight = sle::FontWeight::Bold});
engine.load_font_file("Inter-Italic.ttf", {.family = "ui", .style = sle::FontStyle::Italic});
engine.load_font_data(symbols_ttf, {.family = "ui", .fallback = true}, "symbols");
engine.default_font("ui", 14);
engine.icon("play", play);
```

An **image** comes from one of two places:

- **File**, `image("path")` in the layout. The path is relative to the file that contains this
  notation, even when a variable or a component parameter carries the value elsewhere. It is
  searched like an import (§ 5.7): next to that file, in the memory tree of the host, then in its
  import folders. It is a string without interpolation, so that the file is read and decoded on
  loading: a file found nowhere or that is not a valid image is an error, at the place of the
  notation. A file used several times is read only once.
- **Host**, under a name. A name written in the layout must be loaded before it, like an icon: an
  unknown one is an error on loading. A name read from the data may be loaded at any time, even
  after the layout; an unknown one is a warning when drawing, and nothing is drawn. An image loaded
  again under the same name replaces the previous one, from the next draw on.

The format is PNG, with or without transparency. The host loads an image from a file or from bytes
in memory; this returns `false`, with a diagnostic, if it cannot be read or decoded:

```cpp
engine.load_image_file("placeholder", "placeholder.png");
engine.load_image_data("cover-12", png_bytes);
```

The illustrations of this document have the demo host, whose fonts, icons and colors are listed in
[examples/README.md](../examples/README.md).

### 11.4 Colors computed from eight of them

`ThemeOptions::CreateTheme(colors, mode)` computes the six colors of the engine from eight colors
and a mode, dark or light, with the rules of Bootstrap 5.3:

| Color | Default | Color | Default |
|---|---|---|---|
| `primary` | `#0d6efd` | `warning` | `#ffc107` |
| `secondary` | `#6c757d` | `danger` | `#dc3545` |
| `success` | `#198754` | `light` | `#f8f9fa` |
| `info` | `#0dcaf0` | `dark` | `#212529` |

Only `primary`, `light` and `dark` are used for now. The percentage is the part of `dark` in a mix
of `light` and `dark`:

| Color of the engine | Dark | Light |
|---|---|---|
| `background` | `dark` | white |
| `foreground` | 11% | `dark` |
| `control` | 90% | 6% |
| `border` | 80% | 11% |
| `primary` | `primary` | `primary` |
| `muted` | `foreground`, opacity 75% | `foreground`, opacity 75% |

```cpp
const sle::ThemeColor colors = {
    .primary = sle::Color::rgb(0x7C3AED),
    .dark = sle::Color::rgb(0x1E1833),
};
sle::Engine engine(sle::ThemeOptions::CreateTheme(colors, sle::ColorMode::Light));
```

## 12. Events

### 12.1 List of the events

| Event | Widgets | When | `$value` |
|---|---|---|---|
| `change` | `Combo` | choice in the list | index, integer |
| `change` | `ContextMenu` | menu opened or closed, asked for with `open` (§ 7.9) | open state, boolean |
| `change` | `Slider` | press, each move | number |
| `change` | `Splitter` | each move | size in px, number |
| `change` | `Tabs` | click on a tab other than the chosen one | index, integer |
| `change` | `TextEdit` | each modification | string |
| `change` | `Toggle` | click | boolean |
| `change` | `TreeItem` | click on its arrow, double click on its row | new open state, boolean |
| `click` | all, except `Overlay`, `Dialog`, `ContextMenu` and `Menu` | left button released on the pressed node | |
| `close` | `Dialog` | cross of the title bar (§ 7.8) | |
| `close` | `Overlay` | Escape or backdrop (§ 7.7) | |
| `double-click` | all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu` and `MenuItem` | second press of the left button | |
| `release` | `Slider` | end of the drag | number |
| `right-click` | all, except `Overlay`, `Dialog`, `ContextMenu`, `Menu` and `MenuItem` | right button released on the pressed node | |
| `submit` | `TextEdit` | Enter key, except `multiline` | string |

A component adds those of its `event` parameters (§ 5.4), and a registered widget those that it
declares (§ 13.5). Events only exist with an interactive output. An event unknown to the type is an
error on loading.

### 12.2 Values passed to the host

A handler calls an action (§ 13.3) with any expression: `$value`, variables, loop variables, fields
of the data, literals, computations. `$value` is the value of the event (§ 12.1); it is `null` if
the event has none.

```
for $track, $i in $tracks {
    Row {
        Toggle { text: $track.name; value: $track.muted; on change: mute($i, $value); }
        Slider { max: 100; value: $track.volume; on change: volume($i, ($value / 100)); }
        Button { text: "Remove"; on click: remove($track.id); }
    }
}
```

In C++, the types of the parameters of the lambda are checked against those of the arguments, on
loading when they are known there:

```cpp
engine.on("mute", [&](int track, bool muted) { … });
engine.on("volume", [&](int track, float volume) { … });
engine.on("remove", [&](const std::string& id) { … });
```

| Argument | Accepted C++ parameters |
|---|---|
| boolean | `bool` |
| integer, like the index of a `Combo` | integer type that contains it, floating point |
| decimal number | floating point |
| string | `std::string`, by value or `const std::string&` |

The `$value` of a `Slider` or a `Splitter`, written alone, is a decimal number even if it has an
integer value: an integer parameter is refused on loading. A number with a unit, a color, a symbol,
an array or an object is not an argument (§ 13.3). An action whose argument has the wrong type at
run time is not called, with a warning.

### 12.3 Node that receives a click

A click goes up from the node under the pointer to those that contain it, and stops at the first one
that **consumes** it: a single handler runs at most. A node consumes a click if it has a handler for
it; left click and double click go together, the right click apart. A `Button`, a `Tab`, a
`TreeItem` and a control (`Toggle`, `Combo`, `Slider`, `TextEdit`, `Splitter`) consume all the
clicks, even without a handler. A click in the page of a `Tab` goes up to its `Tabs` without going
through the `Tab` (§ 8.20), and a click in a sub-item of a `TreeItem` goes up to the `Tree` without
going through the item (§ 8.26). A node that has a `ContextMenu` consumes the click that opens its
menu, the right one, or the left one with `open-on: click` (§ 7.9). A state block consumes nothing. A disabled node (§ 9.12) stops the click
without effect, except the left click on a `TextEdit`, which only gives it the focus for the
selection.

A click does not leave a `Dialog` or an `Overlay`: it goes neither to what is under it, nor to the
node where it is written.

In a `Stack`, a child hides those that are behind it from the pointer where it has a `Button`, a
control, a background, a handler, a state block or a `tooltip`, or where it is disabled. Elsewhere
(`Label`, `Icon`, transparent container), it lets the pointer through.

### 12.4 Order of the events

The events of a frame are passed to the host after its drawing, in the order they occurred (§ 13.3).
On a same node:

- `Slider`: `change` on the press and on each move, then `release` and `click`;
- `TextEdit`: `change`, then `submit`;
- `Toggle`: `change`, then `click`;
- `Tab`: `change` of its `Tabs`, then `click` of the `Tab`;
- double click: `click`, `double-click` on the second press, then `click` on its release;
- node that has a `ContextMenu`: `click` or `right-click`, then its menu opens on the next frame,
  with `change` of the `ContextMenu` (§ 7.9);
- `MenuItem` chosen: its `click`, then `change` of its `ContextMenu`.

## 13. Interface with the host

This section describes what the engine exchanges with the host, without imposing a form of API.

### 13.1 Loading and drawing

- **Loading**: from a file or a source text, with a name for diagnostics. A source text given with
  a base directory is in that folder, otherwise at the root of the memory tree. Loading succeeds or
  fails as a whole; on failure, it reports its diagnostics (§ 15) and does not replace an already
  loaded tree.
- **Imports** (§ 5.7) and image files (§ 11.3): before loading, the host may give a memory tree,
  contents by relative path (layouts and images embedded in the executable, for example), and import
  folders on disk, in an order.
- **Strict mode** (optional): the host passes its data on loading, which then checks all the names
  and all the fields read from the global scope, in the whole program: branches not taken,
  components never instantiated, styles and action arguments included.
  - Fields are checked at all levels (`$song.author.name`, `$track.name` in
    `for $track in $tracks`), through nested `for`, variables and component parameters, for each
    instance.
  - The data must have all the keys that are read, even `null`. On the left of a `??`, a key is
    optional.
  - A field is missing if **none** of the possible values has it: `$track.muted` is accepted if at
    least one track has `muted`. A field read on something other than an object, a `for` over
    something other than an array, are errors.
  - Below an empty array, a `null` value or a computed key, nothing is checked. The length of arrays
    never is.
  - A variable declared in a single branch of an `if`, and which does not exist outside, is an error
    when it is read after that `if`.
  - The data given on loading is not kept; the drawn data may change, and a missing value then
    remains a warning.
- **Drawing**: the host asks for a node to be drawn (given identifier, or default root, § 7.5) in a
  given rectangle (the window for the whole screen), with a data document, an output and, for an
  interactive output, the state of the input.
- **Scale and font scale**: provided by the host on each draw (§ 7.1).

### 13.2 Registrations

Before loading, the host loads the font faces (with their font files, for text measurement) and
registers the default font and the icons (§ 11.3); the widgets (§ 13.5) and the actions (name and
parameter types). The colors of the engine are given when it is created (§ 11.2). These
registrations are used by the checks on loading. So are the images that the layout names; those
named by the data may be loaded at any time (§ 11.3).

### 13.3 Actions

```
on click: chord_picker_open($i);
on change: mixer_volume($i, $value);
```

- An action is a simple name (no `.` or `-`), followed by arguments between parentheses, mandatory
  even if empty.
- The arguments are evaluated when the interaction occurs, `$value` being the value of the event,
  alone or in a computation (`set(($value * 2))`, `open("{$value}.txt")`); the event passed to the
  host contains the name of the action, the list of arguments (JSON model values) and the path of
  the source node.
- An argument is a boolean, a number without a unit or a string, not an array or an object: pass its
  index (`select($i)`) or one of its fields (`select($track.id)`). In strict mode, it is an error on
  loading when the data shows it.
- On loading, an unregistered action or a different number of arguments is an error. At run time, an
  argument of the wrong type produces a warning (once per action) and the event is ignored.
- **Order**: the events of a frame are passed to the host **after** the drawing of that frame, in
  the order they occurred. The tree and the data do not change during the traversal.

### 13.4 Global scope

- The global scope is only read: the file never writes it, and the engine does not either.
- `value: $name;` displays the value; a change goes through an action
  (`on change: tempo_set($value);`). The host modifies its data and applies the side effects of the
  change; the new value is displayed at the next frame.
- A state that only the user interface needs is kept by the engine when the type provides it (tab
  of a `Tabs`, open items of a `Tree`, without `value`), otherwise by the host.
- During text editing or a drag, the engine keeps the transient state (text being edited, caret,
  scroll position) associated with the path of the widget.

### 13.5 Registered widgets

The host may register a widget type: name (uppercase), accepted properties with their type, events,
drawing function and, optionally, measurement function.

The **measurement function** (§ 7.6) receives the constraints (maximum width and height, possibly
unlimited), the evaluated properties and the text measurement; it returns the desired size. Without
a measurement function, an `auto` dimension is 0: `width` / `height` must then be set, or the parent
left to stretch the widget (`grow`, `align: stretch`).

The **drawing function** receives the context **of the drawn node itself**: final rectangle (the
size available to draw itself, already computed by the layout), access to the output and to the text
measurement (§ 14), interaction state (hover, click; always inactive with a static output),
evaluated properties, inherited values (`font`, `color`, `zoom`), visible data and variables, and a
means of triggering the declared events. It only draws with the primitives of § 14.1, to appear in
all outputs.

## 14. Rendering model

### 14.1 Primitives

The engine draws everything with a small set of primitives, which each output (`Painter`)
implements:

| Primitive | Parameters |
|---|---|
| `rect` | rectangle, fill, stroke, corner radii |
| `circle` | center, radius, fill, stroke |
| `path` | commands (move, line, cubic Bézier, close), fill, stroke |
| `text` | baseline point, font (family, size), color, text |
| `image` | image, rectangle of one copy, repeated axes, visible area, corner radii of this area, opacity |
| `push_clip`, `pop_clip` | start and end of a rectangular clip area (nested) |
| `begin_node`, `end_node` | optional: start and end of a node (path, type, source position) |

The engine computes the size and the place of the images itself (`fit`, `background-size`,
`background-position`): an output only receives the final rectangle of one copy, which may go beyond
the visible area, and cuts it there. A layer is one call, even repeated: each output repeats it with
its own means.

Coordinates in output pixels, scale and `zoom` applied; RGBA colors, opacity is in the alpha.

### 14.2 Text measurement

The engine measures text (width, line height, baseline) from the registered font files,
independently of the output. It does the truncation with "…" and the alignment itself: an output
only receives already placed text. All outputs thus share the same positions; only the antialiasing
of glyphs may differ.

Measurement convention (that of ImGui), from the font metrics (ascent `a`, negative descent `d`, in
font units):

- the **size** of a font is its **line height**: `a − d` is the size in pixels (§ 7.1), without line
  gap. It is not the em size of CSS: an output that expects an em (SVG, HTML) converts with
  `em = size × units per em / (a − d)`;
- the **baseline** is at `top of the line + ⌈a × size / (a − d)⌉`;
- the **width** of a text is the sum of the advances, without kerning or ligatures, rounded up to
  the pixel;
- each face of a family has its own metrics: a bold or italic text is measured with the file of
  its face (§ 9.17);
- a character missing from the face is taken from the fallback fonts of its family (§ 11.3);
- a `Label` has one line per `\n`; taller than its lines, it centers them vertically. With `markup`,
  the fonts of a line share its baseline (§ 9.28).

### 14.3 Interactive and static outputs

- An **interactive** output also provides the input (pointer, buttons, wheel, keyboard, focus) and
  produces events.
- A **static** output draws a frozen state: no hover or press, closed lists, scrolling areas at
  their current position, `TextEdit` without a caret, no tooltip, no context menu. An option may
  force a state (hover of a given path) to document a screen.

### 14.4 Native widgets of a library

All the builtin types are drawn with the primitives. An implementation may, in an interactive
output, entrust a widget to the graphics library of the platform when redoing its interaction would
be too costly (typically text editing). It must then keep, for the other outputs, a drawing with the
primitives, as close as possible to the native appearance. A slight difference in appearance is
accepted for these widgets only.

## 15. Diagnostics

| Category | Moment | Effect |
|---|---|---|
| syntax | loading | loading fails |
| check | loading | loading fails |
| runtime | drawing | warning, once per cause |

- **Check**: unknown type, property, symbol, style, component or action; variable or field missing
  from the data in strict mode (§ 13.1); value of the wrong type; number of arguments of an action;
  duplicate identifiers; invalid `NodeRef`; `Tooltip` written as a node; circular dependency between variables or between styles; length without a unit, unit
  rejected by the property, incompatible units in a computation, when the units are known on loading
  (§ 7.1); image file not found or invalid (§ 11.3).
- **Runtime**: variable not found, missing field or index, index that is not a whole number,
  argument or operand of the wrong type, invalid color, division by zero, invalid type, keyword or
  unit of a value that comes from the global scope, `value` of a `Combo` out of its `items`, style
  named by a variable that is unknown, in a loop or not applicable (§ 5.3), image or icon name read
  from the data and not loaded (§ 11.3), tag of a `markup` that is unknown or badly closed, property
  of a tag that is wrong or without effect (§ 9.28).

A diagnostic must give the file, the line and the column (counted from 1, columns in code points),
and a message: `main.layout:42:17: ';' expected`. The engine must report all the check errors it
finds, not only the first one. It may stop at the first syntax error of a file: that file is then
not checked, and the loading fails.

The engine gives each diagnostic to the host, which chooses where to write it; without a choice, it
is written on the standard output. A runtime diagnostic is given again after a new loading.

## 16. Decisions and open questions

Decided:

- Basic arithmetic (`+ - * /`) and conditional expression (`cond ? a : b`) between parentheses,
  comparisons, `&&`, `||`, `??`; no functions except `lighten`, `darken`, `mix` and `contrast`,
  which compute a color, and the notation `image("path")`, which names a file.
- Actions in C function call syntax (`chord_picker_open(…)`), without dotted notation.
- `#` for the identifier of a node and for colors, distinguished by their place.
- Component events: parameter `event change`, triggered by `trigger change(…)`.
- Free order at file level; node split with a `NodeRef` (`Row #brand;`), type checked.
- Named styles without a type; `style Type { … }` for the type style.
- A single notation `$`; nested scopes (handler, block, component, layout, global), read from the
  innermost to the global one; declaration always local; the global scope is never written by the file.
- No `bind`: every interaction goes through an action of the host, which applies its side effects.
- Block read from top to bottom, variable that can be declared again; a node and an iteration have a
  scope, an `if` has none. No keyword to write in an outer scope.
- Strict mode: data passed on loading, rather than a list of names declared by the host.
- Appearance settings that can change at run time: `$x = $x ?? default;`.
- Colors `#rrggbb`, `#rrggbbaa`, `rgb(r, g, b)`, `rgb(r, g, b, a)` (opacity from 0 to 1);
  `lighten(c, n%)` and `darken(c, n%)` in OKLCH, `mix(c1, c2, n%)` in RGB, `contrast(c)` white or
  black.
- Rendering with primitives, identical in all outputs.
- `.layout` extension.
- `style` defines a style, `use` applies it, in a node or another style. `use` is only for styles: a
  component is written like a builtin type.
- A block is applied from top to bottom; a shorthand stands for the properties it covers.
- Border drawn inside, over the padding, without taking space (§ 7.2), like ImGui.
- Font size = line height, rounded to the pixel; font scale of the host (§ 7.1, § 14.2).
- Bold and italic: faces of a family (`font-weight: regular | bold`, `font-style: normal |
  italic`), loaded one by one by the host; a missing face is replaced by the regular one, without
  synthetic bold. Shorthand `font: [family] [weight] [style] [size]`, in this order: a weight and a
  style not written are set back, as in CSS; a family and a size not written keep their value
  (§ 9.17, § 11.3).
- Fallback of each property of each type, written explicitly: a value, `inherited` or `default`,
  the value of the virtual root (§ 10). No implicit value.
- Virtual root: `color` `foreground`, `font-name` and `font-size` of the default font, inherited by
  the root that does not write them (§ 10, § 11.3).
- Controls (`Button`, `Toggle`, `Combo`, `Slider`, `TextEdit`): `color`, `font-name` and
  `font-size` of the virtual root (`default`), not of the parent, as in CSS; `text-align` stays
  inherited (§ 9.8, § 9.17, § 10).
- `TextEdit`: padding `3px 5px`, on one line as on several, around a content 16 px high; on one
  line, the line is centered in it (§ 8.22, § 10).
- Six colors of the engine, the only color names, given when the engine is created and fixed
  afterwards; the appearance of a type is changed by a type style (§ 11.2).
- Lengths always typed, without a default unit: `px` logical, `dpx` output pixel, `%`, `em` for
  fonts (§ 7.1); only the literal `0` needs none; computations without conversion between units
  (§ 6.2).
- Modal and centered `Overlay`, opened by a boolean of the data; the engine emits `close` and does
  not close it itself (§ 7.7).
- Non-modal `Dialog`, always movable by its title bar, opened in the same way; a modal one is a
  `Dialog` in an `Overlay` (§ 7.8).
- State blocks `:hover` and `:pressed`: the state wins over the other properties, all of them are
  allowed (§ 5.11). The hover goes up the whole tree, a click stops at the node that consumes it
  (§ 12.3).
- `enabled` (§ 9.12): inherited by the content; state `:disabled`, otherwise half opacity; the click
  goes nowhere; tooltip, scrolling and selection of a `TextEdit` kept.
- `Slider`: bounds `0` and `100`, `step: 1;`, `max - min` multiple of `step`; value
  `min + k × step`, shown with the decimals of `step` or of `min` (§ 9.29, § 9.42).
- Frame of `Combo`, `Slider` and `TextEdit`: their `border` (`1dpx border`) and their `rounding`,
  `primary` with the focus for a `TextEdit`; that of a `Toggle` is `1dpx`; the line under the title
  bar of a `Dialog` has the color and the thickness of its `border-top` (§ 8, § 9.4).
- Tooltip: `tooltip` property, a text, with its tags if the node has `markup`, on all the nodes
  except `Overlay` and `Dialog`; appearance given by the type style `Tooltip`; shown after 500 ms
  without moving, fixed, in front of everything (§ 8.24, § 9.50). A node `Tooltip { … }` with a
  rich content may come later.
- No automatic wrapping in a `Label` or a `TextEdit`: a line ends only at a `\n`.
- Several appearances in a text: tags in the string, so that it can come whole from the data, and
  not child nodes. A tag names a style: the data says what stands out, the layout how. `<style …>`
  writes the properties in the text, for what the layout does not foresee. Read only with
  `markup: true;`, by all the types that have a `text`, and in the `items` of a `Combo`. A frame (background, border) on a run, that
  a `Row` cannot surround, but still none on the `Label` (§ 9.28, § 9.46).
- `ContextMenu`, opened by a click on its parent, right by default, left with `open-on: click` (a
  "⋮" button), after the `click` or the `right-click` of the parent if it has one; at the pointer
  after a right click, under the parent otherwise; open state kept by the engine without `open`, by
  the host with it, signaled by `change`; items `MenuItem`, submenus `Menu`, `Separator`; content
  evaluated on opening, fixed until the closing; in front of everything (§ 7.9).
- `Tabs` of `Tab` nodes, a title and a page each; chosen tab kept by the engine without `value`, by
  the host with it, signaled by `change`; `auto` size of the largest page; state `:checked` of the
  chosen `Tab`, otherwise a mark `primary` (§ 8.20, § 8.21).
- `Tree` of `TreeItem` nodes, a row each (arrow, icon, text, then children of the row) and its
  sub-items under it; open state kept by the engine without `open`, by the host with it, signaled
  by `change`; selection written by the host with `selected`, state `:checked`, otherwise a
  background `primary` (§ 8.25, § 8.26).
- Recursive component: only in the content of its root, stopped by the data, at most 100 nested
  instances (§ 5.4).
- No table type: a table is written with a `Grid` (§ 8.6).
- No key for the iterations of a `for`: the kept state follows the index, and the host does not
  shift a list while the user interacts with it (§ 5.6). To be reconsidered with a real case.
- `:checked` also for a `Toggle` (its `value`) and a `MenuItem` (its `checked`, which draws a check
  mark in place of the icon, § 9.7); `:focus` for a `TextEdit` being edited, applied after
  `:checked` and before `:hover`, excluded by `:disabled`; a `:focus` block that writes the border
  replaces the frame `primary` (§ 5.11). The other controls will have `:focus` with the keyboard.
- Images: `image("path")` is always a file, searched like an import and checked on loading; any
  other value is a name loaded by the host. No distinction by quotes or by extension, no search from
  one to the other (§ 9.22, § 11.3).
- Background: names, values and initial values of CSS, with `background` as the shorthand of the
  `background-*` properties, and not as a synonym of `background-color`: what it does not write is
  set back. In `background`, a name is always a color; an image of the host is named in
  `background-image` (§ 9.3).

Open, from the highest priority to the lowest:

1. Errors when drawing: each wrong or missing value gives a warning, written on the standard output
   or where the host chooses (§ 15); find a visible report in the window.
2. Registered widgets (§ 13.5): API provisional, in an internal header
   (`sle/internal/widget_type.hpp`).
3. Keyboard shortcuts declared in the file (`on key "Space": transport_play();`).
4. Text: undo in a `TextEdit`.
5. Keyboard: Tab from one control to the next, controls other than `TextEdit` usable with it;
   arrows, Enter, left and right in a context menu (§ 7.9); arrows in the bar of a `Tabs` and in a
   `Tree`; `:focus` of these controls.
6. Hot reload (reading a modified file again while keeping the previous tree on error).
7. `Dialog`: size changed by the user, place saved from one run to the next.
8. Several roots in a frame with an interactive output (§ 7.5): the interaction state is shared,
    and the presses only reach the first root drawn.
9. Forced state of a static output, like the hover of a path (§ 14.3): specified, not implemented.
    Also an open context menu, to illustrate § 8.4, § 8.10 and § 8.11.
10. Tooltip with a rich content: a node `Tooltip { … }` written in the node, or a component (icon,
    image, several columns), instead of the text of `tooltip` (§ 8.24).
11. Font weights other than `regular` and `bold` (`300`…`900`, as in CSS), synthetic bold or
    italic for a missing face.
12. `Tabs`: bar narrower than its tabs (scrolling, menu of the hidden tabs), bar on another side,
    tabs closed or moved by the user.
13. `Tree`: the sub-items of a closed item are built at each frame (cost of a very large tree);
    items moved by the user (drag and drop), renamed in place; lines between the levels.
14. Host with its own loop (`Engine::frame()` over the whole display): the engine does not tell
    whether the pointer is over one of its nodes, so a click on a `Button` also reaches the host;
    and the rectangle of a node is only found by its path in `Engine::boxes()`, not by its id.
15. Images: other formats (JPEG, SVG), an image cut in nine parts whose corners keep their size,
    opacity of a background image or color as a layer (veil over a photo), place of the image in an
    `Image` with `cover`, image in a `Button`, a `MenuItem` or a `TreeItem` in place of its icon.
16. `markup` (§ 9.28): later, tags in `shortcut`, run that receives a click (link), image in the text
    (icon among the words).
