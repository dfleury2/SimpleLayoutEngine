#pragma once

#include <sle/internal/schema.hpp>
#include <sle/internal/value.hpp>
#include <sle/internal/widget.hpp>

#include <sle/font_metrics.hpp>
#include <sle/painter.hpp>
#include <sle/theme.hpp>

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Types of widget: properties accepted by each type with their fallbacks, events, and the virtual root.
namespace sle {

class Interaction;
struct Input;

// --------------------------------------------------------------------------
// Fallback of a property: the value it takes on a node when nothing writes it.
//   - Own: a value given by the type (`28px` for the `height` of a `Button`);
//   - Inherited: the value of the parent node, the virtual root for the root;
//   - Default: the value of the virtual root;
//   - Shorthand: none, the property is written into those it covers (`font`, `flex`, `grow`, `background`);
//   - Side: the value of its shorthand (`margin-top` takes that of `margin`).
// --------------------------------------------------------------------------
struct Fallback
{
    enum class Kind { Own, Inherited, Default, Shorthand, Side };

    Kind kind = Kind::Default;
    Value value;   // Kind::Own only

    static Fallback Own(Value value) { return {Kind::Own, std::move(value)}; }
    static Fallback Inherited() { return {Kind::Inherited, {}}; }
    static Fallback Default() { return {Kind::Default, {}}; }
    static Fallback Shorthand() { return {Kind::Shorthand, {}}; }
    static Fallback Side() { return {Kind::Side, {}}; }
};

// --------------------------------------------------------------------------
// Property accepted by a type: kind, keywords of an enumeration, fallback.
// --------------------------------------------------------------------------
struct PropertyDef
{
    std::string name;
    PropKind kind = PropKind::Any;
    std::vector<std::string> keywords;
    Fallback fallback;
};

// --------------------------------------------------------------------------
// What a type needs to measure a node: the measures of the fonts and the options of the output. Implemented by
// the Renderer.
// --------------------------------------------------------------------------
class MeasureContext
{
  public:
    virtual ~MeasureContext() = default;

    // Measures of the registered fonts.
    [[nodiscard]] virtual const FontMetrics& metrics() const = 0;

    // Options of the output: scale, thickness of the frames of the controls, space taken by the borders.
    [[nodiscard]] virtual const DrawOptions& options() const = 0;

    // Image given by the value of a property of `widget`: that of a file, or loaded by the host under a name; null for a
    // null value, and with a warning for an unknown name.
    [[nodiscard]] virtual ImagePtr image(const Widget& widget, const Value& value) const = 0;
};

// --------------------------------------------------------------------------
// What a type needs to draw a node: the painter, and the colors resolved with those of the engine. Implemented by the
// Renderer.
// --------------------------------------------------------------------------
class DrawContext : public MeasureContext
{
  public:
    virtual Painter& painter() = 0;

    // Value of a color property of `widget`: color, name of a color of the engine, `#rrggbb` or `rgb(…)`; transparent and a
    // warning for an invalid one.
    [[nodiscard]] virtual Color color(const Widget& widget, const Value& value) const = 0;

    // Color of the engine, given to its constructor.
    [[nodiscard]] virtual Color named(EngineColor color) const = 0;

    // Text `text` in `rect` with `font` (that of the Box of the widget, in general), centered vertically; cut with "..."
    // if `ellipsis`, clipped otherwise.
    virtual void text(const Font& font, const std::string& text, const Rect& rect, Color color, Box::TextAlign align, bool ellipsis) = 0;

    // Icon `name` in the square `rect`, nothing if it is not registered.
    virtual void icon(const std::string& name, const Rect& rect, Color color, float stroke) = 0;
    [[nodiscard]] virtual bool has_icon(const std::string& name) const = 0;

    // Background of `widget` in `color`, with its rounding; its background images, over it; border of its Box, all its sides in `color` if
    // given.
    virtual void background(const Widget& widget, Color color) = 0;
    virtual void background_images(const Widget& widget) = 0;
    virtual void border(const Widget& widget) = 0;
    virtual void border(const Widget& widget, Color color) = 0;

    // True if `widget` is under the pointer, or dragged.
    [[nodiscard]] virtual bool hovered(const Widget& widget) const = 0;

    // Warning at the position of `widget`, shown once.
    virtual void warn(const Widget& widget, const std::string& message) const = 0;

    // Interactive output: state of the pointer, of the edited text, of the open Combo. `interaction()` only if
    // `interactive()` (std::logic_error otherwise).
    [[nodiscard]] virtual bool interactive() const = 0;
    [[nodiscard]] virtual const Interaction& interaction() const = 0;

    // Bars of a scrolled area of `widget`, on an interactive output only.
    virtual void scroll_bars(const Widget& widget, const ScrollLayout& layout) = 0;
};

// --------------------------------------------------------------------------
// What a type needs to react to the pointer: the input of the frame, the events it emits, and the engine
// services it uses. Implemented by the Interaction.
// --------------------------------------------------------------------------
class PointerContext
{
  public:
    virtual ~PointerContext() = default;

    // Input of the frame: pointer, buttons, modifiers.
    [[nodiscard]] virtual const Input& input() const = 0;

