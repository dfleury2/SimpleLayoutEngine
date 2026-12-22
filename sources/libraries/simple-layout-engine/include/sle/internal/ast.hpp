#pragma once

#include <sle/internal/value.hpp>

#include <concepts>
#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

// Syntax tree of a .layout file. One class per kind of node, gathered by std::variant; nodes are
// values: a copy is deep.
namespace sle::ast {

// --------------------------------------------------------------------------
struct Pos
{
    std::string file;
    int line = 0;
    int column = 0;

    [[nodiscard]] std::string to_string() const;
};

// --------------------------------------------------------------------------
// Single value stored apart, for a type that is still incomplete (recursive node). Deep copy; never empty,
// except after a move.
// --------------------------------------------------------------------------
template <class T>
class Indirect
{
  public:
    template <class U>
        requires std::same_as<std::remove_cvref_t<U>, T>
    Indirect(U&& value) : ptr_(std::make_unique<T>(std::forward<U>(value)))
    {
    }

    Indirect(const Indirect& other) : ptr_(other.ptr_ ? std::make_unique<T>(*other.ptr_) : nullptr) {}
    Indirect(Indirect&&) noexcept = default;

    Indirect& operator=(const Indirect& other)
    {
        Indirect copy(other);
        ptr_.swap(copy.ptr_);
        return *this;
    }
    Indirect& operator=(Indirect&&) noexcept = default;

    ~Indirect() = default;

    T& operator*() { return *ptr_; }
    const T& operator*() const { return *ptr_; }
    T* operator->() { return ptr_.get(); }
    const T* operator->() const { return ptr_.get(); }

  private:
    std::unique_ptr<T> ptr_;
};

// --------------------------------------------------------------------------
// Operators; arithmetic ones are in value.hpp.
// --------------------------------------------------------------------------
struct Less
{
    static inline std::string text = "<";
    bool operator()(const auto& l, const auto& r) const { return l < r; }
};

// --------------------------------------------------------------------------
struct LessEqual
{
    static inline std::string text = "<=";
    bool operator()(const auto& l, const auto& r) const { return l <= r; }
};

// --------------------------------------------------------------------------
struct Greater
{
    static inline std::string text = ">";
    bool operator()(const auto& l, const auto& r) const { return l > r; }
};

// --------------------------------------------------------------------------
struct GreaterEqual
{
    static inline std::string text = ">=";
    bool operator()(const auto& l, const auto& r) const { return l >= r; }
};

// --------------------------------------------------------------------------
using ComparisonOp = std::variant<Less, LessEqual, Greater, GreaterEqual>;

// --------------------------------------------------------------------------
struct Equal
{
    static inline std::string text = "==";
    bool operator()(const auto& l, const auto& r) const { return l == r; }
};

// --------------------------------------------------------------------------
struct NotEqual
{
    static inline std::string text = "!=";
    bool operator()(const auto& l, const auto& r) const { return l != r; }
};

// --------------------------------------------------------------------------
using EqualityOp = std::variant<Equal, NotEqual>;

// --------------------------------------------------------------------------
struct And
{
    static inline std::string text = "&&";
};

// --------------------------------------------------------------------------
struct Or
{
    static inline std::string text = "||";
};

// --------------------------------------------------------------------------
using LogicalOp = std::variant<And, Or>;

// --------------------------------------------------------------------------
// Expressions
// --------------------------------------------------------------------------
struct Expr;

// --------------------------------------------------------------------------
struct Literal
{
    Value value;
};

// --------------------------------------------------------------------------
struct Var
{
    std::string name;   // without "$"
};

// --------------------------------------------------------------------------
struct Symbol
{
    std::string name;
};

// --------------------------------------------------------------------------
struct Not
{
    static inline std::string text = "!";
    Indirect<Expr> operand;
};

// --------------------------------------------------------------------------
struct Negate
{
    static inline std::string text = "-";
    Indirect<Expr> operand;
};

// --------------------------------------------------------------------------
struct Arithmetic
{
    ArithmeticOp op;
    Indirect<Expr> left;
    Indirect<Expr> right;
};

// --------------------------------------------------------------------------
struct Comparison
{
    ComparisonOp op;
    Indirect<Expr> left;
    Indirect<Expr> right;
};

// --------------------------------------------------------------------------
struct Equality
{
    EqualityOp op;
    Indirect<Expr> left;
    Indirect<Expr> right;
};

// --------------------------------------------------------------------------
// The right side is only evaluated if the left one does not decide the result.
// --------------------------------------------------------------------------
struct Logical
{
    LogicalOp op;
    Indirect<Expr> left;
    Indirect<Expr> right;
};

// --------------------------------------------------------------------------
// left ?? right: the right side if the left one is null.
// --------------------------------------------------------------------------
struct Coalesce
{
    static inline std::string text = "??";
    Indirect<Expr> left;
    Indirect<Expr> right;
};

// --------------------------------------------------------------------------
// (condition ? then_value : else_value): only the chosen value is evaluated.
// --------------------------------------------------------------------------
struct Conditional
{
    Indirect<Expr> condition;
    Indirect<Expr> then_value;
    Indirect<Expr> else_value;
};

// --------------------------------------------------------------------------
// base.name
// --------------------------------------------------------------------------
struct Field
{
    Indirect<Expr> base;
    std::string name;
};

// --------------------------------------------------------------------------
// base[index]
// --------------------------------------------------------------------------
struct Index
{
    Indirect<Expr> base;
    Indirect<Expr> index;
};

// --------------------------------------------------------------------------
// Interpolated string: literals (strings) and expressions.
// --------------------------------------------------------------------------
struct Interp
{
    std::vector<Expr> parts;
};

// --------------------------------------------------------------------------
// rgb(args...)
// --------------------------------------------------------------------------
struct Rgb
{
    std::vector<Expr> args;
};

// --------------------------------------------------------------------------
// Image file named by the layout: its notation, and the image read on loading (null before).
// --------------------------------------------------------------------------
struct ImageSource
{
    Pos pos;
    std::string path;
    ImagePtr image;
};

// --------------------------------------------------------------------------
// image("path"): the source is shared with the document, which lists those to read (Document::images).
// --------------------------------------------------------------------------
struct Image
{
    std::shared_ptr<ImageSource> source;
};

// --------------------------------------------------------------------------
// lighten(color, amount), darken(color, amount), mix(color, color, amount), contrast(color): a color computed from
// others.
// --------------------------------------------------------------------------
struct ColorFunction
{
    enum class Kind { Lighten, Darken, Mix, Contrast };
    Kind kind = Kind::Lighten;
    std::vector<Expr> args;   // the colors, then the amount (a percentage), except for contrast

