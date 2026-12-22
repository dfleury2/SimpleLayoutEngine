#pragma once

#include <sle/geometry.hpp>
#include <sle/image.hpp>

#include <nlohmann/json.hpp>

#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

// Evaluated value of an expression.
namespace sle {

// --------------------------------------------------------------------------
// Visitor for std::visit: one lambda per alternative.
// --------------------------------------------------------------------------
template <class... F>
struct Overloaded : F...
{
    using F::operator()...;
};

// --------------------------------------------------------------------------
// Numbers, one type per unit: `double` without unit, `px` logical pixel (scale and zoom applied),
// `dpx` output pixel, `%` of the inner size of the parent, `em` factor of the inherited font size.
// --------------------------------------------------------------------------
struct Px
{
    double value = 0;
    bool operator==(const Px&) const = default;
};

// --------------------------------------------------------------------------
struct Dpx
{
    double value = 0;
    bool operator==(const Dpx&) const = default;
};

// --------------------------------------------------------------------------
struct Percent
{
    double value = 0;
    bool operator==(const Percent&) const = default;
};

// --------------------------------------------------------------------------
struct Em
{
    double value = 0;
    bool operator==(const Em&) const = default;
};

// --------------------------------------------------------------------------
// Any number, with its unit.
// --------------------------------------------------------------------------
using Quantity = std::variant<double, Px, Dpx, Percent, Em>;

// --------------------------------------------------------------------------
// Value of a number, without its unit.
// --------------------------------------------------------------------------
double magnitude(const Quantity& quantity);

// --------------------------------------------------------------------------
// Name of the unit for diagnostics: "px", "dpx", "%", "em" or "no unit".
// --------------------------------------------------------------------------
std::string unit_name(const Quantity& quantity);

// --------------------------------------------------------------------------
// Name of the type for diagnostics: "number", "px", "dpx", "percent" or "em".
// --------------------------------------------------------------------------
std::string quantity_type_name(const Quantity& quantity);

// --------------------------------------------------------------------------
inline bool same_unit(const Quantity& left, const Quantity& right)
{
    return left.index() == right.index();
}

// --------------------------------------------------------------------------
// Operators: one type per operator, with its text, gathered in a std::variant.
// --------------------------------------------------------------------------
struct Add
{
    static inline std::string text = "+";
};

// --------------------------------------------------------------------------
struct Subtract
{
    static inline std::string text = "-";
};

// --------------------------------------------------------------------------
struct Multiply
{
    static inline std::string text = "*";
};

// --------------------------------------------------------------------------
struct Divide
{
    static inline std::string text = "/";
};

// --------------------------------------------------------------------------
using ArithmeticOp = std::variant<Add, Subtract, Multiply, Divide>;

// --------------------------------------------------------------------------
// Text of an operator, for diagnostics.
// --------------------------------------------------------------------------
template <class... Ops>
const std::string& op_text(const std::variant<Ops...>& op)
{
    return std::visit([]<class T>(const T&) -> const std::string& { return T::text; }, op);
}

// --------------------------------------------------------------------------
// Arithmetic operation `+ - * /`: result with its unit, or nothing if the units are incompatible. A
// division by zero gives 0.
//   a + b, a - b: same unit;  n * a, a * n: unit of a;  a / n: unit of a;  a / a: no unit.
// --------------------------------------------------------------------------
std::optional<Quantity> arithmetic(const ArithmeticOp& op, const Quantity& left, const Quantity& right);

// --------------------------------------------------------------------------
// Symbol: name without quotes (`center`, `amber`), distinct from a string.
// --------------------------------------------------------------------------
struct Symbol
{
    std::string name;
    bool operator==(const Symbol&) const = default;
};

// --------------------------------------------------------------------------
// Array or object of the global scope, not owned: valid during the draw that read it (the data document
// passed to Engine::draw).
// --------------------------------------------------------------------------
struct DataRef
{
    const nlohmann::json* node = nullptr;
    bool operator==(const DataRef& other) const { return *node == *other.node; }
};

// --------------------------------------------------------------------------
// Value: null, boolean, number (one unit per type), string, symbol, color, image file, list, layers or host data.
// Built by the named factories, read by the accessors.
// --------------------------------------------------------------------------
class Value
{
  public:
    using Values = std::vector<Value>;

