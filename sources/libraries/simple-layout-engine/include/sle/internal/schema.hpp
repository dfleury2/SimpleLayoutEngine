#pragma once

#include <sle/internal/ast.hpp>
#include <sle/internal/value.hpp>

#include <sle/engine.hpp>
#include <sle/internal/assets.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Schema of the types: accepted properties, their kinds and units, events. The functions that take a TypeRegistry
// (widget_type.hpp) know the types added by the host; by default, the builtin types only.
namespace sle {

class TypeRegistry;
const TypeRegistry& builtin_registry();

// --------------------------------------------------------------------------
// Floating types, out of the layout of their parent: Overlay and Dialog.
// --------------------------------------------------------------------------
bool is_floating(const std::string& type, const TypeRegistry& types = builtin_registry());

// --------------------------------------------------------------------------
// Types without state blocks: Overlay, Dialog, Tooltip, written only as a type style, and the tags of a text.
// --------------------------------------------------------------------------
bool has_no_states(const std::string& type, const TypeRegistry& types = builtin_registry());

// --------------------------------------------------------------------------
// False if a state block `state` is not allowed in `type`, which may have states: :checked only in a Tab, a TreeItem,
// a Toggle or a MenuItem; :focus only in a TextEdit.
// --------------------------------------------------------------------------
bool allows_state(const std::string& type, ast::State state);

// --------------------------------------------------------------------------
// Name of a state, as written after the colon: "hover", "checked"…
// --------------------------------------------------------------------------
std::string state_name(ast::State state);

// --------------------------------------------------------------------------
// Types allowed for a state that not all of them have, for a diagnostic: "a Tab, a TreeItem, a Toggle or a MenuItem"
// for :checked, "a TextEdit" for :focus; empty for the others.
// --------------------------------------------------------------------------
std::string state_types(ast::State state);

// --------------------------------------------------------------------------
// Description of a property accepted by a type.
// --------------------------------------------------------------------------
enum class PropKind {
    Length,   // length in px or dpx, or `auto`
    Size,     // length in px, dpx or %, or `auto`
    Number,   // number without unit
    Color,
    Font,       // [family] [weight] [style] [size]
    FontName,   // family
    FontSize,   // length in px, dpx or em, without `auto`
    Icon,
    Image,        // image file, name of an image of the host, or null
    Background,   // layers of a property of the background images (background.hpp), known by its name
    Enum,         // symbol among `keywords`
    Bool,
    Text,      // string (or any value, displayed)
    Spacing,   // 1, 2 or 4 lengths
    Border,    // thickness color
    Flex,      // grow shrink basis
    Any,
};

// --------------------------------------------------------------------------
struct PropSpec
{
    PropKind kind = PropKind::Any;
    std::vector<std::string> keywords;
};

// --------------------------------------------------------------------------
bool is_builtin_type(const std::string& type);

// --------------------------------------------------------------------------
// Names of the builtin properties, those of all the types, sorted, without duplicates.
// --------------------------------------------------------------------------
std::vector<std::string> builtin_properties();

// --------------------------------------------------------------------------
// Keywords of the properties of kind PropKind::Enum, those of all the types, sorted, without duplicates.
// --------------------------------------------------------------------------
std::vector<std::string> builtin_keywords();

// --------------------------------------------------------------------------
// Property of a type of `types`; a type that is not there (a component) has the common properties, those of a
// Spacer.
// --------------------------------------------------------------------------
std::optional<PropSpec> property_spec(const std::string& type, const std::string& property, const TypeRegistry& types = builtin_registry());

// --------------------------------------------------------------------------
bool type_has_event(const std::string& type, const std::string& event, const TypeRegistry& types = builtin_registry());

// --------------------------------------------------------------------------
// Number expected in a slot of a property: none, without unit, length (px, dpx), size (px, dpx, %)
// or font size (px, dpx, em).
// --------------------------------------------------------------------------
enum class Slot { None, Number, Length, Size, FontSize };

// --------------------------------------------------------------------------
// Slot `index` of a property of kind `kind` written with `count` values.
// --------------------------------------------------------------------------
Slot property_slot(PropKind kind, std::size_t index, std::size_t count);

// --------------------------------------------------------------------------
// Rejection of the number `quantity` (only its unit matters) in a slot, or nothing if it is accepted. `zero`: a 0
// without unit, accepted as a length.
// --------------------------------------------------------------------------
std::optional<std::string> slot_error(Slot slot, const Quantity& quantity, bool zero);

// --------------------------------------------------------------------------
// Rejection of the number of values of a property of kind `kind`, or nothing if it is accepted.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::string> count_error(PropKind kind, std::size_t count);

// --------------------------------------------------------------------------
// Rejection of the type of `value`, one of the values of the property `name`, or nothing if it is accepted: a string in
// a number, a keyword that is not in the enumeration, an object in a text… `null` is always accepted. The units are
// checked by slot_error, the colors, the images and the backgrounds apart.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::string> type_error(const std::string& name, const PropSpec& spec, Slot slot, const Value& value);

// --------------------------------------------------------------------------
// Parts of the shorthand `font`, in their order.
// --------------------------------------------------------------------------
enum class FontPart { Family, Weight, Style, Size };

// --------------------------------------------------------------------------
// Part of a symbol written in `font`: a weight or a style keyword, otherwise a family.
// --------------------------------------------------------------------------
FontPart font_part(const std::string& symbol);

// --------------------------------------------------------------------------
// Part of a value written in `font`, when all its possible values (those of a `? :`) are written and of the same
// part; nothing for a value that depends on a variable or mixes the parts.
// --------------------------------------------------------------------------
std::optional<FontPart> written_font_part(const ast::Expr& value);

// --------------------------------------------------------------------------
// Value of an expression known on loading: literal, symbol, image file, negative number, color (its value does not
// matter); nothing for another one.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<Value> written_value(const ast::Expr& expression);

// --------------------------------------------------------------------------
// True for a value accepted by `image`: image file, name of an image of the host, null.
// --------------------------------------------------------------------------
[[nodiscard]] inline bool is_image_value(const Value& value)
{
    return value.is_null() || value.is<ImagePtr>() || value.is<Symbol>() || value.is<std::string>();
}
inline constexpr const char* kImageExpected = "image(\"file.png\"), the name of an image or null expected";

// --------------------------------------------------------------------------
// Message for a name under which the host has loaded no image; suggests the notation of a file for "logo.png".
// --------------------------------------------------------------------------
[[nodiscard]] std::string unknown_image(const std::string& name);

// --------------------------------------------------------------------------
// Layers of a property, separated by its commas: one property each, with its `/`.
// --------------------------------------------------------------------------
[[nodiscard]] std::vector<ast::Property> split_layers(const ast::Property& property);

// --------------------------------------------------------------------------
// Rejection of a layer of a background property, from its values known on loading, or nothing. `last`: last layer of
// the property.
// --------------------------------------------------------------------------
[[nodiscard]] std::optional<std::string> written_layer_error(const ast::Property& layer, bool last);

// --------------------------------------------------------------------------
// Literal values of a property against its kind: names of colors of the engine, of font families and of icons, symbols of an
// enumeration, images, number of values, separators `,` and `/`. Variables and computations are only checked when drawing. Errors are added
// to `diagnostics`; returns true if there are none.
// --------------------------------------------------------------------------
bool check_literal(const ast::Property& property, const PropSpec& spec, const Assets& assets, std::vector<Diagnostic>& diagnostics);

// --------------------------------------------------------------------------
// Bounds and step of a Slider when they are not written.
// --------------------------------------------------------------------------
constexpr double kSliderDefaultMin = 0;
constexpr double kSliderDefaultMax = 100;
constexpr double kSliderDefaultStep = 1;

// --------------------------------------------------------------------------
// Rules of a Slider: `step` is a number > 0 written with at most kMaxDecimals decimals; `max - min` is a multiple
// of `step`. Message of the rejection, or nothing.
// --------------------------------------------------------------------------
std::optional<std::string> step_error(double step);
std::optional<std::string> slider_range_error(double min, double max, double step);

// --------------------------------------------------------------------------
// Value of a Slider: decimals shown (those of `step` and of `min`), and value at `fraction` (0 to 1) of the
// range: `min + k × step`, written with these decimals, kept between the bounds.
// --------------------------------------------------------------------------
int slider_decimals(double min, double step);
double slider_value(double min, double max, double step, double fraction);

}   // namespace sle
