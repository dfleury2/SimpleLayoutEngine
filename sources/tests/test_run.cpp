// Engine::run and sle::run: errors before the window is opened, then complete loop with the SDL3 backend and the
// "dummy" video driver of SDL (screenless): injected click, action, modified data, quit(), two windows.
#include "recording_log.hpp"

#include <sle/engine.hpp>
#include <sle/painter_svg.hpp>

#include <doctest/doctest.h>
#include <imgui.h>

#ifdef SIMPLE_LAYOUT_TEST_SDL3
#include <SDL3/SDL.h>
#endif

#include <cstdlib>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace sle;

// --------------------------------------------------------------------------
TEST_CASE("Engine::run: no backend, then no layout")
{
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    CHECK_EQ(engine.run(), EXIT_FAILURE);
    CHECK_EQ(log->take_text(), "error: no backend: call Engine::backend() before Engine::run()\n");

    engine.backend(Backend::SDL3);
    CHECK_EQ(engine.run(), EXIT_FAILURE);
    CHECK_NE(log->take_text().find("error: no layout loaded"), std::string::npos);
    CHECK_EQ(ImGui::GetCurrentContext(), nullptr);
}

// --------------------------------------------------------------------------
TEST_CASE("sle::run: checks of every engine before any window, engine given twice")
{
    const auto log_a = std::make_shared<test::RecordingLog>();
    const auto log_b = std::make_shared<test::RecordingLog>();
    Engine a({}, log_a);
    Engine b({}, log_b);
    a.backend(Backend::SDL3);
    REQUIRE(a.load_text("Column #main { }"));
    const EngineRun none[] = {{a, {}}, {b, {}}};
    CHECK_EQ(run(none), EXIT_FAILURE);
    CHECK_EQ(log_a->take_text(), "");
    CHECK_NE(log_b->take_text().find("no backend"), std::string::npos);

    const EngineRun twice[] = {{a, {}}, {a, {}}};
    CHECK_EQ(run(twice), EXIT_FAILURE);
    CHECK_NE(log_a->take_text().find("twice"), std::string::npos);
    CHECK_EQ(ImGui::GetCurrentContext(), nullptr);
}

// --------------------------------------------------------------------------
TEST_CASE("Engine::show: default root of draw, unknown node, reload")
{
    const auto root = [](Engine& engine) {
        std::ostringstream out;
        SvgPainter painter(out, {100, 100}, {});
        engine.draw({}, {0, 0, 100, 100}, {}, painter);
        return engine.boxes().empty() ? std::string() : engine.boxes().front().path;
    };
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    CHECK_FALSE(engine.show("main"));   // nothing loaded

    REQUIRE(engine.load_text("Column #main { }\nColumn #other { }"));
    CHECK(root(engine).empty());   // two possible roots
    log->take();
    CHECK(engine.show("other"));
    CHECK_NE(root(engine).find("other"), std::string::npos);
    CHECK_EQ(log->take_text(), "");

    // Unknown node: error, screen unchanged.
    CHECK_FALSE(engine.show("nowhere"));
    CHECK_EQ(log->take_text(), "error: show: node #nowhere not found\n");
    CHECK_NE(root(engine).find("other"), std::string::npos);

    // Reload: screen kept if it still exists, even after a failure, otherwise root of the layout.
    CHECK_FALSE(engine.load_text("Column #main {"));
    CHECK_NE(log->take_text(), "");
    CHECK_NE(root(engine).find("other"), std::string::npos);
    REQUIRE(engine.load_text("Column #main { }\nColumn #other { }"));
    CHECK_EQ(log->take_text(), "");
    CHECK_NE(root(engine).find("other"), std::string::npos);
    REQUIRE(engine.load_text("Column #main { }"));
    CHECK_EQ(log->take_text(), "text: warning: node #other shown before the reload not found: back to the default root\n");
    CHECK_NE(root(engine).find("main"), std::string::npos);

    // Referenced node, then back to the root of the layout.
    REQUIRE(engine.load_text("Column #main { Column #part; }\nColumn #part { }"));
    CHECK(engine.show("part"));
    CHECK_EQ(root(engine).find("main"), std::string::npos);
    CHECK(engine.show(""));
    CHECK_NE(root(engine).find("main"), std::string::npos);
}