    // Layer of a property written with `,` or `/` (`background: image("a.png") center / 48px, $blue;`): its values
    // before the `/`, then those after it.
    struct Layer
    {
        Values values;
        Values after_slash;
        bool operator==(const Layer& other) const { return values == other.values && after_slash == other.after_slash; }
    };
    using LayerList = std::vector<Layer>;

    Value() = default;

    static Value Null() { return {}; }
    static Value Bool(const bool boolean = false) { return Value(Storage(std::in_place_type<bool>, boolean)); }
    static Value Number(const double number = 0.0) { return Value(Storage(std::in_place_type<double>, number)); }
    static Value Px(const double number = 0.0) { return Value(Storage(sle::Px{number})); }
    static Value Dpx(const double number = 0.0) { return Value(Storage(sle::Dpx{number})); }
    static Value Percent(const double number = 0.0) { return Value(Storage(sle::Percent{number})); }
    static Value Em(const double number = 0.0) { return Value(Storage(sle::Em{number})); }
    static Value Quantity(const Quantity& quantity = {});
    static Value String(std::string text = "") { return Value(Storage(std::move(text))); }
    static Value Symbol(std::string name = "") { return Value(Storage(sle::Symbol{std::move(name)})); }
    static Value Color(const sle::Color color = {}) { return Value(Storage(color)); }
    static Value Image(ImagePtr image = {}) { return Value(Storage(std::move(image))); }
    static Value List(const Values& values = {});   // a single item: the item itself
    static Value Layers(LayerList layers = {}) { return Value(Storage(std::move(layers))); }

    // Scalars converted; array or object referenced without copy (DataRef), hence the rejection of a
    // temporary.
    static Value from_json(const nlohmann::json& json);
    static Value from_json(nlohmann::json&&) = delete;

    // Kind
    [[nodiscard]] bool is_null() const { return std::holds_alternative<std::monostate>(storage_); }
    template <class T>
    [[nodiscard]] bool is() const
    {
        return std::holds_alternative<T>(storage_);
    }
    template <class T>
    const T* get() const
    {
        return std::get_if<T>(&storage_);
    }
    [[nodiscard]] bool is_quantity() const { return quantity().has_value(); }

    // Reading
    [[nodiscard]] std::optional<sle::Quantity> quantity() const;
    [[nodiscard]] double number() const;                // value of a number whatever its unit, otherwise 0
    [[nodiscard]] const std::string& text() const;      // string or symbol, otherwise empty
    [[nodiscard]] const nlohmann::json* data() const;   // array or object of the host, otherwise null

    [[nodiscard]] bool truthy() const;
    bool operator==(const Value& other) const { return storage_ == other.storage_; }

    // Displayed text (interpolation, `text` property): numbers without unnecessary zeros.
    [[nodiscard]] std::string to_text() const;
    [[nodiscard]] std::string describe() const;   // for diagnostics

    // JSON model value (host): units removed, color as "#RRGGBB" or "#RRGGBBAA", list as an array, image as null.
    [[nodiscard]] nlohmann::json to_json() const;

    // List seen flat: a list gives its items, a null value none, any other value gives itself. The view does
    // not outlive the value.
    [[nodiscard]] std::span<const Value> items() const;

  private:
    using Storage = std::variant<std::monostate, bool, double, sle::Px, sle::Dpx, sle::Percent, sle::Em, std::string, sle::Symbol,
                                 sle::Color, ImagePtr, Values, LayerList, DataRef>;

    explicit Value(Storage storage) : storage_(std::move(storage)) {}

    Storage storage_;
};

// --------------------------------------------------------------------------
// Number without unnecessary zeros: an integer without decimals, otherwise six decimals at most.
std::string format_number(double number);

// --------------------------------------------------------------------------
// Fixed number of decimals (value of a Slider), clamped from 0 to kMaxDecimals.
// --------------------------------------------------------------------------
inline constexpr int kMaxDecimals = 6;
double round_to(double number, int decimals);            // rounded to `decimals` decimals
std::string format_fixed(double number, int decimals);   // exactly `decimals` decimals, never "-0"
int decimals_needed(double number);                      // fewest decimals that write it, kMaxDecimals + 1 if none

}   // namespace sle
