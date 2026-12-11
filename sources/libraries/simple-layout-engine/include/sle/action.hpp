#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

// Host actions: one lambda per action, whose signature gives the number and types of the
// parameters, checked when files are loaded.
//
//     engine.on("pick", [](int index) { … });
//     engine.on("mixer_volume", [](int track, float volume) { … });
//     engine.on("rename", [](const std::string& name) { … });
namespace sle {

// --------------------------------------------------------------------------
// Type of an action parameter.
// --------------------------------------------------------------------------
enum class ParamType { Bool, Integer, Real, String };

// --------------------------------------------------------------------------
// Name for diagnostics: "boolean", "integer", "number", "string".
// --------------------------------------------------------------------------
inline std::string param_type_name(ParamType t)
{
    switch (t) {
        case ParamType::Bool:
            return "boolean";
        case ParamType::Integer:
            return "integer";
        case ParamType::Real:
            return "number";
        case ParamType::String:
            return "string";
    }
    return {};
}

// --------------------------------------------------------------------------
// Argument converted by the engine, of the type declared by the parameter: bool (Bool), int64 (Integer),
// double (Real), string (String).
// --------------------------------------------------------------------------
using ActionArg = std::variant<bool, std::int64_t, double, std::string>;

// --------------------------------------------------------------------------
// Bounds of an integer parameter, those of its C++ type (an `unsigned char` rejects 300 and -1).
// --------------------------------------------------------------------------
struct IntRange
{
    std::int64_t min = std::numeric_limits<std::int64_t>::min();
    std::int64_t max = std::numeric_limits<std::int64_t>::max();

    [[nodiscard]] constexpr bool contains(std::int64_t v) const { return v >= min && v <= max; }
    bool operator==(const IntRange&) const = default;
};

// --------------------------------------------------------------------------
// Registered action: parameter types, integer bounds (one per parameter, or none) and call. `invoke` receives
// exactly one argument per parameter, each of the declared type and within its bounds; if it is empty
// (ActionSpec built by hand), the call is ignored.
// --------------------------------------------------------------------------
struct ActionSpec
{
    std::vector<ParamType> params;
    std::function<void(std::span<const ActionArg>)> invoke;
    std::vector<IntRange> ranges;

    [[nodiscard]] IntRange range(const std::size_t i) const { return i < ranges.size() ? ranges[i] : IntRange{}; }
};

namespace detail {

// --------------------------------------------------------------------------
template <class>
inline constexpr bool kAlwaysFalse = false;

// --------------------------------------------------------------------------
// Parameters of a callable: call operator of a lambda or functor, function, function pointer.
// --------------------------------------------------------------------------
template <class F>
struct Signature : Signature<decltype(&F::operator())>
{
};

template <class R, class... A>
struct Signature<R(A...)>
{
    using Args = std::tuple<A...>;
};

template <class R, class... A>
struct Signature<R (*)(A...)> : Signature<R(A...)>
{
};

template <class R, class... A>
struct Signature<R (*)(A...) noexcept> : Signature<R(A...)>
{
};

template <class C, class R, class... A>
struct Signature<R (C::*)(A...)> : Signature<R(A...)>
{
};

template <class C, class R, class... A>
struct Signature<R (C::*)(A...) const> : Signature<R(A...)>
{
};

template <class C, class R, class... A>
struct Signature<R (C::*)(A...) noexcept> : Signature<R(A...)>
{
};

template <class C, class R, class... A>
struct Signature<R (C::*)(A...) const noexcept> : Signature<R(A...)>
{
};

// --------------------------------------------------------------------------
// Parameter type accepted for T: bool, integer, floating point, std::string, by value or
// const reference.
// --------------------------------------------------------------------------
template <class T>
constexpr ParamType param_type()
{
    using U = std::remove_cvref_t<T>;
    static_assert(!std::is_lvalue_reference_v<T> || std::is_const_v<std::remove_reference_t<T>>,
                  "action parameter: non-const reference not allowed");
    static_assert(!std::is_same_v<U, char> && !std::is_same_v<U, signed char> && !std::is_same_v<U, wchar_t> &&
                      !std::is_same_v<U, char8_t> && !std::is_same_v<U, char16_t> && !std::is_same_v<U, char32_t>,
                  "action parameter: character type not allowed (std::string or integer expected)");
    if constexpr (std::is_same_v<U, bool>)
        return ParamType::Bool;
    else if constexpr (std::is_integral_v<U>)
        return ParamType::Integer;
    else if constexpr (std::is_floating_point_v<U>)
        return ParamType::Real;
    else if constexpr (std::is_same_v<U, std::string>)
        return ParamType::String;
    else
        static_assert(kAlwaysFalse<U>, "action parameter: bool, integer, floating point or std::string expected");
}

// --------------------------------------------------------------------------
// Bounds of T if it is an integer, unlimited otherwise.
// --------------------------------------------------------------------------
template <class T>
constexpr IntRange int_range()
{
    using U = std::remove_cvref_t<T>;
    IntRange r;
    if constexpr (std::is_integral_v<U> && !std::is_same_v<U, bool>) {
        using L = std::numeric_limits<U>;
        if constexpr (std::is_signed_v<U>)
            r.min = static_cast<std::int64_t>(L::min());
        else
            r.min = 0;
        if constexpr (L::max() <= static_cast<std::make_unsigned_t<std::int64_t>>(std::numeric_limits<std::int64_t>::max()))
            r.max = static_cast<std::int64_t>(L::max());
    }
    return r;
}

// --------------------------------------------------------------------------
// Argument of the type declared by param_type<T>() to T (within the bounds int_range<T>()).
// --------------------------------------------------------------------------
template <class T>
decltype(auto) convert(const ActionArg& arg)
{
    using U = std::remove_cvref_t<T>;
    if constexpr (std::is_same_v<U, bool>)
        return std::get<bool>(arg);
    else if constexpr (std::is_integral_v<U>)
        return static_cast<U>(std::get<std::int64_t>(arg));
    else if constexpr (std::is_floating_point_v<U>)
        return static_cast<U>(std::get<double>(arg));
    else
        return static_cast<const std::string&>(std::get<std::string>(arg));
}

}   // namespace detail

// --------------------------------------------------------------------------
// Action built from a callable; its return value is ignored.
// --------------------------------------------------------------------------
template <class F>
ActionSpec make_action(F&& f)
{
    using Args = typename detail::Signature<std::remove_cvref_t<F>>::Args;
    return [&]<class... A>(std::type_identity<std::tuple<A...>>) {
        ActionSpec spec{{detail::param_type<A>()...}, {}, {detail::int_range<A>()...}};
        spec.invoke = [fn = std::forward<F>(f)](std::span<const ActionArg> args) mutable {
            [&]<std::size_t... I>(std::index_sequence<I...>) { fn(detail::convert<A>(args[I])...); }(std::index_sequence_for<A...>{});
        };
        return spec;
    }(std::type_identity<Args>{});
}

}   // namespace sle
