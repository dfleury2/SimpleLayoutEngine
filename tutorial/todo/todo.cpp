// Tutorial: a to-do list.
//
// todo.layout draws the list from the data and calls the actions registered here. This file holds the
// tasks (TodoList), and the two values that belong to the window: the text being typed, and whether the
// confirmation is open. After each action, it gives the tasks to the layout again. The filter (all,
// active, done) is only in the layout.
//
// The layout is read from the sources (TODO_LAYOUT, set by CMake): edit it, start again, no rebuild.
// Backend chosen by --sdl (default) or --glfw.
#include <sle/engine.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"

// --------------------------------------------------------------------------
// Tasks, in the order chosen by the user. An index outside the list is ignored.
// --------------------------------------------------------------------------
class TodoList
{
  public:
    // Adds a task at the end. False if the text is empty or only made of spaces.
    bool add(const std::string& text);

    void set_done(int index, bool done);
    void remove(int index);
    void clear_done();

    // Moves a task by `offset` places: -1 up, 1 down.
    void move(int index, int offset);

    // Data drawn by the layout.
    [[nodiscard]] nlohmann::json data() const;

  private:
    struct Task
    {
        std::string text;
        bool done = false;
    };

    [[nodiscard]] bool contains(const int index) const { return index >= 0 && index < static_cast<int>(tasks_.size()); }

    std::vector<Task> tasks_;
};

// --------------------------------------------------------------------------
bool TodoList::add(const std::string& text)
{
    if (text.find_first_not_of(' ') == std::string::npos) {
        return false;
    }
    tasks_.push_back({.text = text});

    return true;
}

// --------------------------------------------------------------------------
void TodoList::set_done(const int index, const bool done)
{
    if (contains(index)) {
        tasks_[index].done = done;
    }
}

// --------------------------------------------------------------------------
void TodoList::remove(const int index)
{
    if (contains(index)) {
        tasks_.erase(tasks_.begin() + index);
    }
}

// --------------------------------------------------------------------------
void TodoList::clear_done()
{
    std::erase_if(tasks_, [](const Task& task) { return task.done; });
}

// --------------------------------------------------------------------------
void TodoList::move(const int index, const int offset)
{
    const int target = index + offset;
    if (contains(index) && contains(target)) {
        std::swap(tasks_[index], tasks_[target]);
    }
}

// --------------------------------------------------------------------------
nlohmann::json TodoList::data() const
{
    nlohmann::json tasks = nlohmann::json::array();
    for (const Task& task : tasks_) {
        tasks.push_back({
            {"text", task.text},
            {"done", task.done},
        });
    }

    const auto done_count = std::ranges::count_if(tasks_, &Task::done);

    return {
        {"tasks", tasks},
        {"done_count", done_count},
        {"active_count", static_cast<std::ptrdiff_t>(tasks_.size()) - done_count},
    };
}

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
    const bool is_sdl = (argc < 2 || argv[1] != std::string("--glfw"));

    // Light colors of the engine, for the controls on the light window of the layout.
    sle::Engine engine(sle::ThemeOptions::CreateTheme({}, sle::ColorMode::Light));
    engine.backend(is_sdl ? sle::Backend::SDL3 : sle::Backend::GLFW, {
                                                                         .title = "To do",
                                                                         .width = 440,
                                                                         .height = 520,
                                                                     });
    engine.debug_tools(true);   // F1: ID stack of ImGui

    // Font of the layout: Inter, regular and bold faces of the family `ui` (the default family).
    const std::filesystem::path fonts = TUTORIAL_FONT_DIR;
    const bool fonts_loaded = engine.load_font_file(fonts / "Inter-Regular.ttf", {.family = "ui"}) &&
                              engine.load_font_file(fonts / "Inter-Bold.ttf", {.family = "ui", .weight = sle::FontWeight::Bold});
    if (!fonts_loaded) {
        return EXIT_FAILURE;
    }

    // Tasks at start, one of them done: strict mode then knows the fields of a task.
    TodoList todo;
    todo.add("Read the tutorial");
    todo.add("Change a color in todo.layout");
    todo.add("Write a first layout");
    todo.set_done(0, true);

    // Data drawn by the layout: the tasks, and the values of the window.
    nlohmann::json data = todo.data();
    data["new_text"] = "";
    data["confirm_clear"] = false;

    // Text being typed: the host keeps it, so that it can empty it.
    engine.on("set_new_text", [&](const std::string& text) { data["new_text"] = text; });
    engine.on("add_task", [&] {
        if (todo.add(data["new_text"].get<std::string>())) {
            data["new_text"] = "";
            data.update(todo.data());
        }
    });

    // Actions on a task, by its index.
    engine.on("set_done", [&](const int index, const bool done) {
        todo.set_done(index, done);
        data.update(todo.data());
    });
    engine.on("move_task", [&](const int index, const int offset) {
        todo.move(index, offset);
        data.update(todo.data());
    });
    engine.on("remove_task", [&](const int index) {
        todo.remove(index);
        data.update(todo.data());
    });

    // Tasks that are done: confirmation, then removal.
    engine.on("set_confirm_clear", [&](const bool open) { data["confirm_clear"] = open; });
    engine.on("clear_done", [&] {
        todo.clear_done();
        data["confirm_clear"] = false;
        data.update(todo.data());
    });

    // Loading in strict mode: `data` shows the names that the layout may read.
    if (!engine.load_file(TODO_LAYOUT, data)) {
        return EXIT_FAILURE;
    }

    // ctest: one drawing to SVG, without a window (check-tutorial-todo).
    if (sle_example::check_requested(argc, argv)) {
        return sle_example::check(engine, data) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    return engine.run(data);
}
