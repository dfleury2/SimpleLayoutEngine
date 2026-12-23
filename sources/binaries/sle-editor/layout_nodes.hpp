#pragma once

#include "source_text.hpp"

#include <sle/geometry.hpp>
#include <sle/layout_box.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace editor {

// --------------------------------------------------------------------------
// Place of a node in the sources: file of SourceText::name, bytes of its statement.
// --------------------------------------------------------------------------
struct SourcePlace
{
    std::string file;
    TextRange range;

    bool operator==(const SourcePlace&) const = default;
};

// --------------------------------------------------------------------------
// Drawn node: its box, its place in the tree and in the sources. Several nodes have the same place: those of a `for`, and
// those of a component drawn several times.
// --------------------------------------------------------------------------
struct LayoutNode
{
    sle::LayoutBox box;
    std::optional<std::size_t> parent;   // index of the node that contains it, by its path
    std::vector<std::size_t> children;
    std::optional<SourcePlace> place;   // none if its file is not one of the sources
};

// --------------------------------------------------------------------------
// Drawn nodes, in the drawing order of the engine: the last one is above the others.
// --------------------------------------------------------------------------
class LayoutNodes
{
  public:
    LayoutNodes() = default;
    LayoutNodes(std::span<const sle::LayoutBox> boxes, std::span<const SourceText> sources);

    [[nodiscard]] const std::vector<LayoutNode>& all() const { return nodes_; }
    [[nodiscard]] const std::vector<std::size_t>& roots() const { return roots_; }

    [[nodiscard]] std::optional<std::size_t> find(const std::string& path) const;

    // Topmost node under a point; what a Scroll hides is not there.
    [[nodiscard]] std::optional<std::size_t> at_point(sle::Vec2 point) const;

    // Innermost node whose statement contains the byte `offset` of a file. Of several nodes with this place, `preferred`
    // (a path) if it is one of them, otherwise the first one.
    [[nodiscard]] std::optional<std::size_t> at_offset(const std::string& file, std::size_t offset, const std::string& preferred) const;

  private:
    std::vector<LayoutNode> nodes_;
    std::vector<std::size_t> roots_;
};

// --------------------------------------------------------------------------
// Last segment of the path of a node: "button0" for "main/row1/button0".
// --------------------------------------------------------------------------
std::string path_segment(const std::string& path);

}   // namespace editor