    // Calls of the handlers of `event` of `widget`, `$value` replaced by `value`.
    virtual void emit(const Widget& widget, const std::string& event, const nlohmann::json& value) = 0;

    // Takes the pointer from the press: drag() at each frame while the left button is held down, the press frame
    // included, then release(). If `hovered`, `widget` stays hovered while dragged, wherever the pointer is.
    virtual void capture(const Widget& widget, bool hovered) = 0;

    // State of the captured node, null at the capture, dropped at the release.
    [[nodiscard]] virtual nlohmann::json& state() = 0;

    // Visible node of path `path`, or null.
    [[nodiscard]] virtual const Widget* find(const std::string& path) const = 0;

    // Opens the list of a Combo.
    virtual void open_list(const Widget& combo) = 0;

    // Gives the keyboard focus to a TextEdit, the caret under the pointer.
    virtual void focus(const Widget& edit) = 0;

    // Chooses `tab`, a Tab: `change` of its Tabs if it is not the one shown, kept by the engine without `value`.
    virtual void choose_tab(const Widget& tab) = 0;

    // Opens or closes `item`, a TreeItem: `change` with its new state, kept by the engine without `open`.
    virtual void toggle_item(const Widget& item) = 0;

    // Size of `target` on `axis` chosen by the user, in output pixels, until its written size changes.
    virtual void resize(const Widget& target, Axis axis, float size) = 0;
};

// --------------------------------------------------------------------------
// Rectangle of `widget` without its padding.
// --------------------------------------------------------------------------
Rect content_rect(const Widget& widget);

// --------------------------------------------------------------------------
// Side `side` (Box::Top, Right, Bottom, Left) of a value of `margin` or `padding` written with 1, 2, 3 or 4 values,
// as in CSS; the whole value for another number of values.
// --------------------------------------------------------------------------
const Value& spacing_side(const Value& shorthand, std::size_t side);

// --------------------------------------------------------------------------
// Type of widget: its name, the properties it accepts with their fallbacks, its events. A builtin type and a
// type of the host are described the same way.
// --------------------------------------------------------------------------
class WidgetType
{
  public:
    WidgetType(std::string name, std::vector<PropertyDef> properties, std::vector<std::string> events, bool floating = false);
    WidgetType(const WidgetType&) = default;
    WidgetType(WidgetType&&) = default;
    WidgetType& operator=(const WidgetType&) = default;
    WidgetType& operator=(WidgetType&&) = default;
    virtual ~WidgetType() = default;

    [[nodiscard]] const std::string& name() const { return name_; }
    [[nodiscard]] const std::vector<PropertyDef>& properties() const { return properties_; }
    [[nodiscard]] const std::vector<std::string>& events() const { return events_; }

    // Overlay, Dialog and ContextMenu: out of the layout of their parent.
    [[nodiscard]] bool floating() const { return floating_; }

    [[nodiscard]] bool accepts(const std::string& property) const;
    [[nodiscard]] bool has_event(const std::string& event) const;

    // Property accepted by the type; `accepts(name)` must be true (std::out_of_range otherwise).
    [[nodiscard]] const PropertyDef& property(const std::string& name) const;

    // Size of the content of `widget`, without its children, inside its padding, in output pixels; nothing by
    // default. A container measures its children itself and takes at least this size.
    [[nodiscard]] virtual Vec2 measure(const Widget&, const MeasureContext&) const { return {}; }

    // Draws the content of `widget`, inside its rectangle, after its background and its border, before its children.
    // Nothing by default.
    virtual void draw(const Widget&, DrawContext&) const {}

    // True if the type receives the clicks without a handler (Button, controls); it then also hides what is
    // behind it from the pointer.
    [[nodiscard]] virtual bool takes_clicks() const { return false; }

    // Left press received by `widget`, then, if it captured the pointer, its drag and its release (`over`: the
    // pointer is still over it). The click is emitted by the Interaction after release(). Nothing by default.
    virtual void press(const Widget&, PointerContext&) const {}
    virtual void drag(const Widget&, PointerContext&) const {}
    virtual void release(const Widget&, bool /*over*/, PointerContext&) const {}

    // True if draw() also draws the background and the border of the node; otherwise the Renderer draws them before.
    [[nodiscard]] virtual bool draws_decor() const { return false; }

    // Own fallbacks that name a color of the engine (`control`, `1dpx border`) given its value in `colors`; called by
    // TypeRegistry::add.
    void resolve_engine_colors(const ThemeOptions& colors);

