// sle-example-host-loop-sdl3: a host that has its own window, its own renderer and its own event loop, like an SDL3
// game: a ball moved on a grid (host_loop_game.hpp). Arrow keys move the ball by one cell; a click on a cell puts it
// there; each move scores one point. Same game with GLFW: sle-example-host-loop-glfw.
//
// SimpleLayout added with as few changes as possible (lines marked "SimpleLayout:"): the window and the renderer of
// the game given to the engine (Engine::set_window), the events given to the engine (Engine::process), the layout
// drawn after the game (Engine::render), the window released before it is destroyed. The logic stays in the game: the
// layout only shows its score, in a panel at the top right of the window.
//
// Layout: layouts/sle-example-host-loop.layout, embedded at build time (simple_layout_embed, kLayout).
#include <SDL3/SDL.h>

#include <sle/engine.hpp>   // SimpleLayout

#include "check.hpp"
#include "embedded/sle-example-host-loop.layout.hpp"
#include "host_loop_game.hpp"

#include <fmt/base.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <vector>

namespace host_loop {

// --------------------------------------------------------------------------
// Arrow keys of the game.
// --------------------------------------------------------------------------
void key(Game& game, const SDL_Keycode keycode)
{
    switch (keycode) {
        case SDLK_LEFT:
            game.move(-1, 0);
            break;
        case SDLK_RIGHT:
            game.move(1, 0);
            break;
        case SDLK_UP:
            game.move(0, -1);
            break;
        case SDLK_DOWN:
            game.move(0, 1);
            break;
        default:
            break;
    }
}

// --------------------------------------------------------------------------
// Board in the whole window, in the coordinates of the window (those of the mouse events).
// --------------------------------------------------------------------------
Board window_board(SDL_Window& window)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(&window, &width, &height);

    return Board::fit(float(width), float(height));
}

// --------------------------------------------------------------------------
// Grid in a checkerboard, then the ball as a disc made of a fan of triangles.
// --------------------------------------------------------------------------
void draw_board(SDL_Renderer& renderer, const Board& board, const Game& game)
{
    // Cells, alternately light and dark.
    for (int row = 0; row < kRows; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            const Color& color = (column + row) % 2 == 0 ? kLightCell : kDarkCell;
            const Area area = board.cell_area({
                .column = column,
                .row = row,
            });
            const SDL_FRect rect{
                .x = area.x,
                .y = area.y,
                .w = area.width,
                .h = area.height,
            };
            SDL_SetRenderDrawColorFloat(&renderer, color.red, color.green, color.blue, 1.0f);
            SDL_RenderFillRect(&renderer, &rect);
        }
    }

    // Ball: center, then one vertex per segment of its edge, one triangle per segment.
    const Area cell = board.cell_area(game.ball);
    const SDL_FPoint center{
        .x = cell.x + cell.width / 2,
        .y = cell.y + cell.height / 2,
    };
    const SDL_FColor ball_color{
        .r = kBall.red,
        .g = kBall.green,
        .b = kBall.blue,
        .a = 1.0f,
    };
    const float radius = board.cell * kBallRatio;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    vertices.push_back({
        .position = center,
        .color = ball_color,
    });
    for (int segment = 0; segment <= kBallSegments; ++segment) {
        const float angle = 2 * std::numbers::pi_v<float> * float(segment) / kBallSegments;
        vertices.push_back({
            .position =
                {
                    .x = center.x + radius * std::cos(angle),
                    .y = center.y + radius * std::sin(angle),
                },
            .color = ball_color,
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

    Game game;

    // SimpleLayout: the engine and its layout, which reads the score of the game and calls its reset.
    sle::Engine engine;
    engine.on("reset", [&game] { game.reset(); });
    if (!engine.load_text(kLayout, {{"score", game.score}}, "sle-example-host-loop.layout")) {
        for (const auto& diagnostic : engine.diagnostics()) {
            fmt::println(stderr, "{}", diagnostic.to_string());
        }
        return EXIT_FAILURE;
    }
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, {{"score", game.score}}) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    // Window and renderer of the game.
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fmt::println(stderr, "SDL_Init: {}", SDL_GetError());
        return EXIT_FAILURE;
    }
    SDL_Window* window = SDL_CreateWindow("Ball on a grid (SDL3)", kWindowWidth, kWindowHeight, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!renderer) {
        fmt::println(stderr, "SDL window: {}", SDL_GetError());
        SDL_Quit();
        return EXIT_FAILURE;
    }
    SDL_SetRenderVSync(renderer, 1);

    engine.set_window(*window, *renderer);   // SimpleLayout
    engine.debug_tools(true);                // SimpleLayout: F1 shows the ID stack

    bool running = true;
    while (running) {
        // Events: arrow keys, clicks on the cells, closing of the window.
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            // SimpleLayout: the engine sees all the events and keeps those the layout takes.
            if (engine.process(event)) {
                continue;
            }
            switch (event.type) {
                case SDL_EVENT_QUIT:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    running = false;
                    break;
                case SDL_EVENT_KEY_DOWN:
                    key(game, event.key.key);
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (event.button.button == SDL_BUTTON_LEFT) {
                        if (const auto cell = window_board(*window).cell_at(event.button.x, event.button.y)) {
                            game.place(*cell);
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
        SDL_SetRenderDrawColorFloat(renderer, kBackground.red, kBackground.green, kBackground.blue, 1.0f);
        SDL_RenderClear(renderer);
        draw_board(*renderer, window_board(*window), game);

        engine.render({{"score", game.score}});   // SimpleLayout: the layout over the game

        SDL_RenderPresent(renderer);
    }

    // Shutdown in the reverse order.
    engine.release_window();   // SimpleLayout
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
