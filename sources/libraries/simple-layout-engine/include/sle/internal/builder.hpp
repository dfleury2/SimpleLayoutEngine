#pragma once

#include <sle/internal/program.hpp>
#include <sle/internal/runtime_log.hpp>
#include <sle/internal/widget.hpp>

#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

// Building stage: Builder, widget tree of a frame from the program and the data (build.cpp).
namespace sle {

// --------------------------------------------------------------------------
// Building of the widget tree of a frame: variables, conditions, repetitions, components.
// --------------------------------------------------------------------------
Widget build_tree(const Program& program, const ast::Node& root, const nlohmann::json& data, RuntimeLog& log);

// --------------------------------------------------------------------------
// Node of type Tooltip with the properties of the type style `Tooltip`, none without it: appearance of the tooltips.
// --------------------------------------------------------------------------
Widget build_tooltip_style(const Program& program, const nlohmann::json& data, RuntimeLog& log);

// --------------------------------------------------------------------------
// Applies the state blocks to the properties of a built tree: paths of the hovered nodes, of the pressed one and of
// the TextEdit that has the focus, empty if none. A node that is not `enabled`, or in such a node, has the state
// :disabled alone, with :checked. A Toggle whose `value` is true and a MenuItem whose `checked` is true are checked.
// Returns true if the state of a node that has state blocks changed: the layout must be redone.
// --------------------------------------------------------------------------
bool apply_states(Widget& root, std::span<const std::string> hovered, const std::string& pressed, const std::string& focused = {});

// --------------------------------------------------------------------------
// Gives a built tree what puts the node of the preview in its state, before choose_tabs(), open_tree_items() and
// apply_states(): `enabled`, or the value that checks it. Nothing for the states of the pointer and of the focus.
// --------------------------------------------------------------------------
void preview_state(Widget& root, const StatePreview& preview);

// --------------------------------------------------------------------------
// Paths of the node of a preview and of those that contain it, from the root: hovered in the states of the pointer.
// --------------------------------------------------------------------------
std::vector<std::string> previewed_chain(const StatePreview& preview);

// --------------------------------------------------------------------------
// Marks `checked` the Tab shown by each Tabs of a built and linked tree (shown_tab), before apply_states():
// `kept`, the index kept by the engine for the path of a Tabs, 0 if it is not there.
// --------------------------------------------------------------------------
void choose_tabs(Widget& root, const std::unordered_map<std::string, std::size_t>& kept);

// --------------------------------------------------------------------------
// Marks `open` each TreeItem of a built and linked tree whose sub-items are shown (tree_item_open), and `checked` the
// selected ones, before apply_states(): `kept`, the open state kept by the engine for the path of a TreeItem.
// --------------------------------------------------------------------------
void open_tree_items(Widget& root, const std::unordered_map<std::string, bool>& kept);

// --------------------------------------------------------------------------
// State of a node that has state blocks: :disabled if it is not enabled, otherwise :pressed, then :hover.
// --------------------------------------------------------------------------
ast::State node_state(bool enabled, bool pressed, bool hovered);

// --------------------------------------------------------------------------
// Writes a property over `properties`. A shorthand stands for the properties it covers, written in its place:
// `font` is split by set_font, `flex` and `grow` into `flex-grow`, `flex-shrink` and `flex-basis`; `margin`,
// `padding` and `border` erase their sides, and the rendering reads the shorthand before them.
// --------------------------------------------------------------------------
void set_property(Properties& properties, const std::string& name, const Value& value);

// --------------------------------------------------------------------------
// Writes the shorthands `background` and `background-position`, layer by layer, in the properties that they cover; the
// parts not written are set to their initial value. `value` must be correct (background_error).
// --------------------------------------------------------------------------
void set_background(Properties& properties, const Value& value);
void set_background_position(Properties& properties, const Value& value);

// --------------------------------------------------------------------------
// Writes the shorthand `font: [family] [weight] [style] [size]`: each part is known by its value (a number is the
// size, a weight or a style keyword, otherwise the family), the order is checked on loading for the written
// values. As in CSS, a weight or a style not written is set back to `regular` or `normal`; a family or a size not
// written is not written. `null` sets the four to null.
// --------------------------------------------------------------------------
void set_font(Properties& properties, const Value& value);

// --------------------------------------------------------------------------
// Shared with the arguments computed when an event occurs (WidgetHandler::computed): to be created by
// std::make_shared.
// --------------------------------------------------------------------------
class Builder : public std::enable_shared_from_this<Builder>
{
  public:
    // ----------------------------------------------------------------------
    // Variable scope: block, loop or component; the parent is optional (a component does not see the
    // scope of its instance).
    // ----------------------------------------------------------------------
    struct Scope
    {
        std::unordered_map<std::string, Value> variables;
        std::optional<std::reference_wrapper<const Scope>> parent;
    };