#ifdef SIMPLE_LAYOUT_TEST_SDL3

namespace {

// --------------------------------------------------------------------------
// Click at the center of the window, then safety close after 2 s: one step per call of the SDL timer, run in
// the main thread. Window clicked: the one titled `title`, otherwise the first one; `wait`: calls skipped before
// the first step, to let all the windows draw their first frames (a window opened after another one makes it
// leave the mouse, which ImGui applies on its next frame). `seen`: identifiers of the windows titled `watch`.
// --------------------------------------------------------------------------
struct Script
{
    int step = 0;
    int wait = 0;
    std::string title;
    std::string watch;
    std::set<SDL_WindowID> seen;

    static Uint32 SDLCALL tick(void* user, SDL_TimerID, Uint32 interval)
    {
        SDL_RunOnMainThread(&Script::next, user, true);
        return interval;
    }

    static void SDLCALL next(void* user)
    {
        auto& script = *static_cast<Script*>(user);
        int count = 0;
        SDL_Window** windows = SDL_GetWindows(&count);
        SDL_WindowID window = 0;
        for (int i = 0; i < count; ++i) {
            if (window == 0 && (script.title.empty() || script.title == SDL_GetWindowTitle(windows[i]))) {
                window = SDL_GetWindowID(windows[i]);
            }
            if (!script.watch.empty() && script.watch == SDL_GetWindowTitle(windows[i])) {
                script.seen.insert(SDL_GetWindowID(windows[i]));
            }
        }
        SDL_free(windows);
        if (script.wait > 0) {
            --script.wait;
            return;
        }
        if (window == 0) {
            return;
        }
        SDL_Event e{};
        switch (script.step++) {
            case 0:
                e.type = SDL_EVENT_MOUSE_MOTION;
                e.motion.windowID = window;
                e.motion.x = 100;
                e.motion.y = 50;
                SDL_PushEvent(&e);
                break;
            case 1:
            case 2:
                e.type = script.step == 2 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                e.button.windowID = window;
                e.button.button = SDL_BUTTON_LEFT;
                e.button.x = 100;
                e.button.y = 50;
                SDL_PushEvent(&e);
                break;
            case 20:
                e.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&e);
                break;
            default:
                break;
        }
    }
};

// --------------------------------------------------------------------------
// Screenless SDL for the duration of a test.
// --------------------------------------------------------------------------
struct DummySdl
{
    DummySdl()
    {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        REQUIRE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS));
    }
    ~DummySdl() { SDL_Quit(); }
};

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("Engine::run: SDL3 window, click, data changed by the action, quit, twice")
{
    const DummySdl sdl;
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    engine.backend(Backend::SDL3, {.title = "test", .width = 200, .height = 100});

    // Two possible roots: run() draws the first one.
    nlohmann::json data{{"count", 0}};
    engine.on("add", [&](int n) {
        data["count"] = data["count"].get<int>() + n;
        engine.quit();
    });
    REQUIRE(engine.load_text("Column #main { Button { grow: 1; text: \"{count}\"; on click: add(2); } }\n"
                             "Column #other { Label { text: \"b\"; } }"));

    for (int i = 1; i <= 2; ++i) {
        Script script;
        const SDL_TimerID timer = SDL_AddTimer(100, &Script::tick, &script);
        CHECK_EQ(engine.run(data), EXIT_SUCCESS);
        SDL_RemoveTimer(timer);
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        CHECK_EQ(data["count"], 2 * i);
        CHECK_NE(engine.boxes().front().path.find("main"), std::string::npos);
        CHECK_EQ(log->take_text(), "");
        CHECK_EQ(ImGui::GetCurrentContext(), nullptr);
    }
}

