// Tutorial: a tic-tac-toe, the shortest host.
//
// tictactoe.layout draws the board from the data, nine cells in a Grid, and calls two actions:
// play(index) on a click in a cell, new_game() on the button. This file holds the rules (TicTacToe),
// and gives the board to the layout as data after each move.
//
// The layout is read from the sources (TICTACTOE_LAYOUT, set by CMake): edit it, start again, no rebuild.
// Backend chosen by --sdl (default) or --glfw.
#include <sle/engine.hpp>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

#include "check.hpp"

// --------------------------------------------------------------------------
// Rules of the tic-tac-toe: a 3 × 3 board, X starts, three marks in a line win.
// --------------------------------------------------------------------------
class TicTacToe
{
  public:
    // Puts the mark of the player to play in the cell `index` (0 to 8, row by row), if it is free and the
    // game goes on.
    void play(int index);

    // Empty board, X to play.
    void new_game() { *this = TicTacToe(); }

    // Data drawn by the layout.
    [[nodiscard]] nlohmann::json data() const;

  private:
    static constexpr int kCellCount = 9;
    static constexpr int kLineLength = 3;
    using Line = std::array<int, kLineLength>;

    // The eight lines of the board: rows, columns, diagonals.
    static constexpr std::array<Line, 8> kLines = {{
        {0, 1, 2},
        {3, 4, 5},
        {6, 7, 8},
        {0, 3, 6},
        {1, 4, 7},
        {2, 5, 8},
        {0, 4, 8},
        {2, 4, 6},
    }};

    // Line full of the marks of the player who just played, if there is one.
    [[nodiscard]] std::optional<Line> find_winning_line() const;

    std::array<std::string, kCellCount> marks_;
    std::string player_ = "X";
    std::optional<Line> winning_line_;
    int moves_ = 0;
    bool over_ = false;
};

// --------------------------------------------------------------------------
void TicTacToe::play(const int index)
{
    // Refused: outside the board, cell taken, or game finished.
    if (index < 0 || index >= kCellCount || over_ || !marks_[index].empty()) {
        return;
    }

    // Move, then end of the game: a full line, or a full board.
    marks_[index] = player_;
    ++moves_;
    winning_line_ = find_winning_line();
    over_ = winning_line_.has_value() || moves_ == kCellCount;

    // Turn of the other player.
    if (!over_) {
        player_ = (player_ == "X") ? "O" : "X";
    }
}

// --------------------------------------------------------------------------
std::optional<TicTacToe::Line> TicTacToe::find_winning_line() const
{
    for (const Line& line : kLines) {
        const bool full = std::ranges::all_of(line, [&](const int cell) { return marks_[cell] == player_; });
        if (full) {
            return line;
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
nlohmann::json TicTacToe::data() const
{
    // Cells: the mark, and whether it belongs to the winning line.
    nlohmann::json cells = nlohmann::json::array();
    for (int index = 0; index < kCellCount; ++index) {
        const bool on_line = winning_line_ && std::ranges::find(*winning_line_, index) != winning_line_->end();
        cells.push_back({
            {"mark", marks_[index]},
            {"win", on_line},
        });
    }

    // Status line: who wins, a draw, or who plays.
    std::string status;
    if (winning_line_) {
        status = fmt::format("{} wins", player_);
    }
    else if (over_) {
        status = "Draw";
    }
    else {
        status = fmt::format("{} to play", player_);
    }

    return {
        {"cells", cells},
        {"status", status},
        {"over", over_},
    };
}

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // Light colors of the engine, for the controls (Slider, Button) on the light window of the layout.
    sle::Engine engine(sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light));
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW, {
                                                                         .title = "Tic-tac-toe",
                                                                         .width = 360,
                                                                         .height = 460,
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

    // Data drawn by the layout, rebuilt after each action.
    TicTacToe game;
    nlohmann::json data = game.data();
    engine.on("play", [&](const int index) {
        game.play(index);
        data = game.data();
    });
    engine.on("new_game", [&] {
        game.new_game();
        data = game.data();
    });

    // Loading in strict mode: `data` shows the names that the layout may read.
    if (!engine.load_file(TICTACTOE_LAYOUT, data)) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    // ctest: one drawing to SVG, without a window (check-tutorial-tictactoe).
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
