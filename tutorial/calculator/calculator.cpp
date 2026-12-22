// Tutorial, step 1: a calculator.
//
// The whole window is described by calculator.layout: display, memory keys and keypad. This file only holds
// what the layout cannot know:
//   - the state of the calculator (Calculator), and the data drawn from it (`display`, `expression`, `memory`);
//   - the action `press(key)`, called by each key of the layout;
//   - the font Inter (regular and bold), and two icons drawn on the keys (backspace and square root).
// Engine::run() opens the window and draws the layout until it is closed; the data is read again on every
// frame, so an action only has to update it.
//
// The layout is read from the sources (CALCULATOR_LAYOUT, set by CMake): edit it, start again, no rebuild.
// Backend chosen by --sdl (default) or --glfw.
#include <sle/engine.hpp>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <string>

#include "check.hpp"

// --------------------------------------------------------------------------
// State of a simple calculator, like the standard mode of the Windows calculator: the number being typed,
// the pending operation, and the memory.
// --------------------------------------------------------------------------
class Calculator
{
  public:
    // Applies a key of the layout: digit, ".", operator, "=", or the name of a function ("negate", "back"...).
    void press(const std::string& key);

    // Data drawn by the layout.
    [[nodiscard]] nlohmann::json data() const;

  private:
    static constexpr std::size_t kMaxDigits = 16;

    void type_digit(char digit);
    void type_point();
    void erase();
    void apply_operator(const std::string& symbol);
    void equals();
    void apply_function(const std::string& name);
    void apply_memory(const std::string& name);
    void clear_all();
    void fail(const std::string& message);

    [[nodiscard]] double value() const { return std::stod(entry_); }
    void show_result(double result);

    std::string entry_ = "0";            // number shown, as typed
    bool entry_is_result_ = false;       // the next digit starts a new number
    double accumulator_ = 0;             // left operand of the pending operation
    std::string pending_;                // pending operator, empty if none
    std::string expression_;             // operation shown above the number
    std::optional<double> memory_;       // MS, M+, M-; empty after MC
    std::optional<std::string> error_;   // message shown until the next key
};

// --------------------------------------------------------------------------
// Number written without useless zeros, at most 15 significant digits ("0.1", "1e+20").
// --------------------------------------------------------------------------
std::string format_number(const double number)
{
    // -0 is shown as 0.
    if (number == 0) {
        return "0";
    }

    return fmt::format("{:.15g}", number);
}

// --------------------------------------------------------------------------
// Result of `left operator right`; nullopt for a division by zero.
// --------------------------------------------------------------------------
std::optional<double> compute(const double left, const std::string& symbol, const double right)
{
    if (symbol == "+") {
        return left + right;
    }
    if (symbol == "-") {
        return left - right;
    }
    if (symbol == "×") {
        return left * right;
    }
    if (right == 0) {
        return std::nullopt;
    }

    return left / right;
}

// --------------------------------------------------------------------------
void Calculator::press(const std::string& key)
{
    // After an error, any key starts again from zero.
    if (error_) {
        clear_all();
    }

    // Keys of the layout, by kind.
    if (key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
        type_digit(key[0]);
    }
    else if (key == ".") {
        type_point();
    }
    else if (key == "back") {
        erase();
    }
    else if (key == "+" || key == "-" || key == "×" || key == "÷") {
        apply_operator(key);
    }
    else if (key == "=") {
        equals();
    }
    else if (key == "C") {
        clear_all();
    }
    else if (key == "CE") {
        entry_ = "0";
        entry_is_result_ = false;
    }
    else if (key.starts_with("M")) {
        apply_memory(key);
    }
    else {
        apply_function(key);
    }
}

// --------------------------------------------------------------------------
nlohmann::json Calculator::data() const
{
    return {
        {"display", error_.value_or(entry_)},
        {"expression", expression_},
        {"memory", memory_.has_value()},
    };
}

// --------------------------------------------------------------------------
void Calculator::type_digit(const char digit)
{
    // A digit after a result or an operator starts a new number.
    if (entry_is_result_ || entry_ == "0") {
        entry_ = std::string(1, digit);
        entry_is_result_ = false;
        return;
    }

    // Otherwise it is added at the end, up to the maximum number of digits.
    const std::size_t digits = entry_.size() - (entry_.find('.') != std::string::npos ? 1 : 0);
    if (digits < kMaxDigits) {
        entry_ += digit;
    }
}

// --------------------------------------------------------------------------
void Calculator::type_point()
{
    if (entry_is_result_) {
        entry_ = "0.";
        entry_is_result_ = false;
        return;
    }

    if (entry_.find('.') == std::string::npos) {
        entry_ += '.';
    }
}

// --------------------------------------------------------------------------
void Calculator::erase()
{
    // A result is not edited.
    if (entry_is_result_) {
        return;
    }

    // Last character removed; nothing left, or a lone sign, gives 0.
    entry_.pop_back();
    if (entry_.empty() || entry_ == "-") {
        entry_ = "0";
    }
}

