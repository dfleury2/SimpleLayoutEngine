#include "interaction.hpp"

#include <fmt/format.h>

#include <imgui.h>
#include <imgui_internal.h>   // ItemAdd, ItemHoverable: items without behavior

#include <algorithm>
#include <cstdio>
#include <vector>

namespace player {

// --------------------------------------------------------------------------
std::string format_call(const sle::EventHandler& handler, const std::optional<nlohmann::json>& value)
{
    std::string out = handler.action + "(";
    for (std::size_t i = 0; i < handler.args.size(); ++i) {
        if (i > 0)
            out += ", ";
        const bool is_value = std::find(handler.value_args.begin(), handler.value_args.end(), i) != handler.value_args.end();
        const bool computed = std::find(handler.computed_args.begin(), handler.computed_args.end(), i) != handler.computed_args.end();
        if (is_value) {
            out += value ? value->dump() : "$value";
        }
        else if (computed) {
            out += "(… $value …)";
        }
        else
            out += handler.args[i].dump();
    }
    return out + ")";
}

// --------------------------------------------------------------------------
void print_handlers(std::span<const sle::LayoutBox> boxes)
{
    std::size_t count = 0;
    for (const auto& b : boxes)
        count += b.handlers.size();
    if (count == 0) {
        std::printf("no event handler\n");
        std::fflush(stdout);
        return;
    }
    std::printf("%s\n", fmt::format("{} event handler(s):", count).c_str());
    for (const auto& b : boxes)
        for (const auto& h : b.handlers)
            std::printf("%s\n", fmt::format("  {}: on {} → {}   ({})", b.path, h.event, format_call(h, std::nullopt), h.source).c_str());
    std::fflush(stdout);
}

// --------------------------------------------------------------------------
void submit_items(std::span<const sle::LayoutBox> boxes)
{
    std::vector<std::string> pushed;   // path segments in the ID stack of ImGui
    for (const auto& b : boxes) {
        std::vector<std::string> segments;
        for (std::size_t start = 0; start <= b.path.size();) {
            const std::size_t slash = std::min(b.path.find('/', start), b.path.size());
            segments.push_back(b.path.substr(start, slash - start));
            start = slash + 1;
        }
        const std::string leaf = segments.back();
        segments.pop_back();
        std::size_t common = 0;
        while (common < pushed.size() && common < segments.size() && pushed[common] == segments[common])
            ++common;
        for (; pushed.size() > common; pushed.pop_back())
            ImGui::PopID();
        for (std::size_t i = common; i < segments.size(); ++i) {
            ImGui::PushID(segments[i].c_str());
            pushed.push_back(segments[i]);
        }
        // Overlap allowed: a child, declared after its parent, takes the hover.
        const ImRect bb({b.rect.x, b.rect.y}, {b.rect.right(), b.rect.bottom()});
        const ImGuiID id = ImGui::GetID(leaf.c_str());
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::ItemAdd(bb, id, nullptr, ImGuiItemFlags_NoNav))
            ImGui::ItemHoverable(bb, id, ImGui::GetCurrentContext()->LastItemData.ItemFlags);
    }
    for (; !pushed.empty(); pushed.pop_back())
        ImGui::PopID();
}

}   // namespace player