    Builder(const Program& program, const nlohmann::json& data, RuntimeLog& log) : program_(program), data_(data), log_(log) {}

    // ----------------------------------------------------------------------
    // Tree of a root node, its values checked.
    // ----------------------------------------------------------------------
    Widget build_root(const ast::Node& root);

    // ----------------------------------------------------------------------
    // Node of type Tooltip with the properties of its type style, values checked.
    // ----------------------------------------------------------------------
    Widget build_tooltip_style();

    // ----------------------------------------------------------------------
    // Value of an expression in `scope`; the problems (missing name, incompatible units…)
    // are warnings of the log.
    // ----------------------------------------------------------------------
    Value eval(const ast::Expr& expression, const Scope& scope);

  private:
    // ----------------------------------------------------------------------
    // Types and units of the properties that loading could not check: a rejected property is removed, with a
    // warning, and stands for the default of its type.
    // ----------------------------------------------------------------------
    void check_values(Widget& widget);
    void check_properties(Widget& widget);   // those of the widget itself
    void check_slider(Widget& widget);       // `step`, then `max - min` multiple of it; a wrong one is ignored
    void check_combo(Widget& widget);        // `items`: an array of texts, then `value` in it

    // ----------------------------------------------------------------------
    // Tags of the texts that the node may show, with `markup` (Widget::markups), values checked. `pos`: that of the
    // node, for the warnings.
    // ----------------------------------------------------------------------
    void read_markups(Widget& widget);
    MarkupText read_markup(std::string source, const ast::Pos& pos);
    Widget build_tag(const MarkupTag& tag, const ast::Pos& pos);

    // ----------------------------------------------------------------------
    std::optional<std::string> value_error(const std::string& type, const std::string& name, const Value& value) const;

    // ----------------------------------------------------------------------
    // Reading of a variable: inner scopes, layout (evaluated on demand), global.
    // ----------------------------------------------------------------------
    Value lookup(const std::string& name, const Scope& scope, const ast::Pos& pos);

    // ----------------------------------------------------------------------
    // File-level variable: in its right-hand side, its own name refers to the global scope.
    // ----------------------------------------------------------------------
    Value layout_variable(const std::string& name);

    // ----------------------------------------------------------------------
    Value eval_list(const std::vector<ast::Expr>& values, const Scope& scope);

    // ----------------------------------------------------------------------
    // Value of a property: that of its list, or its layers when it has separators.
    // ----------------------------------------------------------------------
    Value eval_property(const ast::Property& property, const Scope& scope);

    // ----------------------------------------------------------------------
    Value field(const ast::Field& field, const ast::Pos& pos, const Scope& scope);

    // ----------------------------------------------------------------------
    Value index(const ast::Index& index, const ast::Pos& pos, const Scope& scope);

    // ----------------------------------------------------------------------
    Value negate(const ast::Negate& negate, const Scope& scope);

    // ----------------------------------------------------------------------
    Value rgb(const ast::Rgb& color, const ast::Pos& pos, const Scope& scope);

    // ----------------------------------------------------------------------
    // lighten, darken, mix: null, with a warning, if an argument is not a color or the amount not a percentage.
    // ----------------------------------------------------------------------
    Value color_function(const ast::ColorFunction& function, const ast::Pos& pos, const Scope& scope);

