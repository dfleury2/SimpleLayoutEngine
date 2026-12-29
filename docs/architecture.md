# SimpleLayoutEngine — classes of the engine

State of the code as of 2026-12-02: who owns what, who calls what. To be read again before modifying
the implementation; to be updated with it.

## 1. Overview

```mermaid
classDiagram
    direction LR

    namespace Public {
        class Engine {
            +Engine(ThemeOptions, LogReporter) log_reporter(LogReporter)
            +colors() load_font_file() load_font_data() load_font() default_font() icon()
            +on(name, lambda) register_action(name, ActionSpec)
            +load_file() load_text() set_unsaved_text()
            +draw(id, area, data, Painter, DrawOptions)
            +frame(id, data, FrameOptions)
            +backend(Backend, WindowOptions) run(data) run_loop(on_frame) quit() set_window_title(title)
            +set_window(window) release_window() process(event) render(data)
            +show(id) debug_tools(enabled)
            +ask_open(options, on_chosen) ask_save(options, on_chosen) asking_file()
            +boxes() files()
        }
        class Painter {
            <<abstract>>
            +rect() circle() path() text()
            +push_clip() pop_clip()
            +begin_node() end_node()
        }
        class FontMetrics {
            +FontMetrics(FontFamilies) font() width() ascent() truncate()
        }
        class FontFile
        class LayoutBox
        class EventHandler
        class LogReporter {
            +report(Diagnostic)
        }
        class Diagnostic
        class DrawOptions
        class FrameOptions
        class ImGuiPainter
        class ImGuiFonts
        class ThemeOptions {
            +background foreground control border primary muted
            +get(EngineColor)
            +CreateTheme()$
        }
        class IconShape
        class ActionSpec {
            +params : ParamType[]
            +invoke(span~ActionArg~)
        }
    }

    namespace Internal {
        class EngineImpl["Engine::Impl"] {
            +read() load()
        }
        class Program
        class StyleSheet {
            +add() find() find_type()
            +check_cycles() check_used()
        }
        class Loader["Loader (loader.hpp)"] {
            +collect() resolve_references() check()
            +infer()
        }
        class Builder["Builder (builder.hpp)"] {
            +build_root() eval()
        }
        class Renderer["Renderer (renderer.hpp)"] {
            +layout() resolve_root() measure() place()
            +place_floating() paint()
        }
        class Widget
        class Properties["Properties (properties.hpp)"] {
            +find() contains() erase()
        }
        class Box
        class Length
        class RuntimeLog
        class FrameContext
        class Interaction {
            +update(Widget, Input, QueuedEvent[])
            +hovered()
        }
        class QueuedEvent
        class PropSpec
        class Value {
            -variant v_
            +from_px() from_symbol() from_json()…
            +is~T~() get~T~() quantity() text() data()
        }
        class Quantity["Quantity = double | Px | Dpx | Percent | Em"]
        class DataRef
        class AstDocument["ast::Document"]
        class AstStatement["ast::Statement = Import | Declaration | Style | Component | Node"]
        class AstMember["ast::Member"] {
            +variant : Node | NodeRef | Use | Property | Handler | Declaration | If | For
            +is~T~() get~T~()
        }
        class AstProperty["ast::Property"]
        class AstExpr["ast::Expr"] {
            +variant : Literal | Var | Symbol | Field | Index | Interp | Rgb | ColorFunction
            +variant : Not | Negate | Arithmetic | Comparison | Equality | Logical
            +variant : Coalesce | Conditional
            +pos : Pos
            +is~T~() get~T~()
        }
    }

    Engine *-- EngineImpl : pimpl
    EngineImpl *-- Assets
    EngineImpl *-- TypeRegistry : fallbacks resolved with ThemeOptions
    Assets *-- ThemeOptions
    EngineImpl *-- "0..*" ActionSpec : actions
    EngineImpl *-- Program
    EngineImpl o-- LogReporter : shared_ptr
    LogReporter ..> Diagnostic : receives
    EngineImpl *-- "0..*" LayoutBox
    EngineImpl *-- Interaction : state between frames
    EngineImpl *-- "0..*" QueuedEvent : queue for dispatch()

    Assets *-- "0..*" IconShape
    FontMetrics ..> Assets : view of fonts
    Assets o-- "1..*" FontFile : shared_ptr

    AstDocument *-- "0..*" AstStatement
    AstStatement *-- "0..*" AstMember : body (Component, Node)
    AstStatement *-- "0..*" AstProperty : body (Style), with use
    AstStatement *-- "0..*" AstExpr : values
    AstMember *-- "0..*" AstMember : body / else_body
    AstMember ..> AstProperty : alternative
    AstProperty *-- "0..*" AstExpr : values
    AstMember *-- "0..*" AstExpr : values, args, condition, array
    AstExpr *-- "0..*" AstExpr : operands (Indirect), parts, args
    AstExpr *-- Value : Literal
    Value ..> Quantity : numbers
    Value o-- DataRef : host array or object, not owned
    Program *-- "0..*" AstStatement : Component, Declaration, Node
    Program *-- StyleSheet : styles
    StyleSheet *-- "0..*" AstStatement : Style
    StyleSheet ..> PropSpec : check_used

    Loader ..> AstDocument : reads
    Loader ..> Assets : checks against
    Loader ..> ActionSpec : checks against
    Loader ..> PropSpec : schema.cpp
    Loader --> Program : fills

    Builder ..> Program
    Builder ..> StyleSheet : applies
    Builder --> Widget : builds
    Builder ..> RuntimeLog

    Widget *-- "0..*" Widget : children
    Widget *-- Box
    Widget *-- Properties : props
    Properties *-- "0..*" Value
    Widget *-- "0..*" EventHandler
    Box *-- Length

    FrameContext o-- Assets
    FrameContext o-- DrawOptions
    FrameContext o-- RuntimeLog
    Renderer ..> FrameContext
    Renderer ..> Widget : measures, places
    Renderer ..> Painter : draws
    Renderer --> LayoutBox : produces
    LayoutBox *-- "0..*" EventHandler

    Interaction ..> Input : reads
    Interaction ..> Widget : hit tests
    Interaction --> QueuedEvent : queues
    QueuedEvent ..> ActionSpec : dispatch_events, call_action
```