  private:
    std::string name_;
    std::vector<PropertyDef> properties_;
    std::vector<std::string> events_;
    bool floating_ = false;
};

// --------------------------------------------------------------------------
// The 26 builtin types, in the order of the language (Tooltip: only as a type style): those of builtin_registry().
// --------------------------------------------------------------------------
const std::vector<std::reference_wrapper<const WidgetType>>& builtin_types();

// --------------------------------------------------------------------------
// Builtin type `name`; `is_builtin_type(name)` must be true (std::out_of_range otherwise).
// --------------------------------------------------------------------------
const WidgetType& builtin_type(const std::string& name);

// --------------------------------------------------------------------------
// Properties of every type laid out in a parent, those of a Spacer (size, margin, flex, visible, zoom, font,
// color...): the base of a type of the host.
// --------------------------------------------------------------------------
const std::vector<PropertyDef>& common_properties();

// --------------------------------------------------------------------------
// Type of the tags of a text (Widget::markups): the properties of a run and of its frame. Not a type of node: it is in no
// TypeRegistry, and only property_spec() knows its name.
// --------------------------------------------------------------------------
const WidgetType& markup_tag_type();

// --------------------------------------------------------------------------
// Border drawn inside a rectangle; width and color of each side, indexed by Box::Side, in output pixels.
// --------------------------------------------------------------------------
struct FrameBorder
{
    std::array<float, 4> widths = {};
    std::array<Color, 4> colors = {};
    float rounding = 0;
};

// --------------------------------------------------------------------------
// Draws a border: rounded when its four sides are the same, otherwise side by side, without rounding.
// --------------------------------------------------------------------------
void stroke_border(Painter& painter, const Rect& rect, const FrameBorder& border);

// --------------------------------------------------------------------------
// Types known to an Engine: the builtin types, then those added by the host (Engine::add_type). Both are added the
// same way, by add(); each registry has its own instances. The types live as long as the registry, at the same
// address. The own fallbacks that name a color of the engine get the value of the colors of the registry, those
// given to the Engine: no color is looked up by name when drawing.
// --------------------------------------------------------------------------
class TypeRegistry
{
  public:
    explicit TypeRegistry(const ThemeOptions& colors = {});   // the builtin types, added in the order of the language
    TypeRegistry(const TypeRegistry&) = delete;
    TypeRegistry& operator=(const TypeRegistry&) = delete;

    // Adds a type of the host. std::invalid_argument if `type` is null, if its name does not start with an
    // uppercase letter or is already known, if it is floating, or if one of its properties has a fallback that
    // cannot be resolved: a property unknown to the language needs an own fallback (Fallback::Own), and a
    // shorthand or a side must be one of the language.
    void add(std::unique_ptr<WidgetType> type);

    [[nodiscard]] bool contains(const std::string& name) const { return find(name) != nullptr; }

    // Type `name`; `contains(name)` must be true (std::out_of_range otherwise).
    [[nodiscard]] const WidgetType& at(const std::string& name) const;

    // Type `name`, or null.
    [[nodiscard]] const WidgetType* find(const std::string& name) const;

    // Builtin types in the order of the language, then the added types in their order.
    [[nodiscard]] const std::vector<std::reference_wrapper<const WidgetType>>& types() const { return types_; }

    // Colors of the engine given to the fallbacks.
    [[nodiscard]] const ThemeOptions& colors() const { return colors_; }

  private:
    // A builtin type is checked like a type of the host, except that it may be floating and that it defines the
    // shorthands and the sides.
    enum class Origin { Builtin, Host };
    void add(std::unique_ptr<WidgetType> type, Origin origin);

    ThemeOptions colors_;
    std::vector<std::unique_ptr<const WidgetType>> owned_;
    std::vector<std::reference_wrapper<const WidgetType>> types_;
};

// --------------------------------------------------------------------------
// Registry of the builtin types only, with the default colors of ThemeOptions, shared.
// --------------------------------------------------------------------------
const TypeRegistry& builtin_registry();

// --------------------------------------------------------------------------
// Virtual root: not drawn, it has a value for every property that a node keeps (neither shorthand nor side), the
// one taken by a fallback Default, and by a fallback Inherited of the root. `virtual_root()` is that of the current
// VirtualRootScope (the draw in progress, with the default font and the colors of its engine), otherwise
// `default_virtual_root()`, with the default colors of ThemeOptions.
// --------------------------------------------------------------------------
const Widget& default_virtual_root();
const Widget& virtual_root();

// --------------------------------------------------------------------------
// Makes `root`, a copy of default_virtual_root() with other values, the virtual root of the current thread for its
// lifetime; the previous one comes back after it.
// --------------------------------------------------------------------------
class VirtualRootScope
{
  public:
    explicit VirtualRootScope(const Widget& root);
    ~VirtualRootScope();
    VirtualRootScope(const VirtualRootScope&) = delete;
    VirtualRootScope& operator=(const VirtualRootScope&) = delete;

  private:
    const Widget* previous_;
};

// --------------------------------------------------------------------------
// Value of `property` on `widget`, a node linked to its parent and its type (link_parents): the value written on
// it, otherwise the fallback of its type:
//   - Own: the value of the type;
//   - Inherited: the value of the nearest ancestor that accepts the property, the virtual root if none;
//   - Default: the value of the virtual root;
//   - Side: the side of the value of its shorthand (`margin-left` of `margin: 0 8px` is `8px`); a side of
//     `border` takes the whole value of `border`.
// The reference lives as long as the tree. std::out_of_range if the type does not accept the property,
// std::invalid_argument for a shorthand (`font`, `flex`, `grow`, `background`), which a node does not keep.
// --------------------------------------------------------------------------
const Value& get(const Widget& widget, const std::string& property);

}   // namespace sle
