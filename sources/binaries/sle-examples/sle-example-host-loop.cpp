// sle-example-host-loop: a host that has its own window, its own renderer and its own event loop, like an SDL3 game:
// a ball moved on a grid. For now, SDL3 only, without SimpleLayout: the application as it is before the engine is
// added to it.
//
// Arrow keys move the ball by one cell; a click on a cell puts it there.
//
// --check: nothing to check yet (no layout); stops at once, without a window.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

namespace host_loop {

constexpr int kColumns = 10;
constexpr int kRows = 8;
constexpr int kWindowWidth = 900;
constexpr int kWindowHeight = 600;
constexpr float kBoardMargin = 24.0f;   // between the edges of the window and the grid
constexpr float kBallRatio = 0.35f;     // radius of the ball / side of a cell
constexpr int kBallSegments = 32;       // triangles of the disc of the ball

constexpr SDL_Color kBackground{
    .r = 24,
    .g = 26,
    .b = 30,
    .a = 255,
};
constexpr SDL_Color kLightCell{
    .r = 58,
    .g = 62,
    .b = 70,
    .a = 255,
};
constexpr SDL_Color kDarkCell{
    .r = 44,
    .g = 47,
    .b = 54,
    .a = 255,
};
constexpr SDL_FColor kBall{
    .r = 1.0f,
    .g = 0.78f,
    .b = 0.2f,
    .a = 1.0f,
};

// --------------------------------------------------------------------------
// State of the game: the cell of the ball and the number of moves.
// --------------------------------------------------------------------------
struct Game
{
    int column = 0;
    int row = 0;
    int moves = 0;

    // ----------------------------------------------------------------------
    // Moves the ball by one cell, kept on the board; a move against an edge is not counted.
    // ----------------------------------------------------------------------
    void move(const int column_step, const int row_step) { place(column + column_step, row + row_step); }

    // ----------------------------------------------------------------------
    // Puts the ball on a cell, kept on the board; counted if the ball has changed of cell.
    // ----------------------------------------------------------------------
    void place(const int target_column, const int target_row)
    {
        const int new_column = std::clamp(target_column, 0, kColumns - 1);
        const int new_row = std::clamp(target_row, 0, kRows - 1);
        if (new_column == column && new_row == row) {
            return;
        }

        column = new_column;
        row = new_row;
        ++moves;
    }

    // ----------------------------------------------------------------------
    // Arrow keys of the game.
    // ----------------------------------------------------------------------
    void key(const SDL_Keycode keycode)
    {
        switch (keycode) {
            case SDLK_LEFT:
                move(-1, 0);
                break;
            case SDLK_RIGHT:
                move(1, 0);
                break;
            case SDLK_UP:
                move(0, -1);
                break;
            case SDLK_DOWN:
                move(0, 1);
                break;
            default:
                break;
        }
    }
};

// --------------------------------------------------------------------------
// Square cells of the grid, as large as possible in an area less a margin, centered.
// --------------------------------------------------------------------------
struct Board
{
    float left = 0;
    float top = 0;
    float cell = 0;

    // ----------------------------------------------------------------------
    static Board fit(const SDL_FRect& area)
    {
        const float width = std::max(area.w - 2 * kBoardMargin, 0.0f);
        const float height = std::max(area.h - 2 * kBoardMargin, 0.0f);
        const float cell = std::min(width / kColumns, height / kRows);

        return {
            .left = area.x + (area.w - cell * kColumns) / 2,
            .top = area.y + (area.h - cell * kRows) / 2,
            .cell = cell,
        };
    }

    // ----------------------------------------------------------------------
    [[nodiscard]] SDL_FRect cell_rect(const int column, const int row) const
    {
        return {
            .x = left + float(column) * cell,
            .y = top + float(row) * cell,
            .w = cell,
            .h = cell,
        };
    }