## 2. A frame: loading then drawing

```mermaid
sequenceDiagram
    participant H as Host
    participant E as Engine::Impl
    participant P as parse_document
    participant L as load_program (Loader)
    participant B as build_tree (Builder)
    participant R as layout_tree / draw_tree (Renderer)
    participant I as Interaction
    participant D as Painter

    H->>E: load_file(path)
    E->>P: source → ast::Document (imports read recursively)
    E->>L: documents + assets, actions, globals
    L-->>E: Program, diagnostics
    E->>H: LogReporter::report(Diagnostic), for each one
    H->>E: frame(id, data) : Input read from ImGui, ImGuiPainter
    E->>B: Program, root node, data
    B-->>E: Widget (concrete tree of the frame)
    E->>E: link_parents(Widget)
    E->>B: choose_tabs, open_tree_items(Widget, kept by the Interaction)
    E->>B: apply_states(Widget, hovered and pressed nodes of the previous frame)
    E->>R: layout_tree(Widget, area, FrameContext)
    E->>I: update(Widget, input) : hover, press, drag
    I-->>E: QueuedEvent[], hovered and pressed nodes, chosen tabs, open items
    E->>B: choose_tabs, open_tree_items, apply_states, layout redone if a state changed
    E->>B: build_tooltip_style, if a tooltip is shown (type style Tooltip)
    E->>R: draw_tree(Widget, FrameContext + hovered, tooltip)
    R->>D: rect / text / path…
    R-->>E: LayoutBox[]
    E->>H: dispatch : lambdas registered by on(), in event order
```

`Input` (internal, `internal/interaction.hpp`) is filled by `frame()` from ImGui. With `draw()`
(static output), there is neither hover nor events, and the state of `Interaction` is left
untouched.

## 3. Styles: from the sheets to the drawn properties

The `StyleSheet` keeps the styles as they are written; the `Builder` evaluates them and stacks them
for each node, each level written over the previous ones; `apply_states` adds the states at each
frame; the `Renderer` only fills, from the parent, what is still missing.