    [[nodiscard]] const char* name() const
    {
        switch (kind) {
            case Kind::Lighten:
                return "lighten";
            case Kind::Darken:
                return "darken";
            case Kind::Mix:
                return "mix";
            case Kind::Contrast:
                break;
        }
        return "contrast";
    }
    [[nodiscard]] bool has_amount() const { return kind != Kind::Contrast; }
    // Number of color arguments, before the amount.
    [[nodiscard]] std::size_t colors() const { return has_amount() && !args.empty() ? args.size() - 1 : args.size(); }
};

// --------------------------------------------------------------------------
struct Expr
{
    std::variant<Literal, Var, Symbol, Not, Negate, Arithmetic, Comparison, Equality, Logical, Coalesce, Conditional, Field, Index, Interp,
                 Rgb, ColorFunction, Image>
        variant;
    Pos pos;

    template <class T>
    [[nodiscard]] bool is() const
    {
        return std::holds_alternative<T>(variant);
    }
    template <class T>
    [[nodiscard]] const T* get() const
    {
        return std::get_if<T>(&variant);
    }
};

// --------------------------------------------------------------------------
// Calls `f` on the possible values of `e`: those of a conditional expression, or `e`.
// --------------------------------------------------------------------------
template <class F>
void for_each_choice(const Expr& e, F&& f);

// --------------------------------------------------------------------------
// Calls `f` on the possible values of `e`: those of a `? :` or a `??`, or `e`.
// --------------------------------------------------------------------------
template <class F>
void for_each_alternative(const Expr& e, F&& f);

// --------------------------------------------------------------------------
// Calls `f` on each direct sub-expression of `e`.
// --------------------------------------------------------------------------
template <class F>
void for_each_operand(const Expr& e, F&& f)
{
    std::visit(
        [&]<class T>(const T& n) {
            if constexpr (requires { n.operand; }) {
                f(*n.operand);
            }
            if constexpr (requires { n.left; }) {
                f(*n.left);
                f(*n.right);
            }
            if constexpr (requires { n.condition; }) {
                f(*n.condition);
                f(*n.then_value);
                f(*n.else_value);
            }
            if constexpr (requires { n.base; }) {
                f(*n.base);
            }
            if constexpr (requires { n.index; }) {
                f(*n.index);
            }
            if constexpr (requires { n.parts; }) {
                for (const Expr& part : n.parts) {
                    f(part);
                }
            }
            if constexpr (requires { n.args; }) {
                for (const Expr& arg : n.args) {
                    f(arg);
                }
            }
        },
        e.variant);
}

// --------------------------------------------------------------------------
// Members of a block and file-level statements
// --------------------------------------------------------------------------
struct Member;

// --------------------------------------------------------------------------
struct Import
{
    Pos pos;
    std::string path;
};

// --------------------------------------------------------------------------
struct Declaration
{
    Pos pos;
    std::string name;   // without "$"
    std::vector<Expr> values;
};

// --------------------------------------------------------------------------
struct Component
{
    Pos pos;
    std::string name;
    std::vector<std::string> params;   // without "$"
    std::vector<std::string> events;
    std::vector<Member> body;
};

// --------------------------------------------------------------------------
struct Node
{
    Pos pos;
    std::string type;
    std::string id;   // without "#", empty if absent
    std::vector<Member> body;
};

// --------------------------------------------------------------------------
// Reference to a file-level node.
// --------------------------------------------------------------------------
struct NodeRef
{
    Pos pos;
    std::string type;
    std::string id;
};

// --------------------------------------------------------------------------
// Separator between two values of a property: `,` between two layers, `/` in a layer. `index`: value that follows it.
// --------------------------------------------------------------------------
struct Separator
{
    enum class Kind { Comma, Slash };
    Kind kind = Kind::Comma;
    std::size_t index = 0;
};

// --------------------------------------------------------------------------
// `values`: all of them in writing order, those of several layers included.
// --------------------------------------------------------------------------
struct Property
{
    Pos pos;
    std::string name;
    std::vector<Expr> values;
    std::vector<Separator> separators;
};

// --------------------------------------------------------------------------
// use style1 style2;
// --------------------------------------------------------------------------
struct Use
{
    Pos pos;
    std::vector<Expr> values;
};

// --------------------------------------------------------------------------
// State of a node, from the weakest to the strictest: the properties of :pressed win over those of :hover.
// Disabled excludes the other two: only its own properties are applied. Checked (the chosen Tab, the selected
// TreeItem, the Toggle or the MenuItem whose value is true) goes with the others, and is applied before them; Focus
// (the TextEdit being edited) is applied after Checked and before Hover, and is excluded by Disabled. A node is never
// in these two states alone: they are flags of the Widget.
// --------------------------------------------------------------------------
enum class State { None, Hover, Pressed, Disabled, Checked, Focus };

// --------------------------------------------------------------------------
// :hover { … }, :pressed { … }, :disabled { … }, :checked { … }, :focus { … }
// --------------------------------------------------------------------------
struct StateBlock
{
    Pos pos;
    State state = State::None;
    std::vector<std::variant<Use, Property>> items;
};

// --------------------------------------------------------------------------
// Named style, or type style if `name` is a type name.
// --------------------------------------------------------------------------
struct Style
{
    Pos pos;
    std::string name;
    std::vector<std::variant<Use, Property, StateBlock>> body;
};

// --------------------------------------------------------------------------
// on event: action(args...), or on event: trigger action(args...)
// --------------------------------------------------------------------------
struct Handler
{
    Pos pos;
    std::string event;
    std::string action;
    bool trigger = false;
    std::vector<Expr> args;
};

// --------------------------------------------------------------------------
struct If
{
    Pos pos;
    Expr condition;
    std::vector<Member> body;
    std::vector<Member> else_body;
    bool has_else = false;
};

// --------------------------------------------------------------------------
// for $variable, $index in array
// --------------------------------------------------------------------------
struct For
{
    Pos pos;
    std::string variable;
    std::string index;   // empty if absent
    Expr array;
    std::vector<Member> body;
};

// --------------------------------------------------------------------------
// Member of a block.
// --------------------------------------------------------------------------
struct Member
{
    std::variant<Node, NodeRef, Use, Property, StateBlock, Handler, Declaration, If, For> variant;