    // ----------------------------------------------------------------------
    // Color of a value: a color, a string or a symbol `#rrggbb`, `rgb(…)`, or the name of a color of the engine. A
    // value of `rgb(…)` out of range is clamped, with a warning at `pos`.
    // ----------------------------------------------------------------------
    [[nodiscard]] std::optional<Color> to_color(const Value& value, const ast::Pos& pos) const;

    // ----------------------------------------------------------------------
    Value logical(const ast::Logical& logical, const Scope& scope);

    // ----------------------------------------------------------------------
    // Missing value expected on the left: no warning (`$x = $x ?? default;`).
    // ----------------------------------------------------------------------
    Value coalesce(const ast::Coalesce& coalesce, const Scope& scope);

    // ----------------------------------------------------------------------
    Value compare(const ast::Comparison& comparison, const ast::Pos& pos, const Scope& scope);

    // ----------------------------------------------------------------------
    // Computation: compatible units.
    // ----------------------------------------------------------------------
    Value calculate(const ast::Arithmetic& arithmetic, const ast::Pos& pos, const Scope& scope);

    // ----------------------------------------------------------------------
    // Handler found in a block, with its flattened scope: variables as they are where the handler is written;
    // the scope of an iteration only lives while it is traversed.
    // ----------------------------------------------------------------------
    struct PendingHandler
    {
        std::reference_wrapper<const ast::Handler> handler;
        Scope scope;
    };

    // ----------------------------------------------------------------------
    // Handlers set by an instance on the `event` parameters of its component, for the `trigger` of
    // the body.
    // ----------------------------------------------------------------------
    struct TriggerFrame
    {
        std::vector<PendingHandler> handlers;
    };

    // ----------------------------------------------------------------------
    static Scope flatten(const Scope& scope);

    // ----------------------------------------------------------------------
    static bool is_event_value(const ast::Expr& expression);

    // ----------------------------------------------------------------------
    static bool reads_event_value(const ast::Expr& expression);

    // ----------------------------------------------------------------------
    // Value of `$value` or of an argument: that of the event as is, known when drawing, or computed from that
    // of the event.
    // ----------------------------------------------------------------------
    struct FromEvent
    {
    };
    using Computed = std::function<Value(const Value& event)>;
    using Argument = std::variant<FromEvent, Value, Computed>;

    // ----------------------------------------------------------------------
    // Argument of a handler, with `$value` being `value`. `scope` is flattened (no parent): it is copied into
    // an argument computed when the event occurs.
    // ----------------------------------------------------------------------
    Argument resolve_argument(const ast::Expr& expression, const Scope& scope, const Argument& value);

    // ----------------------------------------------------------------------
    // Resolves a handler into action calls in `out`. `value`: value of `$value`, that of the event
    // or the argument of a `trigger`. `level`: number of visible frames of `triggers_`, the last one being
    // that of the instance of the enclosing component.
    // ----------------------------------------------------------------------
    void resolve_handler(const ast::Handler& handler, const Scope& scope, const Argument& value, std::size_t level,
                         const std::string& event, std::vector<WidgetHandler>& out);

    // ----------------------------------------------------------------------
    // Property written by a block, or by a style it uses (`from_style`).
    // ----------------------------------------------------------------------
    struct Assignment
    {
        std::string name;
        Value value;
        bool from_style = false;
        ast::State state = ast::State::None;   // of the state block that contains it
    };
    using Assignments = std::vector<Assignment>;

    // ----------------------------------------------------------------------
    // Property that a predefined tag stands for (is_predefined_tag).
    // ----------------------------------------------------------------------
    static Assignment predefined_tag_property(const std::string& tag);

    // ----------------------------------------------------------------------
    // Traversal of a block, from top to bottom: variables created in `scope`, properties and styles
    // added in order to `assignments`, children built, handlers set aside.
    // ----------------------------------------------------------------------
    struct Collect
    {
        Widget& widget;
        std::string type;   // type of the node, or of the root of the instantiated component
        Assignments assignments = {};
        std::unordered_map<std::string, int> ranks = {};
        std::vector<PendingHandler> handlers = {};
    };