// --------------------------------------------------------------------------
void Calculator::apply_operator(const std::string& symbol)
{
    // A second operator after a typed number first computes the pending operation: "2 + 3 ×" shows 5.
    if (!pending_.empty() && !entry_is_result_) {
        const std::optional<double> result = compute(accumulator_, pending_, value());
        if (!result) {
            fail("Cannot divide by zero");
            return;
        }
        show_result(*result);
    }

    // The number shown becomes the left operand.
    accumulator_ = value();
    pending_ = symbol;
    expression_ = fmt::format("{} {}", format_number(accumulator_), symbol);
    entry_is_result_ = true;
}

// --------------------------------------------------------------------------
void Calculator::equals()
{
    if (pending_.empty()) {
        return;
    }

    // Pending operation, written in full above the result.
    const double right = value();
    const std::optional<double> result = compute(accumulator_, pending_, right);
    if (!result) {
        fail("Cannot divide by zero");
        return;
    }

    expression_ = fmt::format("{} {} {} =", format_number(accumulator_), pending_, format_number(right));
    pending_.clear();
    show_result(*result);
}

// --------------------------------------------------------------------------
void Calculator::apply_function(const std::string& name)
{
    const double number = value();

    // Sign: changed in place, the number can still be typed.
    if (name == "negate") {
        if (entry_ != "0") {
            entry_ = entry_.starts_with("-") ? entry_.substr(1) : "-" + entry_;
        }
        return;
    }

    // Percentage: of the left operand for + and -, otherwise of 1.
    if (name == "%") {
        const bool of_accumulator = (pending_ == "+" || pending_ == "-");
        show_result(of_accumulator ? accumulator_ * number / 100 : number / 100);
        return;
    }

    // Functions of one number, refused outside their domain.
    if (name == "inverse") {
        if (number == 0) {
            fail("Cannot divide by zero");
            return;
        }
        show_result(1 / number);
    }
    else if (name == "square") {
        show_result(number * number);
    }
    else if (name == "root") {
        if (number < 0) {
            fail("Invalid input");
            return;
        }
        show_result(std::sqrt(number));
    }
}

// --------------------------------------------------------------------------
void Calculator::apply_memory(const std::string& name)
{
    if (name == "MC") {
        memory_.reset();
    }
    else if (name == "MR") {
        show_result(memory_.value_or(0));
    }
    else if (name == "MS") {
        memory_ = value();
        entry_is_result_ = true;
    }
    else if (name == "M+") {
        memory_ = memory_.value_or(0) + value();
        entry_is_result_ = true;
    }
    else if (name == "M-") {
        memory_ = memory_.value_or(0) - value();
        entry_is_result_ = true;
    }
}

// --------------------------------------------------------------------------
void Calculator::clear_all()
{
    entry_ = "0";
    entry_is_result_ = false;
    accumulator_ = 0;
    pending_.clear();
    expression_.clear();
    error_.reset();
}

// --------------------------------------------------------------------------
void Calculator::fail(const std::string& message)
{
    clear_all();
    error_ = message;
}

// --------------------------------------------------------------------------
void Calculator::show_result(const double result)
{
    entry_ = format_number(result);
    entry_is_result_ = true;
}

// --------------------------------------------------------------------------
// Icon made of one polyline, on the 24 × 24 grid of the icons, closed or not.
// --------------------------------------------------------------------------
sle::IconShape polyline(const std::initializer_list<sle::Vec2> points, const bool closed)
{
    sle::IconShape shape;

    // One move to the first point, then one line to each of the others.
    for (const sle::Vec2& point : points) {
        const auto kind = shape.path.empty() ? sle::PathCmd::Kind::Move : sle::PathCmd::Kind::Line;
        shape.path.push_back({
            .kind = kind,
            .p = point,
        });
    }

    if (closed) {
        shape.path.push_back({.kind = sle::PathCmd::Kind::Close});
    }

    return shape;
}

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // Window of 330 × 540, like the standard mode of the Windows calculator.
    sle::Engine engine;
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW, {
                                                                         .title = "Calculator",
                                                                         .width = 330,
                                                                         .height = 540,
                                                                     });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Font of the layout: Inter, regular and bold faces of the family `ui` (the default family).
    const std::filesystem::path fonts = TUTORIAL_FONT_DIR;
    const bool fonts_loaded = engine.load_font_file(fonts / "Inter-Regular.ttf", {.family = "ui"}) &&
                              engine.load_font_file(fonts / "Inter-Bold.ttf", {.family = "ui", .weight = sle::FontWeight::Bold});
    if (!fonts_loaded) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    // Icons of the layout: `backspace` (a key with a cross), `root` (square root sign).
    engine.icon("backspace", {
                                 polyline({{8, 5}, {21, 5}, {21, 19}, {8, 19}, {2, 12}}, true),
                                 polyline({{11, 9}, {17, 15}}, false),
                                 polyline({{17, 9}, {11, 15}}, false),
                             });
    engine.icon("root", {polyline({{2, 13}, {5, 12}, {9, 20}, {14, 4}, {22, 4}}, false)});

    // Data drawn by the layout, updated by the only action of the layout.
    Calculator calculator;
    nlohmann::json data = calculator.data();
    engine.on("press", [&](const std::string& key) {
        calculator.press(key);
        data = calculator.data();
    });

    // Loading in strict mode: `data` shows the names that the layout may read.
    if (!engine.load_file(CALCULATOR_LAYOUT, data)) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    // ctest: one drawing to SVG, without a window (check-tutorial-calculator).
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