```mermaid
flowchart TB
    subgraph Load["Loading: StyleSheet, static"]
        FS["Styles of the files<br/>style name, style Type"]
        CK["Checks: duplicates, cycles,<br/>properties of the type, fonts and icons"]
    end
    subgraph Build["Building of a node: Builder::merge, values evaluated"]
        L2["1. style Type of the files"]
        L3["2. block of the node, in writing order,<br/>each use expanded in its place"]
        P["Widget::props, shorthands written through set_prop"]
    end
    subgraph Frame["Each frame: apply_states"]
        S["state blocks, hover then pressed"]
    end
    subgraph Render["Renderer::resolve"]
        R["inheritance, units to pixels,<br/>colors of the engine, fallbacks of the types (get)"]
    end
    FS --> CK
    FS --> L2
    FS --> L3
    L2 --> L3 --> P --> S --> R
```

- A named style used by the block (`use`) is part of the block: it wins over the type style, and
  loses against what the block writes after it.
- A shorthand stands for the properties it covers: `padding: 3px` erases a `padding-top` written
  before it, at any level; a `padding-top` written after it keeps it.
- What no style writes is not in `Widget::props`: `get` gives the fallback of the type (height of a
  `Button`, color of a `Separator`…), there is no default style sheet.
- Tests: `test_stylesheet.cpp` (static part), `cascade: …` in `test_builder.cpp` (priority between
  the levels and in the block), `apply_states: …` (states).

## 4. Role of each internal header

- `internal/value.hpp`: `double`, `Px`, `Dpx`, `Percent`, `Em` (one type per unit), `Quantity`,
  `ArithmeticOp`, `arithmetic`, `Symbol`, `DataRef`, `Value`, `format_number` (`value.cpp`);
  `op_text`, text of an operator; `Overloaded`, visitor for `std::visit`.
- `internal/properties.hpp`: `Property`, names of the builtin properties created once as
  `std::string` (`Property::min_width`, `Property::margin_sides`…), used by the engine rather than
  literals, and by the tables of the schema (`schema.cpp`): the list of the builtin properties is
  only there; `Keyword`, likewise for the keywords of the enumerations (`left`, `stretch`…) and
  `auto`; `Properties`, properties of a widget by name (`find` gives a pointer, or `nullptr`).
- `internal/ast.hpp`: `ast::Pos`, `ast::Document`, and one class per kind of node, gathered by
  three `std::variant`: `ast::Expr` (expression), `ast::Member` (member of a block) and
  `ast::Statement` (file-level statement). Operators are types (`Add`, `ast::Less`, `ast::And`…)
  gathered by family in a `std::variant`: `ArithmeticOp` (`value.hpp`), `ast::ComparisonOp`,
  `ast::EqualityOp`, `ast::LogicalOp`. `ast::Indirect` stores apart a single operand of an
  expression, with deep copy. Traversals: `for_each_operand`, `for_each_choice` (values of a
  `? :`), `for_each_alternative` (of a `? :` or a `??`). Only `Pos::to_string` is implemented
  (`resolve.cpp`).
- `internal/parser.hpp`: `parse_document` (`parser.cpp`), with the parts that do not depend on
  cpp-peglib: `number_value`, `unescape`, `escaped_offset`,
  `split_interpolation` / `StringPiece`, `state_of`.
- `internal/schema.hpp`: `PropKind`, `PropSpec` (`keywords` of an enumeration), `Slot`,
  `is_builtin_type`, `builtin_properties`, `builtin_keywords`,
  `is_floating`, `property_spec`, `type_has_event`, `property_slot`, `slot_error`,
  `type_error`; `check_literal`,
  literal values of a property against its kind, the colors of the engine, the fonts and the
  icons, for the nodes and the styles (`schema.cpp`); `FontPart`, `font_part`, `written_font_part`,
  parts of the shorthand `font` whose order it checks; `split_layers`, `written_value`, layers of a
  background and the values known on loading; `unknown_image`; `kSliderDefaultMin`,
  `kSliderDefaultMax`, `kSliderDefaultStep`, bounds and step of a Slider that are not written. The
  properties and the events come from the builtin types of `widget_type.hpp`.
