#include "history.hpp"

#include <utility>

namespace editor {

// --------------------------------------------------------------------------
void History::push(Change change)
{
    changes_.resize(done_);

    // Continuation of the last change.
    if (!sealed_ && done_ > 0) {
        Change& last = changes_.back();
        const bool single = last.files.size() == 1 && change.files.size() == 1;
        if (single && last.files.front().path == change.files.front().path && last.label == change.label) {
            last.files.front().after = std::move(change.files.front().after);
            last.after = std::move(change.after);
            return;
        }
    }

    changes_.push_back(std::move(change));
    ++done_;
    sealed_ = false;
}

// --------------------------------------------------------------------------
const Change& History::undo()
{
    seal();
    --done_;

    return changes_[done_];
}

// --------------------------------------------------------------------------
const Change& History::redo()
{
    seal();
    ++done_;

    return changes_[done_ - 1];
}

}   // namespace editor
