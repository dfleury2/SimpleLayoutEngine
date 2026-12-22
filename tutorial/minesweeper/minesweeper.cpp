// Tutorial, step 2: a minesweeper.
//
// The board, the counters and the face are described by minesweeper.layout. This file holds:
//   - the rules of the game (Minesweeper), and the data drawn from them: one object per cell, counters, face;
//   - the actions `reveal(index)`, `flag(index)` and `new_game(level)`, called by the layout;
//   - the font Inter (regular and bold), and the icons of a flag and of a mine.
// The time changes without any action: the host draws each frame itself, with Engine::run_loop() and
// Engine::frame(), and updates `time` before.
//
// The layout is read from the sources (MINESWEEPER_LAYOUT, set by CMake): edit it, start again, no rebuild.
// Backend chosen by --sdl (default) or --glfw.
#include <sle/engine.hpp>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"

// --------------------------------------------------------------------------
// Size of the board and number of mines.
// --------------------------------------------------------------------------
struct Level
{
    std::string name;
    int columns = 0;
    int rows = 0;
    int mines = 0;
};

// --------------------------------------------------------------------------
// Levels of the original game.
// --------------------------------------------------------------------------
const std::array<Level, 3> kLevels = {{
    {
        .name = "Beginner (9 × 9, 10 mines)",
        .columns = 9,
        .rows = 9,
        .mines = 10,
    },
    {
        .name = "Intermediate (16 × 16, 40 mines)",
        .columns = 16,
        .rows = 16,
        .mines = 40,
    },
    {
        .name = "Expert (30 × 16, 99 mines)",
        .columns = 30,
        .rows = 16,
        .mines = 99,
    },
}};

// --------------------------------------------------------------------------
// A cell of the board.
// --------------------------------------------------------------------------
struct Cell
{
    bool mine = false;
    bool open = false;
    bool flag = false;
    int count = 0;   // mines in the eight cells around
};

// --------------------------------------------------------------------------
// Rules of the game. The mines are placed on the first click, away from it: the first click never loses.
// --------------------------------------------------------------------------
class Minesweeper
{
  public:
    explicit Minesweeper(const std::size_t level) { new_game(level); }

    // Empty board of `level` (index in kLevels), time at zero.
    void new_game(std::size_t level);
    // Left click: opens a hidden cell, or the cells around an open one whose mines are all flagged.
    void reveal(int index);
    // Right click: puts or removes a flag on a hidden cell.
    void flag(int index);

    // Data drawn by the layout, except the time.
    [[nodiscard]] nlohmann::json data() const;
    // Seconds since the first click, stopped at the end of the game, at most 999.
    [[nodiscard]] int elapsed_seconds() const;

  private:
    using Clock = std::chrono::steady_clock;
    enum class State { Playing, Won, Lost };

    [[nodiscard]] std::vector<int> neighbors(int index) const;
    void place_mines(int safe_index);
    void open_from(int index);
    void finish(State state);

    std::size_t level_index_ = 0;
    Level level_;
    std::vector<Cell> cells_;
    State state_ = State::Playing;
    bool mines_placed_ = false;
    int exploded_ = -1;   // mine clicked, -1 if none
    std::optional<Clock::time_point> start_;
    std::optional<Clock::time_point> end_;
    std::mt19937 random_{std::random_device{}()};
};

// --------------------------------------------------------------------------
void Minesweeper::new_game(const std::size_t level)
{
    level_index_ = std::min(level, kLevels.size() - 1);
    level_ = kLevels[level_index_];
    cells_.assign(std::size_t(level_.columns * level_.rows), Cell{});
    state_ = State::Playing;
    mines_placed_ = false;
    exploded_ = -1;
    start_.reset();
    end_.reset();
}

// --------------------------------------------------------------------------
void Minesweeper::reveal(const int index)
{
    if (state_ != State::Playing || index < 0 || index >= int(cells_.size())) {
        return;
    }

    const Cell& cell = cells_[std::size_t(index)];
    if (cell.flag) {
        return;
    }

    // Open cell: if all its mines are flagged, the other cells around are opened (a wrong flag loses).
    if (cell.open) {
        const std::vector<int> around = neighbors(index);
        const auto flags = std::ranges::count_if(around, [this](const int other) { return cells_[std::size_t(other)].flag; });
        if (flags == cell.count) {
            for (const int other : around) {
                open_from(other);
            }
        }
    }

    // First click: the mines are placed now, and the time starts.
    else {
        if (!mines_placed_) {
            place_mines(index);
            start_ = Clock::now();
        }
        open_from(index);
    }

    // Won when only the mines are still hidden.
    const auto hidden = std::ranges::count_if(cells_, [](const Cell& other) { return !other.open; });
    if (state_ == State::Playing && hidden == level_.mines) {
        finish(State::Won);
    }
}