- `internal/widget_type.hpp`: `Fallback` (own value, `inherited`, `default`, shorthand, side),
  `PropertyDef` (kind, keywords, fallback), `WidgetType` (name, properties, events, floating),
  `builtin_types`, `builtin_type`, `common_properties`; `TypeRegistry`, the types of an `Engine`
  (builtin, then added by the host with `Engine::add_type`; both added by `add`, checked when added,
  each registry with its own instances), passed to `load_program` (kept by `Program::types`), to the
  checks of the styles and to `link_parents`; `builtin_registry`, the builtin types only;
  `virtual_root`, a `Widget` with a value for each property that a node keeps; `get`, value of a
  property on a linked node: written, otherwise the fallback of its type, up to the parents for
  `inherited`, from `spacing_side` for a side; `MeasureContext`, font measures and options given by
  the `Renderer` to a type that measures its content (`WidgetType::measure`); `DrawContext`, the
  same with the painter and the colors, for a type that draws itself (`WidgetType::draw`);
  `PointerContext`, input, events, capture of the pointer and engine services (list of a `Combo`,
  focus, size chosen by a `Splitter`, tab chosen in a `Tabs`, `TreeItem` opened or closed) given by
  the `Interaction` to a type
  that reacts to the pointer (`takes_clicks`, `press`, `drag`, `release`) (`widget_type.cpp`).
  `test_widget_type` checks that the table of the chapter Fallbacks of `language.md` and
  `langage.md` is the one of the code.
- `internal/background.hpp`: the `background*` properties, whose values are those of CSS:
  `background_layers`, the layers of a value; `split_background_layer` and
  `split_background_position`, a shorthand in the properties it covers; `background_error`, check
  shared by the loading and by the values of the data; `axis_position`, `background_size`,
  `background_layer_of`, place of each image when drawing (`background.cpp`).
- `internal/image_layout.hpp`: size and place of an image in a rectangle, without drawing:
  `ImageFit`, `proportional_size`, `fit_size`, `fit_rect`, `covered_area`, `first_copy`,
  `clip_polygon` (`image_layout.cpp`).
- `internal/imgui_images.hpp`: `ImGuiImages`, textures of the images drawn in an ImGui context,
  owned by that context (its hooks), destroyed after 120 frames without being drawn;
  `reduction_level`, `texture_pixels`, pixels of a texture (`imgui_images.cpp`).
- `internal/builtin_types.hpp`: builtin types that measure and draw themselves, and react to the
  pointer, each with the struct of what it needs to draw, filled by `get`: `Separator`, `Label`,
  `Icon`, `Image`, `Splitter`, `Toggle`, `Slider`, `Combo` (with its open list), `TextEdit`,
  `Button`, `Dialog`, `Tab`, `Tabs`, `TreeItem` with its `TreeItemRow` (`types/*.cpp`); `output_px`,
  `centered_square`, `text_lines`, `slider_fraction`, `splitter_dragged_size`, `line_selection`,
  `tab_index`, `shown_tab`, `tab_page`, `tree_item_depth`, `has_sub_items`, `tree_item_open`,
  `tree_rows`. `Renderer::measure` measures the children of a container (flex, `Grid`, `Scroll`,
  `Stack`, `Dialog`, `Tabs` with all its pages, `Tree` with its rows, the row of a `TreeItem`),
  takes at least the size given by
  `WidgetType::measure`, then adds the padding and the border. The `Renderer` draws the background
  and the border of a node (from `get`, so with the fallbacks of its type), unless its type draws
  them (`draws_decor`, `Dialog`), then calls `WidgetType::draw`, then the children. The
  `Interaction` passes the left press to the type of the node that consumes it; `Toggle`, `Combo`,
  `Slider`, `Splitter` and `Tab` capture the pointer until the release, `TextEdit` takes the focus,
  `TreeItem` captures it on its arrow. A `Tab` is the place of its title in the bar: the `Renderer`
  hides the page of a `Tab` that is not chosen (`Widget::checked`), and `chain_to` leaves a `Tab`
  out of the chain of a node of its page. A `TreeItem` is its row: the `Tree` places the rows of its
  open items (`tree_rows`), the `Renderer` hides the sub-items of a closed one (`Widget::open`),
  the flow of its row skips them, and `chain_to` leaves a `TreeItem` out of the chain of a node of
  its sub-items.
  The text editing, the open list of a `Combo`, the `Dialog` title bar, the scroll bars and the
  tooltip (delays, shown node) stay in the `Interaction`; the `Renderer` draws the tooltip last, a
  node `Tooltip` with one `Label` per line, laid out alone.