    template <class T>
    [[nodiscard]] bool is() const
    {
        return std::holds_alternative<T>(variant);
    }
    template <class T>
    [[nodiscard]] const T* get() const
    {
        return std::get_if<T>(&variant);
    }
};

// --------------------------------------------------------------------------
// File-level statement.
// --------------------------------------------------------------------------
using Statement = std::variant<Import, Declaration, Style, Component, Node>;

// --------------------------------------------------------------------------
struct Document
{
    std::string file;
    std::vector<Statement> statements;
    std::vector<std::shared_ptr<ImageSource>> images;   // files named by image("path"), in writing order
};

// --------------------------------------------------------------------------
template <class F>
void for_each_choice(const Expr& e, F&& f)
{
    if (const auto* c = e.get<Conditional>()) {
        for_each_choice(*c->then_value, f);
        for_each_choice(*c->else_value, f);
    }
    else {
        f(e);
    }
}

// --------------------------------------------------------------------------
template <class F>
void for_each_alternative(const Expr& e, F&& f)
{
    if (const auto* conditional = e.get<Conditional>()) {
        for_each_alternative(*conditional->then_value, f);
        for_each_alternative(*conditional->else_value, f);
    }
    else if (const auto* coalesce = e.get<Coalesce>()) {
        for_each_alternative(*coalesce->left, f);
        for_each_alternative(*coalesce->right, f);
    }
    else {
        f(e);
    }
}

}   // namespace sle::ast
