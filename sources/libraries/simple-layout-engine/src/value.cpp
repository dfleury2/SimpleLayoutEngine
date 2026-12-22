#include <sle/internal/value.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace sle {

namespace {

// Largest integer written without decimals by format_number.
constexpr double kMaxWholeNumber = 1e15;

// Relative tolerance of decimals_needed: a rounding closer than it writes the number.
constexpr double kDecimalsTolerance = 1e-9;

// --------------------------------------------------------------------------
template <class T>
constexpr bool kIsQuantity =
    std::is_same_v<T, double> || std::is_same_v<T, Px> || std::is_same_v<T, Dpx> || std::is_same_v<T, Percent> || std::is_same_v<T, Em>;

// --------------------------------------------------------------------------
// Value of a number of unit T, and number of unit T of value `value`.
// --------------------------------------------------------------------------
template <class T>
double value_of(const T& number)
{
    if constexpr (std::is_same_v<T, double>) {
        return number;
    }
    else {
        return number.value;
    }
}

// --------------------------------------------------------------------------
template <class T>
T make(const double value)
{
    if constexpr (std::is_same_v<T, double>) {
        return value;
    }
    else {
        return T{value};
    }
}

}   // namespace

// --------------------------------------------------------------------------
std::string format_number(const double number)
{
    // Integer: without decimals.
    if (number == std::floor(number) && std::abs(number) < kMaxWholeNumber) {
        return fmt::format("{}", static_cast<long long>(number));
    }

    // Otherwise six decimals, without the trailing zeros nor a final point.
    std::string text = fmt::format("{:.6f}", number);
    while (!text.empty() && text.back() == '0') {
        text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
        text.pop_back();
    }

    return text;
}

// --------------------------------------------------------------------------
double round_to(const double number, const int decimals)
{
    const double scale = std::pow(10.0, std::clamp(decimals, 0, kMaxDecimals));

    return std::round(number * scale) / scale;
}

// --------------------------------------------------------------------------
std::string format_fixed(const double number, int decimals)
{
    decimals = std::clamp(decimals, 0, kMaxDecimals);

    // -0 written as 0.
    double rounded = round_to(number, decimals);
    if (rounded == 0) {
        rounded = 0;
    }

    return fmt::format("{:.{}f}", rounded, decimals);
}

// --------------------------------------------------------------------------
int decimals_needed(const double number)
{
    const double tolerance = kDecimalsTolerance * std::max(1.0, std::abs(number));
    for (int decimals = 0; decimals <= kMaxDecimals; ++decimals) {
        if (std::abs(round_to(number, decimals) - number) <= tolerance) {
            return decimals;
        }
    }

    return kMaxDecimals + 1;
}

// ==========================================================================
// Numbers and units
// ==========================================================================

// --------------------------------------------------------------------------
double magnitude(const Quantity& quantity)
{
    return std::visit([](const auto& number) { return value_of(number); }, quantity);
}

// --------------------------------------------------------------------------
std::string unit_name(const Quantity& quantity)
{
    return std::visit(Overloaded{
                          [](double) { return std::string("unitless"); },
                          [](const Px&) { return std::string("px"); },
                          [](const Dpx&) { return std::string("dpx"); },
                          [](const Percent&) { return std::string("%"); },
                          [](const Em&) { return std::string("em"); },
                      },
                      quantity);
}

// --------------------------------------------------------------------------
std::string quantity_type_name(const Quantity& quantity)
{
    return std::visit(Overloaded{
                          [](double) { return std::string("number"); },
                          [](const Px&) { return std::string("px"); },
                          [](const Dpx&) { return std::string("dpx"); },
                          [](const Percent&) { return std::string("percent"); },
                          [](const Em&) { return std::string("em"); },
                      },
                      quantity);
}

// --------------------------------------------------------------------------
std::optional<Quantity> arithmetic(const ArithmeticOp& op, const Quantity& left, const Quantity& right)
{
    using Result = std::optional<Quantity>;

    return std::visit(Overloaded{
                          // a + b, a - b: same unit.
                          []<class L, class R>(Add, const L& a, const R& b) -> Result {
                              if constexpr (std::is_same_v<L, R>) {
                                  return make<L>(value_of(a) + value_of(b));
                              }
                              else {
                                  return std::nullopt;
                              }
                          },
                          []<class L, class R>(Subtract, const L& a, const R& b) -> Result {
                              if constexpr (std::is_same_v<L, R>) {
                                  return make<L>(value_of(a) - value_of(b));
                              }
                              else {
                                  return std::nullopt;
                              }
                          },

                          // n * a, a * n: unit of a.
                          []<class L, class R>(Multiply, const L& a, const R& b) -> Result {
                              const double product = value_of(a) * value_of(b);
                              if constexpr (std::is_same_v<L, double>) {
                                  return make<R>(product);
                              }
                              else if constexpr (std::is_same_v<R, double>) {
                                  return make<L>(product);
                              }
                              else {
                                  return std::nullopt;
                              }
                          },

                          // a / n: unit of a; a / a: ratio without unit; a division by zero gives 0.
                          []<class L, class R>(Divide, const L& a, const R& b) -> Result {
                              const double quotient = value_of(b) == 0 ? 0 : value_of(a) / value_of(b);
                              if constexpr (std::is_same_v<R, double>) {
                                  return make<L>(quotient);
                              }
                              else if constexpr (std::is_same_v<L, R>) {
                                  return quotient;
                              }
                              else {
                                  return std::nullopt;
                              }
                          },
                      },
                      op, left, right);
}

// ==========================================================================
// Value: factories
// ==========================================================================

// --------------------------------------------------------------------------
Value Value::Quantity(const sle::Quantity& quantity)
{
    return std::visit([]<class T>(const T& number) { return Value(Storage(std::in_place_type<T>, number)); }, quantity);
}