    // ----------------------------------------------------------------------
    // Cell under a point of the window, none outside the grid.
    // ----------------------------------------------------------------------
    [[nodiscard]] std::optional<SDL_Point> cell_at(const float x, const float y) const
    {
        if (cell <= 0) {
            return std::nullopt;
        }

        const int column = int(std::floor((x - left) / cell));
        const int row = int(std::floor((y - top) / cell));
        if (column < 0 || column >= kColumns || row < 0 || row >= kRows) {
            return std::nullopt;
        }

        return SDL_Point{
            .x = column,
            .y = row,
        };
    }
};

// --------------------------------------------------------------------------
// Board in the whole window, in the coordinates of the window (those of the mouse events).
// --------------------------------------------------------------------------
Board window_board(SDL_Window& window)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(&window, &width, &height);

    return Board::fit({
        .x = 0,
        .y = 0,
        .w = float(width),
        .h = float(height),
    });
}

// --------------------------------------------------------------------------
// Grid in a checkerboard, then the ball as a disc made of a fan of triangles.
// --------------------------------------------------------------------------
void draw_board(SDL_Renderer& renderer, const Board& board, const Game& game)
{
    // Cells, alternately light and dark.
    for (int row = 0; row < kRows; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            const SDL_Color& color = (column + row) % 2 == 0 ? kLightCell : kDarkCell;
            const SDL_FRect rect = board.cell_rect(column, row);
            SDL_SetRenderDrawColor(&renderer, color.r, color.g, color.b, color.a);
            SDL_RenderFillRect(&renderer, &rect);
        }
    }

    // Ball: center, then one vertex per segment of its edge, one triangle per segment.
    const SDL_FRect cell = board.cell_rect(game.column, game.row);
    const SDL_FPoint center{
        .x = cell.x + cell.w / 2,
        .y = cell.y + cell.h / 2,
    };
    const float radius = board.cell * kBallRatio;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    vertices.push_back({
        .position = center,
        .color = kBall,
    });
    for (int segment = 0; segment <= kBallSegments; ++segment) {
        const float angle = 2 * std::numbers::pi_v<float> * float(segment) / kBallSegments;
        vertices.push_back({
            .position =
                {
                    .x = center.x + radius * std::cos(angle),
                    .y = center.y + radius * std::sin(angle),
                },
            .color = kBall,
        });
        if (segment > 0) {
            indices.insert(indices.end(), {0, segment, segment + 1});
        }
    }
    SDL_RenderGeometry(&renderer, nullptr, vertices.data(), int(vertices.size()), indices.data(), int(indices.size()));
}

}   // namespace host_loop

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    using namespace host_loop;

    // Nothing to check without a layout.
    for (int index = 1; index < argc; ++index) {
        if (argv[index] == std::string("--check")) {
            return EXIT_SUCCESS;
        }
    }

    // Window and renderer of the game.
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init: " << SDL_GetError() << std::endl;
        return EXIT_FAILURE;
    }
    SDL_Window* window = SDL_CreateWindow("Ball on a grid", kWindowWidth, kWindowHeight, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!renderer) {
        std::cerr << "SDL window: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return EXIT_FAILURE;
    }
    SDL_SetRenderVSync(renderer, 1);

    Game game;
    bool running = true;
    while (running) {
        // Events: arrow keys, clicks on the cells, closing of the window.
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
                case SDL_EVENT_QUIT:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    running = false;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    game.key(event.key.key);
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (event.button.button == SDL_BUTTON_LEFT) {
                        if (const auto cell = window_board(*window).cell_at(event.button.x, event.button.y)) {
                            game.place(cell->x, cell->y);
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        // Drawing in the coordinates of the window: scaled to the pixels on a dense display.
        int window_width = 0;
        int pixel_width = 0;
        SDL_GetWindowSize(window, &window_width, nullptr);
        SDL_GetWindowSizeInPixels(window, &pixel_width, nullptr);
        const float pixel_scale = window_width > 0 ? float(pixel_width) / float(window_width) : 1.0f;
        SDL_SetRenderScale(renderer, pixel_scale, pixel_scale);
        SDL_SetRenderDrawColor(renderer, kBackground.r, kBackground.g, kBackground.b, kBackground.a);
        SDL_RenderClear(renderer);
        draw_board(*renderer, window_board(*window), game);

        SDL_RenderPresent(renderer);
    }

    // Shutdown in the reverse order.
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return EXIT_SUCCESS;
}