- `internal/stylesheet.hpp`: `StyleSheet`, styles as they are written, named and of a type, without
  evaluation: `add` (duplicates), `find`, `find_type`, `for_each_use`, `for_each_style`,
  `check_cycles`, `check_used` (styles used by a type; the values are checked by a function given by
  the `Loader`) (`stylesheet.cpp`).
- `internal/program.hpp`: `Actions`, `Program` (its `StyleSheet` `styles`, those of the files, and
  its types `types`), `component_root_type`, `instance_type` (type drawn for an instance, through
  the components whose root is a component), `floating_name`, `load_program` (`resolve.cpp`); strict mode: `StrictData`, `check_data`
  (`check_data.cpp`), called by `load_program` after its own checks, with `DataShape` (possible
  values in the document), `either_shape` and `data_path_text`. The assets and the actions are
  members of `Engine::Impl`, passed to each stage as needed.
- `internal/loader.hpp`: `Loader` (`resolve.cpp`). Its stages `collect`, `resolve_references` and
  `check` are called in this order by `load_program` (`check` refuses a component that is its own
  root, `roots_itself`); `infer` gives the type of an expression known on loading
  (`Loader::StaticType`, in `Loader::Scopes`); `merge_branches`, types left by the two branches of
  an `if`. `may_write`: a style that may write a property, directly or through the styles it uses.
- `internal/runtime_log.hpp`: `RuntimeLog`, warnings of the building, the drawing and the calls of
  actions, once per cause (`build.cpp`). `Engine::Impl::report_once` gives them to the
  `LogReporter`, once each until the next loading.
- `internal/widget.hpp`: tree of a frame: `Length`, `Box`, `align_offset`, `SplitInfo`,
  `DialogInfo`, `WidgetHandler`, `StateProp`, `Widget` (its properties in `Properties`, its parent
  linked by `link_parents` (`build.cpp`) after `build_tree`, then `children` and `floating`
  unchanged until the end of the frame); `open_overlays`, `open_dialogs` (`interaction.cpp`).
- `internal/call_action.hpp`: `to_action_arg`, `expected_arg`, `given_arg`, `event_value_type`,
  `call_action` (`action.cpp`).
- `internal/color_math.hpp`: computations behind `Color`: `srgb_to_linear`, `linear_to_srgb`,
  `Oklch`, `to_oklch`, `to_linear_rgb`, `is_displayable`, `oklch_to_color`, `move_lightness`,
  `rgb_arguments` (`color.cpp`).
- `internal/builder.hpp`: `build_tree`, `choose_tabs`, `open_tree_items`, `apply_states`, `Builder`
  (`build.cpp`): `build_root`, an instance of a component deeper than 100 nested ones skipped with
  a warning (recursive component not stopped by the data), and
  `eval`, value of an expression in a `Builder::Scope`. A `Builder` is created by
  `std::make_shared`: the arguments computed when the event occurs keep it. `node_state`, state of a
  node with state blocks; `set_property` and `set_font`, a property written over the others, a
  shorthand in the properties it covers.
- `internal/renderer.hpp`: `FrameContext`, `layout_tree`, `draw_tree`, `layout_and_draw`, `Renderer`
  (`render.cpp`): `layout` calls `resolve_root`, `measure`, `place` then `place_floating`; `paint`
  draws a laid out tree. The tree must be linked (`link_parents`): `resolve` reads `color`, the font
  and `text-align` through `get`, and a node whose value is that of its parent copies the parent's
  computed value (`inherits_from_parent`); `resolve_root` writes on the root the default font and
  the color `foreground` it does not write. Placement of a row or a column: `FlexItem`,
  `resolve_flexible_lengths` (CSS flex without wrapping), `justify_spacing`; `anchor_point`, corner
  of a node placed by `anchor` in a Stack or a Dialog. `OpacityPainter` and `drawn_dimmed`: a node
  disabled without a `:disabled` block.
