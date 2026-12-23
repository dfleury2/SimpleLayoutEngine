#pragma once

#include <string>

namespace sle {

// --------------------------------------------------------------------------
// State of a node, from the weakest to the strictest: the properties of :pressed win over those of :hover.
// Disabled excludes the other two: only its own properties are applied. Checked (the chosen Tab, the selected
// TreeItem, the Toggle or the MenuItem whose value is true) goes with the others, and is applied before them; Focus
// (the TextEdit being edited) is applied after Checked and before Hover, and is excluded by Disabled.
// --------------------------------------------------------------------------
enum class NodeState { None, Hover, Pressed, Disabled, Checked, Focus };

// --------------------------------------------------------------------------
// Node drawn as if it were in a state, for an editor: neither the data nor the interaction change. Hovered or pressed,
// the nodes that contain it are hovered too; checked, a Tab is the one shown by its Tabs.
// --------------------------------------------------------------------------
struct StatePreview
{
    std::string path;   // of the node; without effect if it is not drawn
    NodeState state = NodeState::None;
};

}   // namespace sle