// --------------------------------------------------------------------------
void Minesweeper::flag(const int index)
{
    if (state_ != State::Playing || index < 0 || index >= int(cells_.size())) {
        return;
    }

    Cell& cell = cells_[std::size_t(index)];
    if (!cell.open) {
        cell.flag = !cell.flag;
    }
}

// --------------------------------------------------------------------------
nlohmann::json Minesweeper::data() const
{
    // Cells as the layout draws them: the mines are only shown at the end.
    const bool lost = (state_ == State::Lost);
    nlohmann::json cells = nlohmann::json::array();
    int flags = 0;
    for (std::size_t index = 0; index < cells_.size(); ++index) {
        const Cell& cell = cells_[index];
        flags += cell.flag ? 1 : 0;
        cells.push_back({
            {"open", cell.open},
            {"flag", cell.flag},
            {"mine", lost && cell.mine && !cell.flag},
            {"boom", int(index) == exploded_},
            {"wrong", lost && cell.flag && !cell.mine},
            {"count", cell.count},
        });
    }

    // Names of the levels, for the Combo.
    nlohmann::json levels = nlohmann::json::array();
    for (const Level& level : kLevels) {
        levels.push_back(level.name);
    }

    // Face of the button, according to the state of the game.
    std::string face = ":)";
    switch (state_) {
        case State::Playing:
            break;
        case State::Won:
            face = "B)";
            break;
        case State::Lost:
            face = ":(";
            break;
    }

    return {
        {"levels", levels},
        {"level", level_index_},
        {"columns", level_.columns},
        {"mines_left", level_.mines - flags},
        {"time", elapsed_seconds()},
        {"face", face},
        {"cells", cells},
    };
}

// --------------------------------------------------------------------------
int Minesweeper::elapsed_seconds() const
{
    if (!start_) {
        return 0;
    }

    const Clock::time_point end = end_.value_or(Clock::now());
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(end - *start_).count();
    constexpr long long kMaxSeconds = 999;

    return int(std::min<long long>(seconds, kMaxSeconds));
}

// --------------------------------------------------------------------------
// Indices of the cells around `index`: eight, fewer on the edges.
// --------------------------------------------------------------------------
std::vector<int> Minesweeper::neighbors(const int index) const
{
    const int column = index % level_.columns;
    const int row = index / level_.columns;
    std::vector<int> around;

    for (int other_row = row - 1; other_row <= row + 1; ++other_row) {
        for (int other_column = column - 1; other_column <= column + 1; ++other_column) {
            const bool inside = other_row >= 0 && other_row < level_.rows && other_column >= 0 && other_column < level_.columns;
            const bool itself = (other_row == row && other_column == column);
            if (inside && !itself) {
                around.push_back(other_row * level_.columns + other_column);
            }
        }
    }

    return around;
}

// --------------------------------------------------------------------------
// Mines at random, neither on `safe_index` nor around it; then the count of each cell.
// --------------------------------------------------------------------------
void Minesweeper::place_mines(const int safe_index)
{
    // Candidate cells: all, except the safe area, shuffled; the first ones get the mines.
    std::vector<int> safe = neighbors(safe_index);
    safe.push_back(safe_index);
    std::vector<int> candidates;
    for (int index = 0; index < int(cells_.size()); ++index) {
        if (std::ranges::find(safe, index) == safe.end()) {
            candidates.push_back(index);
        }
    }
    std::ranges::shuffle(candidates, random_);

    const auto mines = std::min<std::size_t>(std::size_t(level_.mines), candidates.size());
    for (std::size_t rank = 0; rank < mines; ++rank) {
        cells_[std::size_t(candidates[rank])].mine = true;
    }

    // Count of the mines around each cell.
    for (int index = 0; index < int(cells_.size()); ++index) {
        const std::vector<int> around = neighbors(index);
        cells_[std::size_t(index)].count =
            int(std::ranges::count_if(around, [this](const int other) { return cells_[std::size_t(other)].mine; }));
    }

    mines_placed_ = true;
}

// --------------------------------------------------------------------------
// Opens `index`: a mine loses; a cell without a mine around opens its neighbors, and so on.
// --------------------------------------------------------------------------
void Minesweeper::open_from(const int index)
{
    if (state_ != State::Playing) {
        return;
    }

    // Mine: the game is lost, this one is drawn in red.
    if (cells_[std::size_t(index)].mine && !cells_[std::size_t(index)].flag) {
        exploded_ = index;
        finish(State::Lost);
        return;
    }

    // Area without mines, opened cell by cell up to the cells that have a count.
    std::vector<int> pending = {index};
    while (!pending.empty()) {
        const int current = pending.back();
        pending.pop_back();

        Cell& cell = cells_[std::size_t(current)];
        if (cell.open || cell.flag) {
            continue;
        }
        cell.open = true;

        if (cell.count == 0) {
            const std::vector<int> around = neighbors(current);
            pending.insert(pending.end(), around.begin(), around.end());
        }
    }
}