// --------------------------------------------------------------------------
Value Value::List(const Values& values)
{
    // A single item: the item itself.
    if (values.size() == 1) {
        return values.front();
    }

    return Value(Storage(values));
}

// --------------------------------------------------------------------------
Value Value::from_json(const nlohmann::json& json)
{
    // Scalars converted.
    if (json.is_null()) {
        return {};
    }
    if (json.is_boolean()) {
        return Bool(json.get<bool>());
    }
    if (json.is_number()) {
        return Number(json.get<double>());
    }
    if (json.is_string()) {
        return String(json.get<std::string>());
    }

    // Array or object: referenced, without copy.
    return Value(Storage(DataRef{&json}));
}

// ==========================================================================
// Value: reading
// ==========================================================================

// --------------------------------------------------------------------------
std::optional<Quantity> Value::quantity() const
{
    return std::visit(
        []<class T>(const T& value) -> std::optional<sle::Quantity> {
            if constexpr (kIsQuantity<T>) {
                return value;
            }
            else {
                return std::nullopt;
            }
        },
        storage_);
}

// --------------------------------------------------------------------------
double Value::number() const
{
    const auto as_quantity = quantity();
    if (!as_quantity) {
        return 0;
    }

    return magnitude(*as_quantity);
}

// --------------------------------------------------------------------------
const std::string& Value::text() const
{
    if (const auto* string = get<std::string>()) {
        return *string;
    }
    if (const auto* symbol = get<sle::Symbol>()) {
        return symbol->name;
    }

    static const std::string empty;

    return empty;
}

// --------------------------------------------------------------------------
const nlohmann::json* Value::data() const
{
    const auto* reference = get<DataRef>();
    if (!reference) {
        return nullptr;
    }

    return reference->node;
}

// --------------------------------------------------------------------------
bool Value::truthy() const
{
    // False: null, false, an empty string, a zero number; any other value is true.
    return std::visit(Overloaded{
                          [](std::monostate) { return false; },
                          [](const bool boolean) { return boolean; },
                          [](const std::string& string) { return !string.empty(); },
                          []<class T>(const T& value) {
                              if constexpr (kIsQuantity<T>) {
                                  return value_of(value) != 0;
                              }
                              else {
                                  return true;
                              }
                          },
                      },
                      storage_);
}

// --------------------------------------------------------------------------
std::string Value::to_text() const
{
    return std::visit(Overloaded{
                          [](std::monostate) { return std::string(); },
                          [](const bool boolean) { return std::string(boolean ? "true" : "false"); },
                          [](const std::string& string) { return string; },
                          [](const sle::Symbol& symbol) { return symbol.name; },
                          [](const sle::Color& color) { return color.to_string(); },
                          [](const ImagePtr& image) { return image ? image->name() : std::string(); },
                          [](const LayerList&) { return std::string("list"); },
                          [](const DataRef& reference) { return reference.node->dump(); },

                          // List: its items separated by a space.
                          [](const Values& list) {
                              std::string text;
                              for (const auto& item : list) {
                                  if (!text.empty()) {
                                      text += ' ';
                                  }
                                  text += item.to_text();
                              }
                              return text;
                          },

                          // Numbers, without their unit.
                          [](const auto& number) { return format_number(value_of(number)); },
                      },
                      storage_);
}

// --------------------------------------------------------------------------
std::string Value::describe() const
{
    return std::visit(Overloaded{
                          [](std::monostate) { return std::string("null"); },
                          [](bool) { return std::string("boolean"); },
                          [](const std::string&) { return std::string("string"); },
                          [](const sle::Symbol& symbol) { return fmt::format("symbol '{}'", symbol.name); },
                          [](const sle::Color&) { return std::string("color"); },
                          [](const ImagePtr&) { return std::string("image"); },
                          [](const Values&) { return std::string("list"); },
                          [](const LayerList&) { return std::string("list"); },
                          [](const DataRef& reference) { return std::string(reference.node->is_array() ? "array" : "object"); },
                          [](const auto& number) { return quantity_type_name(sle::Quantity(number)); },
                      },
                      storage_);
}

// --------------------------------------------------------------------------
nlohmann::json Value::to_json() const
{
    return std::visit(Overloaded{
                          [](std::monostate) -> nlohmann::json { return nullptr; },
                          [](bool boolean) -> nlohmann::json { return boolean; },
                          [](const std::string& string) -> nlohmann::json { return string; },
                          [](const sle::Symbol& symbol) -> nlohmann::json { return symbol.name; },
                          [](const sle::Color& color) -> nlohmann::json { return color.to_string(); },
                          [](const ImagePtr&) -> nlohmann::json { return nullptr; },
                          [](const LayerList&) -> nlohmann::json { return nullptr; },
                          [](const DataRef& reference) -> nlohmann::json { return *reference.node; },
                          [](const Values& list) -> nlohmann::json {
                              nlohmann::json array = nlohmann::json::array();
                              for (const auto& item : list) {
                                  array.push_back(item.to_json());
                              }
                              return array;
                          },
                          [](double number) -> nlohmann::json { return number; },

                          // Quantities with a unit: string of the language syntax ("8px", "50%").
                          [](const auto& number) -> nlohmann::json {
                              const sle::Quantity quantity(number);
                              return fmt::format("{}{}", format_number(value_of(number)), unit_name(quantity));
                          },
                      },
                      storage_);
}

// --------------------------------------------------------------------------
std::span<const Value> Value::items() const
{
    // A list gives its items, a null value none, any other value gives itself.
    if (const auto* list = get<Values>()) {
        return *list;
    }
    if (is_null()) {
        return {};
    }

    return {this, 1};
}

}   // namespace sle
