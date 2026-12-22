// sle-example-host-loop-glfw: a host that has its own window, its own OpenGL drawing and its own event loop, like a
// GLFW game: a ball moved on a grid (host_loop_game.hpp). Arrow keys move the ball by one cell; a click on a cell puts
// it there; each move scores one point. Same game with SDL3: sle-example-host-loop-sdl3.
//
// The game takes its events from GLFW callbacks and draws with the fixed pipeline of OpenGL (context 3.0, which keeps
// it).
//
// SimpleLayout added with as few changes as possible (lines marked "SimpleLayout:"): the window of the game given to
// the engine (Engine::set_window), after the callbacks of the game: the engine installs its own and calls them in
// turn, the events of the game do not change. The layout is drawn after the game (Engine::render), the window
// released before it is destroyed. The logic stays in the game: the layout only shows its score, in a panel at the
// top right of the window.
//
// Layout: layouts/sle-example-host-loop.layout, embedded at build time (simple_layout_embed, kLayout).
#include <GLFW/glfw3.h>   // includes the OpenGL header of the platform

#include <sle/engine.hpp>   // SimpleLayout

#include "check.hpp"
#include "embedded/sle-example-host-loop.layout.hpp"
#include "host_loop_game.hpp"

#include <fmt/base.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace host_loop {

constexpr int kContextMajor = 3;   // OpenGL 3.0: fixed pipeline of the game, shaders of the layout
constexpr int kContextMinor = 0;

// --------------------------------------------------------------------------
// Board in the whole window, in the coordinates of the window (those of the cursor).
// --------------------------------------------------------------------------
Board window_board(GLFWwindow& window)
{
    int width = 0;
    int height = 0;
    glfwGetWindowSize(&window, &width, &height);

    return Board::fit(float(width), float(height));
}

// --------------------------------------------------------------------------
// Arrow keys of the game; the game is the user pointer of the window.
// --------------------------------------------------------------------------
void on_key(GLFWwindow* window, const int key, int /*scancode*/, const int action, int /*mods*/)
{
    if (action == GLFW_RELEASE) {
        return;
    }

    Game& game = *static_cast<Game*>(glfwGetWindowUserPointer(window));
    switch (key) {
        case GLFW_KEY_LEFT:
            game.move(-1, 0);
            break;
        case GLFW_KEY_RIGHT:
            game.move(1, 0);
            break;
        case GLFW_KEY_UP:
            game.move(0, -1);
            break;
        case GLFW_KEY_DOWN:
            game.move(0, 1);
            break;
        default:
            break;
    }
}

// --------------------------------------------------------------------------
// Click on a cell: the ball is put there.
// --------------------------------------------------------------------------
void on_mouse_button(GLFWwindow* window, const int button, const int action, int /*mods*/)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) {
        return;
    }

    Game& game = *static_cast<Game*>(glfwGetWindowUserPointer(window));
    double x = 0;
    double y = 0;
    glfwGetCursorPos(window, &x, &y);
    if (const auto cell = window_board(*window).cell_at(float(x), float(y))) {
        game.place(*cell);
    }
}

// --------------------------------------------------------------------------
// Grid in a checkerboard, then the ball as a disc, in the coordinates of the window.
// --------------------------------------------------------------------------
void draw_board(GLFWwindow& window, const Board& board, const Game& game)
{
    // Whole framebuffer, projection in the coordinates of the window (y downwards).
    int window_width = 0;
    int window_height = 0;
    int framebuffer_width = 0;
    int framebuffer_height = 0;
    glfwGetWindowSize(&window, &window_width, &window_height);
    glfwGetFramebufferSize(&window, &framebuffer_width, &framebuffer_height);
    glViewport(0, 0, framebuffer_width, framebuffer_height);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, window_width, window_height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // Background.
    glClearColor(kBackground.red, kBackground.green, kBackground.blue, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Cells, alternately light and dark.
    glBegin(GL_QUADS);
    for (int row = 0; row < kRows; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            const Color& color = (column + row) % 2 == 0 ? kLightCell : kDarkCell;
            const Area area = board.cell_area({
                .column = column,
                .row = row,
            });
            glColor3f(color.red, color.green, color.blue);
            glVertex2f(area.x, area.y);
            glVertex2f(area.x + area.width, area.y);
            glVertex2f(area.x + area.width, area.y + area.height);
            glVertex2f(area.x, area.y + area.height);
        }
    }
    glEnd();

    // Ball: a fan of triangles around its center.
    const Area cell = board.cell_area(game.ball);
    const float center_x = cell.x + cell.width / 2;
    const float center_y = cell.y + cell.height / 2;
    const float radius = board.cell * kBallRatio;
    glColor3f(kBall.red, kBall.green, kBall.blue);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(center_x, center_y);
    for (int segment = 0; segment <= kBallSegments; ++segment) {
        const float angle = 2 * std::numbers::pi_v<float> * float(segment) / kBallSegments;
        glVertex2f(center_x + radius * std::cos(angle), center_y + radius * std::sin(angle));
    }
    glEnd();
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

    // Window and OpenGL context of the game.
    if (!glfwInit()) {
        fmt::println(stderr, "glfwInit failed");
        return EXIT_FAILURE;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, kContextMajor);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, kContextMinor);
    GLFWwindow* window = glfwCreateWindow(kWindowWidth, kWindowHeight, "Ball on a grid (GLFW)", nullptr, nullptr);
    if (!window) {
        fmt::println(stderr, "glfwCreateWindow failed");
        glfwTerminate();
        return EXIT_FAILURE;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // Events of the game: GLFW callbacks, the game as user pointer.
    glfwSetWindowUserPointer(window, &game);
    glfwSetKeyCallback(window, on_key);
    glfwSetMouseButtonCallback(window, on_mouse_button);

    engine.set_window(*window);   // SimpleLayout: after the callbacks of the game
    engine.debug_tools(true);     // SimpleLayout: F1 shows the ID stack

    while (!glfwWindowShouldClose(window)) {
        // Events: through the callbacks.
        glfwPollEvents();

        // Drawing of the game.
        draw_board(*window, window_board(*window), game);

        engine.render({{"score", game.score}});   // SimpleLayout: the layout over the game

        glfwSwapBuffers(window);
    }

    // Shutdown in the reverse order.
    engine.release_window();   // SimpleLayout
    glfwDestroyWindow(window);
    glfwTerminate();
}
