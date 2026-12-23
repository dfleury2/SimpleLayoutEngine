// Undone and redone changes of the editor (history.hpp).
#include <history.hpp>

#include <doctest/doctest.h>

#include <string>

using editor::History;

namespace {

// --------------------------------------------------------------------------
void push(History& history, const std::string& before, const std::string& after, const std::string& label, const std::string& path = "a")
{
    history.push({
        .files =
            {
                {
                    .path = path,
                    .before = before,
                    .after = after,
                },
            },
        .label = label,
        .before = {},
        .after = {},
    });
}

}   // namespace

// --------------------------------------------------------------------------
TEST_CASE("History: undo, redo, a new change forgets the undone ones")
{
    History history;
    CHECK_FALSE(history.can_undo());
    CHECK_FALSE(history.can_redo());
    CHECK_EQ(history.undo_label(), "");

    push(history, "0", "1", "width");
    push(history, "1", "2", "gap");
    CHECK_EQ(history.undo_label(), "gap");
    CHECK_EQ(history.undo().files[0].before, "1");
    CHECK_EQ(history.redo_label(), "gap");
    CHECK_EQ(history.undo().files[0].before, "0");
    CHECK_FALSE(history.can_undo());
    CHECK_EQ(history.redo().files[0].after, "1");

    push(history, "1", "3", "color");
    CHECK_FALSE(history.can_redo());
    CHECK_EQ(history.undo().files[0].before, "1");
}

// --------------------------------------------------------------------------
TEST_CASE("History: changes of a drag undone at once, up to seal()")
{
    History history;
    push(history, "0", "1", "width");
    push(history, "1", "2", "width");
    push(history, "2", "3", "width");
    history.seal();
    push(history, "3", "4", "width");
    CHECK_EQ(history.undo().files[0].before, "3");
    CHECK_EQ(history.undo().files[0].before, "0");
    CHECK_FALSE(history.can_undo());

    // Not merged with another file, nor after an undo.
    CHECK_EQ(history.redo().files[0].after, "3");
    push(history, "3", "5", "width");
    push(history, "x", "y", "width", "b");
    CHECK_EQ(history.undo().files[0].path, "b");
    CHECK_EQ(history.undo().files[0].before, "3");
}

// --------------------------------------------------------------------------
TEST_CASE("History: a change of several files is not merged")
{
    const auto file = [](const std::string& path) {
        return editor::TextChange{
            .path = path,
            .before = "0",
            .after = "1",
        };
    };
    History history;
    for (int count = 0; count < 2; ++count) {
        history.push({
            .files = {file("a"), file("b")},
            .label = "move",
            .before = {},
            .after = {},
        });
    }
    CHECK_EQ(history.undo().files.size(), 2);
    CHECK(history.can_undo());
}
