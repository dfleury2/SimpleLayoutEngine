// Game of the examples sle-example-host-loop-*: a ball moved on a grid, with a score of one point per move. Shared by
// the SDL3 and the GLFW versions, which only differ by their window, their events and their drawing. Independent of
// SimpleLayout.
#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace host_loop {

constexpr int kColumns = 10;
constexpr int kRows = 8;
constexpr int kWindowWidth = 900;
constexpr int kWindowHeight = 600;
constexpr float kBoardMargin = 24.0f;   // between the edges of the window and the grid
constexpr float kBallRatio = 0.35f;     // radius of the ball / side of a cell
constexpr int kBallSegments = 32;       // segments of the edge of the ball

// --------------------------------------------------------------------------
// Colors of the game, components from 0 to 1.
// --------------------------------------------------------------------------
struct Color
{
    float red = 0;
    float green = 0;
    float blue = 0;
};

constexpr Color kBackground{
    .red = 0.094f,
    .green = 0.102f,
    .blue = 0.118f,
};
constexpr Color kLightCell{
    .red = 0.227f,
    .green = 0.243f,
    .blue = 0.275f,
};
constexpr Color kDarkCell{
    .red = 0.173f,
    .green = 0.184f,
    .blue = 0.212f,
};
constexpr Color kBall{
    .red = 1.0f,
    .green = 0.78f,
    .blue = 0.2f,
};

// --------------------------------------------------------------------------
// Cell of the grid.
// --------------------------------------------------------------------------
struct Cell
{
    int column = 0;
    int row = 0;
};

// --------------------------------------------------------------------------
// Rectangle in the coordinates of the window.
// --------------------------------------------------------------------------
struct Area
{
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
};

// --------------------------------------------------------------------------
// State of the game: the cell of the ball and the score, one point per move.
// --------------------------------------------------------------------------
struct Game
{
    Cell ball;
    int score = 0;

    // ----------------------------------------------------------------------
    // Moves the ball by one cell, kept on the board; a move against an edge scores nothing.
    // ----------------------------------------------------------------------
    void move(const int column_step, const int row_step)
    {
        place({
            .column = ball.column + column_step,
            .row = ball.row + row_step,
        });
    }

    // ----------------------------------------------------------------------
    // Puts the ball on a cell, kept on the board; one point if the ball has changed of cell.
    // ----------------------------------------------------------------------
    void place(const Cell& target)
    {
        const Cell kept{
            .column = std::clamp(target.column, 0, kColumns - 1),
            .row = std::clamp(target.row, 0, kRows - 1),
        };
        if (kept.column == ball.column && kept.row == ball.row) {
            return;
        }

        ball = kept;
        ++score;
    }

    // ----------------------------------------------------------------------
    // Ball back on the first cell, score back to zero.
    // ----------------------------------------------------------------------
    void reset()
    {
        ball = {};
        score = 0;
    }
};

// --------------------------------------------------------------------------
// Square cells of the grid, as large as possible in the window less a margin, centered.
// --------------------------------------------------------------------------
struct Board
{
    float left = 0;
    float top = 0;
    float cell = 0;

    // ----------------------------------------------------------------------
    static Board fit(const float window_width, const float window_height)
    {
        const float width = std::max(window_width - 2 * kBoardMargin, 0.0f);
        const float height = std::max(window_height - 2 * kBoardMargin, 0.0f);
        const float cell = std::min(width / kColumns, height / kRows);

        return {
            .left = (window_width - cell * kColumns) / 2,
            .top = (window_height - cell * kRows) / 2,
            .cell = cell,
        };
    }

    // ----------------------------------------------------------------------
    [[nodiscard]] Area cell_area(const Cell& target) const
    {
        return {
            .x = left + float(target.column) * cell,
            .y = top + float(target.row) * cell,
            .width = cell,
            .height = cell,
        };
    }

    // ----------------------------------------------------------------------
    // Cell under a point of the window, none outside the grid.
    // ----------------------------------------------------------------------
    [[nodiscard]] std::optional<Cell> cell_at(const float x, const float y) const
    {
        if (cell <= 0) {
            return std::nullopt;
        }

        const Cell found{
            .column = int(std::floor((x - left) / cell)),
            .row = int(std::floor((y - top) / cell)),
        };
        if (found.column < 0 || found.column >= kColumns || found.row < 0 || found.row >= kRows) {
            return std::nullopt;
        }

        return found;
    }
};

}   // namespace host_loop