// --------------------------------------------------------------------------
// End of the game: the time stops; won, all the mines get a flag.
// --------------------------------------------------------------------------
void Minesweeper::finish(const State state)
{
    state_ = state;
    end_ = Clock::now();

    if (state == State::Won) {
        for (Cell& cell : cells_) {
            cell.flag = cell.mine;
        }
    }
}

// --------------------------------------------------------------------------
// Polyline on the 24 × 24 grid of the icons: closed and filled, or open and stroked.
// --------------------------------------------------------------------------
sle::IconShape polyline(const std::initializer_list<sle::Vec2> points, const bool filled)
{
    sle::IconShape shape{.fill = filled};

    // One move to the first point, then one line to each of the others.
    for (const sle::Vec2& point : points) {
        const auto kind = shape.path.empty() ? sle::PathCmd::Kind::Move : sle::PathCmd::Kind::Line;
        shape.path.push_back({
            .kind = kind,
            .p = point,
        });
    }

    if (filled) {
        shape.path.push_back({.kind = sle::PathCmd::Kind::Close});
    }

    return shape;
}

// --------------------------------------------------------------------------
// Filled disk of center (12, 12) and radius `radius`, in four Bézier curves.
// --------------------------------------------------------------------------
sle::IconShape disk(const float radius)
{
    // Distance of the control points that makes a quarter of a circle.
    constexpr float kQuarter = 0.5523f;
    constexpr float kCenter = 12;
    const float handle = radius * kQuarter;
    const float left = kCenter - radius;
    const float right = kCenter + radius;
    const float top = kCenter - radius;
    const float bottom = kCenter + radius;

    const auto point = [](const float x, const float y) {
        return sle::Vec2{
            .x = x,
            .y = y,
        };
    };
    const auto curve = [&](const sle::Vec2 control1, const sle::Vec2 control2, const sle::Vec2 end) {
        return sle::PathCmd{
            .kind = sle::PathCmd::Kind::Cubic,
            .p = end,
            .c1 = control1,
            .c2 = control2,
        };
    };

    // From the top, clockwise.
    return {
        .path =
            {
                {.kind = sle::PathCmd::Kind::Move, .p = point(kCenter, top)},
                curve(point(kCenter + handle, top), point(right, kCenter - handle), point(right, kCenter)),
                curve(point(right, kCenter + handle), point(kCenter + handle, bottom), point(kCenter, bottom)),
                curve(point(kCenter - handle, bottom), point(left, kCenter + handle), point(left, kCenter)),
                curve(point(left, kCenter - handle), point(kCenter - handle, top), point(kCenter, top)),
                {.kind = sle::PathCmd::Kind::Close},
            },
        .fill = true,
    };
}

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // Light colors of the engine, for the Combo of the levels; window wide enough for the expert board.
    sle::Engine engine(sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light));
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW, {
                                                                         .title = "Minesweeper",
                                                                         .width = 780,
                                                                         .height = 560,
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

    // Icons of the layout: the pole and the cloth of a flag (stacked by the layout, in two colors), a mine
    // with its spikes.
    engine.icon("pole", {
                            polyline({{14, 3}, {14, 19}}, false),
                            polyline({{7, 20}, {21, 20}}, false),
                        });
    engine.icon("cloth", {polyline({{14, 3}, {4, 7.5f}, {14, 12}}, true)});
    engine.icon("mine", {
                            disk(6.5f),
                            polyline({{12, 2}, {12, 22}}, false),
                            polyline({{2, 12}, {22, 12}}, false),
                            polyline({{5, 5}, {19, 19}}, false),
                            polyline({{19, 5}, {5, 19}}, false),
                        });

    // Game and data drawn by the layout; each action plays, then draws the board again.
    Minesweeper game(0);
    nlohmann::json data = game.data();
    engine.on("reveal", [&](const int index) {
        game.reveal(index);
        data = game.data();
    });
    engine.on("flag", [&](const int index) {
        game.flag(index);
        data = game.data();
    });
    engine.on("new_game", [&](const int level) {
        game.new_game(std::size_t(std::max(level, 0)));
        data = game.data();
    });

    // Loading in strict mode: `data` shows the names and the fields that the layout may read.
    if (!engine.load_file(MINESWEEPER_LAYOUT, data)) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }

    // ctest: one drawing to SVG, without a window (check-tutorial-minesweeper).
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    // Loop of the window: the time is updated, then the layout is drawn, with the actions of the frame.
    std::set<std::string> printed;
    return engine.run_loop([&](const float scale) {
        data["time"] = game.elapsed_seconds();
        engine.frame({}, data, {.draw = {.scale = scale}});

        // Diagnostics of the frame on the standard error, once each.
        for (const auto& diagnostic : engine.diagnostics()) {
            const std::string text = diagnostic.to_string();
            if (printed.insert(text).second) {
                fmt::println(stderr, "{}", text);
            }
        }
    });
}