- `internal/backend.hpp`: `BackendWindow`, `open_backend`, `poll_events` (`backend.cpp`,
  `backend_sdl3.cpp`, `backend_glfw.cpp`); windows of `Engine::run()`, `run_loop()` and
  `sle::run()`, events of all the windows of a backend read together. `HostWindow`,
  `attach_window`: ImGui backends on a window of the host (`Engine::set_window()`), not owned.
- `internal/debug_tools.hpp`: `DebugTools`, `id_stack_tool_shown`, `hover_imgui_node` (`debug_tools.cpp`):
  F1 key (`Engine::debug_tools()`), and node given by `Interaction::node_at` to the ID Stack Tool of
  ImGui while it is shown.
- `internal/file_browser.hpp`: `FileBrowser`, what the file dialog shows, without its drawing:
  directory, history, sort, search, filter, selection, name, file to replace, file chosen;
  `FileEntry`, `list_directory`, `compare_names`, `fold_case`, `matches_filter`, `path_steps`, texts
  of the columns (`file_browser.cpp`).
- `internal/file_places.hpp`: `FilePlace`, `user_places`, `computer_places`, `xdg_directory`,
  `is_hidden_file`: the only part of the dialog that depends on the system (`file_places.cpp`).
- `internal/file_dialog.hpp`: `FileDialog`, a `FileBrowser` shown by `layouts/file-dialog.layout` in
  an `Engine` of its own: actions, data, tree of the drives, keys; `rows_around`, `reveal_row`,
  `first_step_shown` (`file_dialog.cpp`).
- `internal/font_loader.hpp`: `freetype_font_loader`, `GlyphContrast`, `glyph_coverage`,
  `filter_glyph`, `glyph_oversampling` (`font_loader.cpp`); FreeType glyphs of the fonts of
  `ImGuiFonts`.
- `internal/utf8.hpp`: walk through UTF-8 text: `is_utf8_continuation`, `utf8_sequence_length`,
  `utf8_next`, `utf8_previous`; `append_utf8`, a code point encoded (`font_metrics.cpp`).
- `internal/markup.hpp`: tags in a text with `markup: true;`: `parse_markup` gives a `Markup`, its
  tags (`MarkupTag`, each one with the tag that contains it) and its runs (`MarkupRun`, characters
  and their innermost tag), with warnings; `split_markup`, `read_tag`, `unescape_markup`,
  `parse_tag_properties` (`<style …>`, each property read by `parse_document`), `is_predefined_tag`
  (`markup.cpp`). `TagPropertiesMemory` keeps the properties already read, since the tree is built
  again at each frame.
- `internal/rich_text.hpp`: text whose parts have their own appearance, for all the types with a
  `text` and for the tooltips: `rich_text` gives the `RichText` of a resolved node, its elements
  (`RichElement`: font, color, decoration and frame of the node, then of each tag) and its runs;
  `layout_rich_text` places them in lines (`RichLine`: pieces, and spans covered by the elements),
  `truncate_rich_line` cuts a line with "…", `draw_rich_line` draws it: frames, underlines and
  overlines, text, then lines through (`rich_text.cpp`). Outside a `Label`, `text_line_size` and
  `draw_text_line` measure and draw the text, or one of the `items` of a `Combo`, on a single line,
  with or without tags. The tags are read by the `Builder` (`Widget::markups`, one `MarkupText` per
  text that the node may show, state blocks included): each one is a `Widget` of type
  `markup_tag_type()`, out of the tree, whose parent is the tag that contains it or the node. The
  `Renderer` thus resolves its font, its color and its frame as those of a node, after the states.
- `internal/path_text.hpp`: paths from and to UTF-8: `to_utf8`, `to_generic_utf8`, `path_from_utf8`
  (`path_text.cpp`).
- `internal/import_source.hpp`: places of the loaded files: `memory_key`, key of a file of the
  memory tree (`Engine::add_source`), `memory_place`, `SourceLocation` (`engine.cpp`).
- `internal/svg_text.hpp`: texts of the SVG output: `svg_number`, `css_color`, `xml_escape`,
  `base64`, `css_string` (`painter_svg.cpp`).
