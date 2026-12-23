#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace editor {

// --------------------------------------------------------------------------
// Change of the text of a file.
// --------------------------------------------------------------------------
struct TextChange
{
    std::filesystem::path path;
    std::string before;
    std::string after;
};

// --------------------------------------------------------------------------
// Node to select: by its path, or by the byte of its statement in the source `file`, if it is not empty: a node added or
// moved has a path only once it is drawn.
// --------------------------------------------------------------------------
struct NodeTarget
{
    std::string path;
    std::string file;
    std::size_t offset = 0;
};

// --------------------------------------------------------------------------
// Edit of one file or more, done and undone at once. `label`: what it is, shown to the user.
// --------------------------------------------------------------------------
struct Change
{
    std::vector<TextChange> files;
    std::string label;
    NodeTarget before;   // selected node
    NodeTarget after;
};

// --------------------------------------------------------------------------
// Changes that can be undone, of all the files together, in their order.
// --------------------------------------------------------------------------
class History
{
  public:
    // Adds a change after the last one done, and forgets those that were undone. A change of a single file with the
    // `label` and the file of the last one extends it, unless seal() was called in between: the drag of a value is undone at once.
    void push(Change change);

    // The next change is not merged with the last one.
    void seal() { sealed_ = true; }

    [[nodiscard]] bool can_undo() const { return done_ > 0; }
    [[nodiscard]] bool can_redo() const { return done_ < changes_.size(); }

    // Change to undo (its `before` is the text to set) or to do again (its `after`); can_undo() or can_redo() must be
    // true.
    const Change& undo();
    const Change& redo();

    // Label of the change that undo() or redo() would return, empty if none.
    [[nodiscard]] std::string undo_label() const { return can_undo() ? changes_[done_ - 1].label : std::string(); }
    [[nodiscard]] std::string redo_label() const { return can_redo() ? changes_[done_].label : std::string(); }

  private:
    std::vector<Change> changes_;
    std::size_t done_ = 0;   // the first ones are done, the others undone
    bool sealed_ = true;
};

}   // namespace editor