    // ----------------------------------------------------------------------
    void collect(const std::vector<ast::Member>& members, Scope& scope, Collect& collected, const std::string& suffix);

    // ----------------------------------------------------------------------
    // Properties and styles of a state block: after the others when the state is true.
    // ----------------------------------------------------------------------
    void state_block(const ast::StateBlock& block, const Scope& scope, Collect& collected);

    // ----------------------------------------------------------------------
    // An `if` has no scope: its variables are created in the one where it is written.
    // ----------------------------------------------------------------------
    void collect_if(const ast::If& condition, Scope& scope, Collect& collected, const std::string& suffix);

    // ----------------------------------------------------------------------
    void collect_for(const ast::For& loop, const Scope& scope, Collect& collected, const std::string& suffix);

    // ----------------------------------------------------------------------
    // Type of the root of a component, through the components it instantiates (recursion rejected on
    // loading).
    // ----------------------------------------------------------------------
    std::string root_type(const ast::Component& component) const;

    // ----------------------------------------------------------------------
    // Style applied by a node: place of its `use`, and whether a name comes from a variable and so was not
    // checked on loading.
    // ----------------------------------------------------------------------
    struct UseOrigin
    {
        ast::Pos pos;
        bool unchecked = false;
    };

    // ----------------------------------------------------------------------
    // Properties of the styles of `use`, in order, for a node of type `type`. `origin`: that of the
    // node, when `use` is in a style. `state`: that of the state block that contains `use`.
    // ----------------------------------------------------------------------
    void use_styles(const ast::Use& use, const Scope& scope, const std::string& type, const std::optional<UseOrigin>& origin,
                    Assignments& out, const ast::State state);

    // ----------------------------------------------------------------------
    // Value of a `use`: style name, list of names, or `null`.
    // ----------------------------------------------------------------------
    void use_value(const Value& value, const ast::Pos& pos, const std::string& type, const UseOrigin& origin, Assignments& out,
                   const ast::State state);

    // ----------------------------------------------------------------------
    void style_body(const ast::Style& style, const std::string& type, const UseOrigin& origin, Assignments& out,
                    const ast::State state = ast::State::None);

    // ----------------------------------------------------------------------
    void style_property(const ast::Property& property, const std::string& type, const UseOrigin& origin, Assignments& out,
                        const ast::State state);

    // ----------------------------------------------------------------------
    // State block of a style; ignored, with a warning, where it is not allowed (reported on loading for a written
    // name).
    // ----------------------------------------------------------------------
    void style_state_block(const ast::StateBlock& block, const std::string& type, const UseOrigin& origin, Assignments& out,
                           const ast::State outer);

    // ----------------------------------------------------------------------
    // Merge, each one written over the previous ones: type style, then block of the node in
    // writing order, its `use` expanded in their place.
    // ----------------------------------------------------------------------
    void merge(Widget& widget, const Assignments& block);

    // ----------------------------------------------------------------------
    static void assign(Widget& widget, const Assignments& assignments);

    // ----------------------------------------------------------------------
    Widget build_node(const ast::Node& node, const Scope& scope, const std::string& parent_path, const std::string& segment);

    // ----------------------------------------------------------------------
    // Component instance: parameters evaluated in the scope of the instance, body in the scope of
    // the component; the other properties apply to the root.
    // ----------------------------------------------------------------------
    Widget build_instance(const ast::Node& node, const ast::Component& component, const Scope& scope, const std::string& parent_path,
                          const std::string& segment);

    const Program& program_;
    const nlohmann::json& data_;
    RuntimeLog& log_;
    std::unordered_map<std::string, Value> cache_;
    std::unordered_set<std::string> evaluating_;
    std::deque<TriggerFrame> triggers_;   // component instances being built
    std::vector<std::string> using_;      // styles being applied, from the outermost to the innermost
    int quiet_ = 0;                       // on the left of a `??`: no warning for a missing value
    std::size_t floating_ = 0;            // floating nodes built, for their order
};

}   // namespace sle