- `internal/interaction.hpp`: `QueuedEvent`, `topmost`, `find_widget`, `event_arguments`,
  `queue_event`, `freeze_handlers`, `combo_items`, `ComboList` / `combo_list` (`visible_items`),
  helpers of the hit tests and of the diagnostics (`parse_pos`, `is_inside`, `declared_size`,
  `written_place`, `is_pointer_target`, `chain_to`, `click_consumer`, `printable_text`),
  `Interaction` (press, node that captured the pointer with its state, open list of a Combo, open
  context menu (`OpenMenu`), focused TextEdit with its `TextEditor`, hover, tab chosen in a `Tabs`
  without `value` (`kept_tabs()`), open state of a `TreeItem` without `open` (`kept_tree_items()`),
  kept by node path; its
  `Interaction::Pointer` is the `PointerContext` of a frame), `dispatch_events`
  (`interaction.cpp`). The drawing reads the `Interaction` through `FrameContext::interaction`.
- `internal/scroll.hpp`: scrolling, without input or drawing: `scroll_layout` / `ScrollLayout`
  (visible part, `ScrollBar`, `thumb`), `ScrollState` (position, dragged thumb) (`scroll.cpp`). `Interaction`
  keeps a `ScrollState` per path (`Scroll`, `multiline` `TextEdit`). The layout of a `Scroll`
  (`Widget::scroll`) reads its position, and that of a `Row` or a `Column` the sizes chosen by a
  `Splitter` (`Widget::split`); `Engine` redoes it before drawing if `Interaction` changed them.
- `Overlay` (L § 7.7): `build_tree` puts them in `Widget::floating`, apart from `children`, so that
  the layout, `topmost` and the drawing of their parent ignore them. `open_overlays` returns them in
  reading order; `Interaction::update` takes the topmost one in place of the root.
- `Dialog` (L § 7.8): also in `Widget::floating`. `open_dialogs` returns those of a layer (the root
  or an `Overlay`) from the back to the front, for the drawing and the hit tests. `Interaction` keeps
  this order and the moves, in px, by path. Its functions take the root of the layer to find a node
  by path, and the surface under the pointer (that root or a `Dialog`) to find one by position. The
  layout gives the title bar, the cross and the bounds (`Widget::dialog`), and reads the move.
- `ContextMenu` (L § 7.9): also in `Widget::floating`, resolved with the tree but never placed
  (`place_floating` skips it). `consumer()` gives the click that opens it (right, or left with
  `open-on: click`: `opens_on_click`) to a node that has one (`context_menu_of`); after its
  `click` or `right-click`, `request_menu` asks for the menu: without `open`, it opens at the next
  frame (`menu_pending_`, `open_pending_menu`); with `open` (`host_keeps_open`), it only emits
  `change`, and `follow_host_menu` opens or closes it at each frame from `open`
  (`host_open_menu`). `OpenMenu` keeps a copy of the `ContextMenu` (`relink_parents`, arguments of
  its handlers evaluated), its parent, who keeps it open, its anchor (the pointer or the parent),
  the open `Menu` nodes, the highlighted row, the scroll of each menu and the `MenuLayout`, until
  the closing; `close_menu` emits `change` (false) and closes only a menu kept by the engine. While it is open, `update_menu` takes the pointer, the wheel and
  the keyboard. `Renderer::draw_menu` resolves the copy again with `:hover` on the highlighted rows,
  then draws each menu with the frame of the `ContextMenu`, after the list of a `Combo`.
- `internal/context_menu.hpp`: context menu without input or drawing: `context_menu_of`,
  `menu_rows`, `menu_text`, `menu_row_height`, `size_menu_panel`, `place_menu_panel`,
  `opens_on_click`, `host_keeps_open`, `host_open_menu`, `menu_layout` / `MenuLayout` (`MenuPanel`,
  `MenuRow`: place against an anchor, the pointer or the parent, submenus, columns, scroll)
  (`context_menu.cpp`).
- State blocks (L § 5.11): `build_tree` puts their properties in `Widget::states`, in writing order.
  `apply_states` writes those of the active states over `Widget::props`, and keeps the initial
  properties (`Widget::base_props`); `:checked` first, for the `Tab` that `choose_tabs` marked and
  the selected `TreeItem` that `open_tree_items` marked (`Widget::checked`). `Interaction` keeps
  the paths of the hovered nodes
  (`hovered_chain()`), from the root of the surface to the topmost node of `is_target()`, and gives
  the clicks to the first one of `consumer()`.
