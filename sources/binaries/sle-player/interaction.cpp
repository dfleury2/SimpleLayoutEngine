#include "interaction.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cstdio>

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

}   // namespace player