// --------------------------------------------------------------------------
TEST_CASE("Engine::run_loop: fullscreen SDL3 window, of the size of the screen")
{
    const DummySdl sdl;
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    REQUIRE_NE(mode, nullptr);

    Engine engine;
    engine.backend(Backend::SDL3, {.title = "test", .width = 200, .height = 100, .fullscreen = true});
    REQUIRE(engine.load_text("Column #main { }"));

    // A few frames: the size of the window may only be known after the first one.
    int frame_count = 0;
    ImVec2 size;
    const int result = engine.run_loop([&](const float scale) {
        engine.frame({}, {}, {.draw = {.scale = scale}});
        size = ImGui::GetIO().DisplaySize;
        if (++frame_count == 5) {
            engine.quit();
        }
    });

    CHECK_EQ(result, EXIT_SUCCESS);
    CHECK_EQ(static_cast<int>(size.x), mode->w);
    CHECK_EQ(static_cast<int>(size.y), mode->h);
}

// --------------------------------------------------------------------------
TEST_CASE("sle::run: two engines in two SDL3 windows, shared data, quit of the other engine")
{
    const DummySdl sdl;
    nlohmann::json data{{"count", 0}};
    const auto log = std::make_shared<test::RecordingLog>();   // shared by the two engines
    Engine a({}, log);
    Engine b({}, log);
    a.backend(Backend::SDL3, {.title = "a", .width = 200, .height = 100});
    b.backend(Backend::SDL3, {.title = "b", .width = 200, .height = 100, .x = 300, .y = 0});
    a.on("add", [&](int n) {
        data["count"] = data["count"].get<int>() + n;
        b.quit();
    });
    b.on("never", [] {});
    REQUIRE(a.load_text("Column #a { Button { grow: 1; text: \"{$count}\"; on click: add(2); } }"));
    REQUIRE(b.load_text("Column #b { Label { text: \"{$count}\"; } Button { text: \"x\"; on click: never(); } }"));

    // The window of b is closed by the action of a, that of a stays open until the safety close.
    Script script;
    script.title = "a";
    script.wait = 5;
    const SDL_TimerID timer = SDL_AddTimer(100, &Script::tick, &script);
    const EngineRun engines[] = {{a, data}, {b, data}};
    CHECK_EQ(run(engines), EXIT_SUCCESS);
    SDL_RemoveTimer(timer);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    CHECK_EQ(data["count"], 2);
    CHECK_GE(script.step, 20);
    REQUIRE_FALSE(a.boxes().empty());
    REQUIRE_FALSE(b.boxes().empty());
    CHECK_EQ(log->take_text(), "");
    CHECK_EQ(ImGui::GetCurrentContext(), nullptr);
}

// --------------------------------------------------------------------------
TEST_CASE("sle::run: reopen opens again the window closed by quit, in the same frame or later")
{
    const DummySdl sdl;
    const auto log = std::make_shared<test::RecordingLog>();   // shared by the two engines
    Engine a({}, log);
    Engine b({}, log);
    a.backend(Backend::SDL3, {.title = "a", .width = 200, .height = 100});
    b.backend(Backend::SDL3, {.title = "b", .width = 200, .height = 100, .x = 300, .y = 0});
    int clicks = 0;
    a.on("cycle", [&] {
        ++clicks;
        b.reopen();   // open: no effect
        b.quit();
        b.reopen();   // after quit: a new window
    });
    REQUIRE(a.load_text("Column #a { Button { grow: 1; text: \"a\"; on click: cycle(); } }"));
    REQUIRE(b.load_text("Column #b { Label { text: \"b\"; } }"));

    Script script;
    script.title = "a";
    script.watch = "b";
    script.wait = 5;
    const SDL_TimerID timer = SDL_AddTimer(100, &Script::tick, &script);
    const EngineRun engines[] = {{a, {}}, {b, {}}};
    CHECK_EQ(run(engines), EXIT_SUCCESS);
    SDL_RemoveTimer(timer);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    CHECK_EQ(clicks, 1);
    CHECK_EQ(script.seen.size(), 2);
    CHECK_EQ(log->take_text(), "");
    CHECK_EQ(ImGui::GetCurrentContext(), nullptr);
}