- `internal/text_edit.hpp`: editing of a `TextEdit`, without input or drawing: `clean_text`,
  `edit_value`, `edit_layout` / `EditLayout`, `LineAlign` (`text-align`), `reveal_caret`,
  `edit_lines`, `caret_at`, `caret_point`, `word_at`, `char_class`, `next_word`, `previous_word`,
  `TextEditor` (text, caret, selection) (`text_edit.cpp`).

Public header `theme.hpp`: `IconShape` / `IconDef`, `EngineColor` (the six colors of the engine,
`engine_color_name`, `find_engine_color`), `ThemeOptions` (their values, given to the constructor of
`Engine`, by default those of `ImGui::StyleColorsDark()` made opaque over `WindowBg`;
`CreateTheme` computes them from a `ThemeColor` palette; `theme.cpp`). Internal header
`internal/assets.hpp`: `Assets`, what an `Engine` holds besides the program: the `ThemeOptions`,
the fonts (`FontFamilies`, `font_metrics.hpp`: per family, up to four faces and fallback fonts,
`Assets::load_font`), the images loaded by the host under a name (`Assets::find_image`), the
default font and the icons (`Assets::engine_defaults`: font `ui` of ImGui at 14 px, icon
`chevron`). The `TypeRegistry` of an
`Engine` is built with its `ThemeOptions`: the fallbacks of the builtin types written with a color
of the engine (`control`, `1dpx border`…) are resolved once (`resolve_engine_colors`). Changing the
colors means creating another `Engine`. `FontMetrics` is a view of `Assets::fonts`, without copy,
built when needed (`Renderer`, `Interaction::update`): a face loaded by
`engine.load_font_file(…)` is seen immediately.

Public header `image.hpp`: `ImageFile`, a PNG image (its bytes, its size, its pixels decoded once
by stb_image), shared by `ImagePtr`: kept by the AST (`ast::ImageSource`, filled by
`Impl::read_images` before the checks, each file read once per load), by `Assets::images` and by
`Value::Image`. A layout replaced while an image is drawn therefore leaves no dangling reference.
`geometry.hpp`: `ImageFill`, what `Painter::image` receives: the rectangle of a copy, the axes on
which it is repeated, the area and the corners that cut it.

Unit tests: one file per header (`sources/tests/test_<header>.cpp`). `sources/tests/helpers.hpp`:
host registrations, loading of a single file, tree built and laid out (`laid_out`) and painter
without output, shared by the tests of the stages (`program`, `loader`, `builder`, `renderer`,
`context_menu`, `interaction`).

## 5. Points to discuss

- **The `Widget` is rebuilt on each `draw`** from the AST: no persistent tree. The interaction state
  (`Interaction`) is kept apart in `Engine::Impl` and finds its nodes again by path; in a
  `for`, the state follows the index, not the item (L § 5.6).
- **Typed actions (2026-11-29)**: `Engine::on(name, lambda)` deduces the parameter types
  (`action.hpp`), checked on loading; `Engine::frame()` calls at the end of the frame the lambdas
  of the events of its interactive drawing (`call_action`). Done: all the events of L § 12 for the
  builtin types. To do: automatic wrapping and undo of the `TextEdit`.
  `Engine::action(name, arity)` and `ParamType::Any` are removed (2026-11-29): every action is
  typed.
- **No `bind` (2026-12-13)**: the layout reads the data, only the actions of the host modify it,
  with their side effects. The engine never writes in the data: `frame()` and `run()` take a
  `const nlohmann::json&`, and a temporary document is accepted. `bind` is an unknown property.
- **Action arguments in the JSON model**: evaluated when drawing (`EventHandler::args`), or when
  the event occurs if they compute with `$value` (`WidgetHandler::computed`, which keeps the
  `Builder` for the duration of the frame), then converted back to `Value` by `dispatch()`. A
  quantity with a unit (`8px`) becomes the string "8px" and is therefore rejected by a numeric
  parameter.
- **The layout requires a font family** ("unknown font family" exception) even when the tree
  contains no text.
