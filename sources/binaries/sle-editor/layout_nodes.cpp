#include "layout_nodes.hpp"

#include <sle/internal/interaction.hpp>   // parse_pos

#include <algorithm>
#include <unordered_map>

namespace editor {

namespace {

// --------------------------------------------------------------------------
std::string parent_path(const std::string& path)
{
    const auto slash = path.rfind('/');

    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

}   // namespace

// --------------------------------------------------------------------------
LayoutNodes::LayoutNodes(const std::span<const sle::LayoutBox> boxes, const std::span<const SourceText> sources)
{
    // Nodes, their places computed once for all those written at the same position.
    std::unordered_map<std::string, std::optional<SourcePlace>> places;
    std::unordered_map<std::string, std::size_t> by_path;
    for (const auto& box : boxes) {
        const auto [place, added] = places.try_emplace(box.source);
        if (added) {
            const auto position = sle::parse_pos(box.source);
            const auto source = std::ranges::find(sources, position.file, &SourceText::name);
            if (source != sources.end() && position.line > 0) {
                place->second = SourcePlace{
                    .file = position.file,
                    .range = source->statement(source->offset(position.line, position.column)),
                };
            }
        }
        by_path.try_emplace(box.path, nodes_.size());
        nodes_.push_back({
            .box = box,
            .parent = std::nullopt,
            .children = {},
            .place = place->second,
        });
    }

    // Parent of each node: the closest drawn one on its path. A floating node (Dialog, Overlay) is drawn after the
    // others, but belongs to the node in which it is written.
    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        LayoutNode& node = nodes_[index];
        for (std::string path = parent_path(node.box.path); !path.empty() && !node.parent; path = parent_path(path)) {
            if (const auto found = by_path.find(path); found != by_path.end()) {
                node.parent = found->second;
            }
        }
        if (node.parent) {
            nodes_[*node.parent].children.push_back(index);
        }
        else {
            roots_.push_back(index);
        }
    }
}

// --------------------------------------------------------------------------
std::optional<std::size_t> LayoutNodes::find(const std::string& path) const
{
    const auto found = std::ranges::find(nodes_, path, [](const LayoutNode& node) { return node.box.path; });
    if (found == nodes_.end()) {
        return std::nullopt;
    }

    return static_cast<std::size_t>(found - nodes_.begin());
}

// --------------------------------------------------------------------------
std::optional<std::size_t> LayoutNodes::at_point(const sle::Vec2 point) const
{
    std::optional<std::size_t> topmost;
    std::optional<int> hidden_depth;   // depth of a Scroll that does not contain the point, while in its content
    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        const sle::LayoutBox& box = nodes_[index].box;

        // In the drawing order, the content of a Scroll is what follows it at a greater depth, up to a floating node,
        // which no Scroll clips.
        const bool floating = box.type == "Overlay" || box.type == "Dialog" || box.type == "ContextMenu";
        if (hidden_depth && box.depth > *hidden_depth && !floating) {
            continue;
        }
        hidden_depth.reset();

        if (box.rect.contains(point)) {
            topmost = index;
        }
        else if (box.type == "Scroll") {
            hidden_depth = box.depth;
        }
    }

    return topmost;
}

// --------------------------------------------------------------------------
std::optional<std::size_t> LayoutNodes::at_offset(const std::string& file, const std::size_t offset, const std::string& preferred) const
{
    std::optional<std::size_t> innermost;
    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        const auto& place = nodes_[index].place;
        if (!place || place->file != file || !place->range.contains(offset)) {
            continue;
        }

        // The statement that starts last is inside the others.
        const bool inner = !innermost || place->range.begin > nodes_[*innermost].place->range.begin;
        const bool same = innermost && place->range == nodes_[*innermost].place->range;
        if (inner || (same && nodes_[index].box.path == preferred)) {
            innermost = index;
        }
    }

    return innermost;
}

// --------------------------------------------------------------------------
std::string path_segment(const std::string& path)
{
    return path.substr(path.rfind('/') + 1);
}

}   // namespace editor