// --------------------------------------------------------------------------
TEST_CASE("Engine::run: show changes the screen from an action")
{
    const DummySdl sdl;
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    engine.backend(Backend::SDL3, {.title = "test", .width = 200, .height = 100});
    bool unknown = true;
    engine.on("go", [&] {
        unknown = engine.show("nowhere");   // rejected, no effect on the screen
        CHECK_EQ(log->take_text(), "error: show: node #nowhere not found\n");
        engine.show("other");
    });
    REQUIRE(engine.load_text("Column #main { Button { grow: 1; text: \"a\"; on click: go(); } }\n"
                             "Column #other { Label { text: \"b\"; } }"));

    // The first screen is clicked; the window stays open until the safety close.
    Script script;
    const SDL_TimerID timer = SDL_AddTimer(50, &Script::tick, &script);
    CHECK_EQ(engine.run(), EXIT_SUCCESS);
    SDL_RemoveTimer(timer);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    CHECK_FALSE(unknown);
    REQUIRE_FALSE(engine.boxes().empty());
    CHECK_NE(engine.boxes().front().path.find("other"), std::string::npos);
    CHECK_EQ(log->take_text(), "");
}

// --------------------------------------------------------------------------
TEST_CASE("WindowOptions::can_close: the window stays open when it is refused")
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    Engine engine;
    REQUIRE(engine.load_text("Column #main { }"));
    int asked = 0;
    WindowOptions window;
    window.can_close = [&asked] { return ++asked == 2; };
    engine.backend(Backend::SDL3, window);

    // Closed by the user at the frames 1 and 4; the second request is accepted.
    int frames = 0;
    CHECK_EQ(engine.run_loop([&](float) {
        ++frames;
        if (frames == 1 || frames == 4) {
            SDL_Event event{};
            event.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&event);
        }
        if (frames > 20) {
            engine.quit();
        }
    }),
             EXIT_SUCCESS);
    CHECK_EQ(asked, 2);
    CHECK_EQ(frames, 4);
}

// --------------------------------------------------------------------------
TEST_CASE("Engine::run_loop: frames drawn by the host, function key, reload, quit")
{
    const DummySdl sdl;
    const auto log = std::make_shared<test::RecordingLog>();
    Engine engine({}, log);
    int frames = 0;
    int reloads = 0;
    const auto on_frame = [&](float scale) {
        ++frames;
        FrameOptions options;
        options.draw.scale = scale;
        // Key sent to ImGui on the first frame, read on the next one.
        if (frames == 1) {
            ImGui::GetIO().AddKeyEvent(ImGuiKey_F5, true);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
            ++reloads;
            CHECK(engine.load_text("Column #other { Button { text: \"reloaded\"; } }"));
        }
        engine.frame("other", {}, options);
        if (frames == 5) {
            engine.quit();
        }
    };
    CHECK_EQ(engine.run_loop(on_frame), EXIT_FAILURE);   // no backend
    engine.backend(Backend::SDL3, {.title = "test", .width = 200, .height = 100});
    CHECK_EQ(engine.run_loop(on_frame), EXIT_FAILURE);   // no layout
    CHECK_EQ(frames, 0);
    CHECK_EQ(log->take().size(), 2);

    REQUIRE(engine.load_text("Column #main { Label { text: \"a\"; } }\nColumn #other { Label { text: \"b\"; } }"));
    CHECK_EQ(engine.run_loop(on_frame), EXIT_SUCCESS);
    CHECK_EQ(frames, 5);
    CHECK_EQ(reloads, 1);
    CHECK_NE(engine.boxes().front().path.find("other"), std::string::npos);
    CHECK_EQ(engine.boxes().back().type, "Button");   // Label before the reload
    CHECK_EQ(log->take_text(), "");
    CHECK_EQ(ImGui::GetCurrentContext(), nullptr);
}

// --------------------------------------------------------------------------
TEST_CASE("Engine::run: an exception from an action closes the window, host ImGui context restored")
{
    const DummySdl sdl;
    ImGuiContext* host = ImGui::CreateContext();
    {
        Engine engine;
        engine.backend(Backend::SDL3, {.title = "test", .width = 200, .height = 100});
        engine.on("fail", [] { throw std::runtime_error("action"); });
        REQUIRE(engine.load_text("Column #main { Button { grow: 1; text: \"x\"; on click: fail(); } }"));

        Script script;
        const SDL_TimerID timer = SDL_AddTimer(100, &Script::tick, &script);
        CHECK_THROWS_AS(engine.run(), std::runtime_error);
        SDL_RemoveTimer(timer);
        CHECK_EQ(ImGui::GetCurrentContext(), host);
    }
    ImGui::DestroyContext(host);
}

#endif
