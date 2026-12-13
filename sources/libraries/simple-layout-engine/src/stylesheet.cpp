#include <sle/internal/stylesheet.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <algorithm>
#include <cctype>
#include <set>

namespace sle {

namespace {

// --------------------------------------------------------------------------
void error(std::vector<Diagnostic>& diagnostics, const ast::Pos& pos, std::string message)
{
    diagnostics.push_back({Diagnostic::Severity::Error, pos.file, pos.line, pos.column, std::move(message)});
}

// --------------------------------------------------------------------------
const ast::Style* find_in(const StyleSheet::Table& table, const std::string& name)
{
    const auto it = table.find(name);
    if (it == table.end()) {
        return nullptr;
    }

    return &it->second;
}

}   // namespace

// --------------------------------------------------------------------------
bool StyleSheet::is_type_style(const std::string& name)
{
    return !name.empty() && std::isupper(static_cast<unsigned char>(name.front()));
}

// --------------------------------------------------------------------------
bool StyleSheet::add(const ast::Style& style, std::vector<Diagnostic>& diagnostics)
{
    // A name already defined is an error; the first definition stays.
    auto& table = is_type_style(style.name) ? typed_ : named_;
    const auto [it, inserted] = table.emplace(style.name, style);
    if (!inserted) {
        error(diagnostics, style.pos, fmt::format("style '{}' already defined at {}", style.name, it->second.pos.to_string()));
    }

    return inserted;
}

// --------------------------------------------------------------------------
const ast::Style* StyleSheet::find(const std::string& name) const
{
    return find_in(named_, name);
}

// --------------------------------------------------------------------------
const ast::Style* StyleSheet::find_type(const std::string& type) const
{
    return find_in(typed_, type);
}

// --------------------------------------------------------------------------
bool StyleSheet::check_cycles(std::vector<Diagnostic>& diagnostics) const
{
    bool ok = true;
    std::unordered_set<std::string> done;
    std::vector<std::string> stack;   // styles being visited, from the first one

    // Depth-first visit of the styles used by `name`: a used style already on the stack closes a loop.
    const auto visit = [&](const std::string& name, const auto& self) -> void {
        stack.push_back(name);
        for_each_use(named_.at(name), [&](const ast::Use& use) {
            for_each_style(use, [&](const std::string& used, const ast::Pos& pos) {
                if (const auto loop_start = std::ranges::find(stack, used); loop_start != stack.end()) {
                    const std::vector<std::string> loop(loop_start, stack.end());
                    error(diagnostics, pos, fmt::format("circular use of styles: {} -> {}", fmt::join(loop, " -> "), used));
                    ok = false;
                }
                else if (named_.contains(used) && !done.contains(used)) {
                    self(used, self);
                }
            });
        });
        stack.pop_back();
        done.insert(name);
    };

    // Styles visited in the order of their names: diagnostics independent of that of the table.
    std::set<std::string, std::less<>> names;
    for (const auto& [name, style] : named_) {
        names.insert(name);
    }
    for (const auto& name : names) {
        if (!done.contains(name)) {
            visit(name, visit);
        }
    }

    return ok;
}

// --------------------------------------------------------------------------
bool StyleSheet::check_used(const ast::Use& use, const std::string& type, const bool in_state, const CheckValue& check,
                            std::vector<Diagnostic>& diagnostics, const TypeRegistry& types) const
{
    std::unordered_set<std::string> seen;   // a style reached twice is checked once

    return check_used(use, use.pos, type, "", in_state, seen, check, diagnostics, types);
}

// --------------------------------------------------------------------------
bool StyleSheet::check_used(const ast::Use& use, const ast::Pos& origin, const std::string& type, const std::string& chain,
                            const bool in_state, std::unordered_set<std::string>& seen, const CheckValue& check,
                            std::vector<Diagnostic>& diagnostics, const TypeRegistry& types) const
{
    bool ok = true;
    for_each_style(use, [&](const std::string& name, const ast::Pos&) {
        // Unknown style (reported where `use` is written), or already checked.
        const ast::Style* style = find(name);
        if (!style || !seen.insert(name).second) {
            return;
        }

        const std::string path = chain.empty() ? name : fmt::format("{} -> {}", chain, name);

        // State block of the style: neither in another state block nor in a type without states; its
        // properties and its styles checked as in the state.
        const auto check_state_block = [&](const ast::StateBlock& block) {
            if (in_state) {
                error(diagnostics, origin, fmt::format("style '{}' has a state block: not allowed in a state block", path));
                ok = false;
                return;
            }
            if (has_no_states(type, types)) {
                error(diagnostics, block.pos,
                      fmt::format("state block of style '{}' not allowed in {} ({})", path, type, origin.to_string()));
                ok = false;
                return;
            }
            if (!allows_state(type, block.state)) {
                error(diagnostics, block.pos,
                      fmt::format("state :{} of style '{}' not allowed in {}: only in {} ({})", state_name(block.state), path, type,
                                  state_types(block.state), origin.to_string()));
                ok = false;
                return;
            }

            for (const auto& nested : block.items) {
                if (const auto* prop = std::get_if<ast::Property>(&nested)) {
                    ok = check_property(*prop, path, origin, type, check, diagnostics, types) && ok;
                }
                else {
                    std::unordered_set<std::string> seen_in_state;
                    const auto& nested_use = std::get<ast::Use>(nested);
                    ok = check_used(nested_use, origin, type, path, true, seen_in_state, check, diagnostics, types) && ok;
                }
            }
        };

        // Each item of the style: nested styles, properties and state blocks.
        for (const auto& item : style->body) {
            std::visit(
                Overloaded{
                    [&](const ast::Use& nested) {
                        ok = check_used(nested, origin, type, path, in_state, seen, check, diagnostics, types) && ok;
                    },
                    [&](const ast::Property& prop) { ok = check_property(prop, path, origin, type, check, diagnostics, types) && ok; },
                    check_state_block,
                },
                item);
        }
    });

    return ok;
}

// --------------------------------------------------------------------------
bool StyleSheet::check_property(const ast::Property& prop, const std::string& path, const ast::Pos& origin, const std::string& type,
                                const CheckValue& check, std::vector<Diagnostic>& diagnostics, const TypeRegistry& types)
{
    // Property that the type does not accept.
    const auto spec = property_spec(type, prop.name, types);
    if (!spec) {
        error(diagnostics, prop.pos,
              fmt::format("property {} of style '{}' not applicable to {} ({})", prop.name, path, type, origin.to_string()));
        return false;
    }

    return !check || check(prop, *spec);
}

}   // namespace sle
