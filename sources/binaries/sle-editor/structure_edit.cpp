#include "structure_edit.hpp"

#include "property_edit.hpp"
#include "style_edit.hpp"

#include <sle/internal/parser.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>

namespace editor {

namespace {

constexpr std::string_view kBlanks = " \t\r\n";

using Members = std::vector<sle::ast::Member>;

// --------------------------------------------------------------------------
std::size_t offset_of(const SourceText& source, const sle::ast::Pos& position)
{
    return source.offset(position.line, position.column);
}

// --------------------------------------------------------------------------
// Calls `visit(block, index)` for each member of a block and of those inside it, the outer ones first.
// --------------------------------------------------------------------------
template <class Visit>
void for_each_member(const Members& block, Visit&& visit)
{
    for (std::size_t index = 0; index < block.size(); ++index) {
        visit(block, index);
        const sle::ast::Member& member = block[index];
        if (const auto* node = member.get<sle::ast::Node>()) {
            for_each_member(node->body, visit);
        }
        else if (const auto* loop = member.get<sle::ast::For>()) {
            for_each_member(loop->body, visit);
        }
        else if (const auto* condition = member.get<sle::ast::If>()) {
            for_each_member(condition->body, visit);
            for_each_member(condition->else_body, visit);
        }
    }
}

// --------------------------------------------------------------------------
// The same for all the blocks of a file: file-level nodes and components.
// --------------------------------------------------------------------------
template <class Visit>
void for_each_member(const sle::ast::Document& document, Visit&& visit)
{
    for (const auto& statement : document.statements) {
        if (const auto* node = std::get_if<sle::ast::Node>(&statement)) {
            for_each_member(node->body, visit);
        }
        else if (const auto* component = std::get_if<sle::ast::Component>(&statement)) {
            for_each_member(component->body, visit);
        }
    }
}

// --------------------------------------------------------------------------
// A node, or an `if` or a `for` that has some.
// --------------------------------------------------------------------------
bool has_nodes(const sle::ast::Member& member)
{
    const auto any = [](const Members& block) { return std::ranges::any_of(block, has_nodes); };
    if (const auto* loop = member.get<sle::ast::For>()) {
        return any(loop->body);
    }
    if (const auto* condition = member.get<sle::ast::If>()) {
        return any(condition->body) || any(condition->else_body);
    }

    return member.is<sle::ast::Node>() || member.is<sle::ast::NodeRef>();
}

// --------------------------------------------------------------------------
// Range of the identifier of a node, without its `#`.
// --------------------------------------------------------------------------
TextRange id_range(const SourceText& source, const sle::ast::Node& node)
{
    const std::size_t begin = source.text().find('#', offset_of(source, node.pos)) + 1;

    return {
        .begin = begin,
        .end = begin + node.id.size(),
    };
}

// --------------------------------------------------------------------------
// Adds to `names` the variables of the blocks between `block` and the searched member, those of the inner blocks last;
// false, with `names` unchanged, if it is not there.
// --------------------------------------------------------------------------
bool add_locals(const Members& block, const sle::ast::Member& searched, std::vector<std::string>& names)
{
    const std::size_t outer = names.size();
    for (const auto& member : block) {
        if (&member == &searched) {
            return true;
        }
        const std::size_t size = names.size();
        if (const auto* declaration = member.get<sle::ast::Declaration>()) {
            names.push_back(declaration->name);
        }
        else if (const auto* node = member.get<sle::ast::Node>()) {
            if (add_locals(node->body, searched, names)) {
                return true;
            }
        }
        else if (const auto* loop = member.get<sle::ast::For>()) {
            names.push_back(loop->variable);
            if (!loop->index.empty()) {
                names.push_back(loop->index);
            }
            if (add_locals(loop->body, searched, names)) {
                return true;
            }
            names.resize(size);
        }
        else if (const auto* condition = member.get<sle::ast::If>()) {
            if (add_locals(condition->body, searched, names) || add_locals(condition->else_body, searched, names)) {
                return true;
            }

            // An `if` has no scope: what it declares is seen after it.
            for (const Members* body : {&condition->body, &condition->else_body}) {
                for (const auto& inner : *body) {
                    if (const auto* declaration = inner.get<sle::ast::Declaration>()) {
                        names.push_back(declaration->name);
                    }
                }
            }
        }
    }
    names.resize(outer);

    return false;
}

}   // namespace

// --------------------------------------------------------------------------
std::vector<std::string> variables_of(const sle::ast::Expr& expression)
{
    std::vector<std::string> names;
    if (const auto* variable = expression.get<sle::ast::Var>()) {
        names.push_back(variable->name);
    }
    sle::ast::for_each_operand(expression, [&](const sle::ast::Expr& operand) {
        const std::vector<std::string> inner = variables_of(operand);
        names.insert(names.end(), inner.begin(), inner.end());
    });

    return names;
}

// --------------------------------------------------------------------------
TextRange member_range(const SourceText& source, const sle::ast::Member& member)
{
    const std::size_t begin = std::visit([&](const auto& statement) { return offset_of(source, statement.pos); }, member.variant);
    TextRange range = source.statement(begin);
    if (!member.is<sle::ast::If>()) {
        return range;
    }

    // Its `else`, after blanks and comments.
    constexpr std::string_view kElse = "else";
    const std::string& text = source.text();
    std::size_t next = text.find_first_not_of(kBlanks, range.end);
    while (next != std::string::npos) {
        if (text.compare(next, 2, "//") == 0) {
            next = text.find_first_not_of(kBlanks, std::min(text.find('\n', next), text.size()));
            continue;
        }
        const std::size_t after = next + kElse.size();
        const bool is_else = text.compare(next, kElse.size(), kElse) == 0 && after < text.size() &&
                             (text[after] == '{' || text[after] == '/' || kBlanks.find(text[after]) != std::string_view::npos);
        if (!is_else) {
            break;
        }
        range.end = source.statement(next).end;
        next = text.find_first_not_of(kBlanks, range.end);
    }

    return range;
}

// --------------------------------------------------------------------------
TextRange MemberPlace::range() const
{
    return member_range(*source.text, (*block)[index]);
}

// --------------------------------------------------------------------------
const ParsedSource* Structure::source(const std::string& file) const
{
    const auto found = std::ranges::find(sources_, file, [](const ParsedSource& candidate) { return candidate.text->name(); });

    return found != sources_.end() ? &*found : nullptr;
}

// --------------------------------------------------------------------------
const sle::ast::Node* Structure::node(const std::string& file, const std::size_t begin) const
{
    const ParsedSource* place = source(file);

    return place ? node_at(*place->tree, *place->text, begin) : nullptr;
}

// --------------------------------------------------------------------------
std::optional<Structure::Definition> Structure::definition(const std::string& id) const
{
    for (const ParsedSource& candidate : sources_) {
        for (const auto& statement : candidate.tree->statements) {
            const auto* node = std::get_if<sle::ast::Node>(&statement);
            if (node && node->id == id) {
                return Definition{
                    .source = candidate,
                    .node = node,
                };
            }
        }
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
std::optional<MemberPlace> Structure::member(const std::string& file, const std::size_t begin) const
{
    const sle::ast::Node* searched = node(file, begin);
    if (!searched) {
        return std::nullopt;
    }

    // At file level, it is the member of a block by its only reference.
    const auto apart = searched->id.empty() ? std::nullopt : definition(searched->id);
    const bool is_apart = apart && apart->node == searched;
    std::optional<MemberPlace> found;
    for (const ParsedSource& candidate : sources_) {
        for_each_member(*candidate.tree, [&](const Members& block, const std::size_t index) {
            const auto* reference = block[index].get<sle::ast::NodeRef>();
            const bool is_reference = is_apart && reference && reference->id == searched->id;
            if (is_reference || block[index].get<sle::ast::Node>() == searched) {
                found = MemberPlace{
                    .source = candidate,
                    .block = &block,
                    .index = index,
                };
            }
        });
    }

    return found;
}

// --------------------------------------------------------------------------
Fragment Structure::whole(const ParsedSource& source, const sle::ast::Node& node) const
{
    // References replaced by their definitions, in the text of the node.
    const SourceText& text = *source.text;
    std::vector<TextEdit> edits;
    for_each_member(node.body, [&](const Members& block, const std::size_t index) {
        const auto* reference = block[index].get<sle::ast::NodeRef>();
        const auto apart = reference ? definition(reference->id) : std::nullopt;
        if (!apart) {
            return;
        }
        const TextRange range = member_range(text, block[index]);
        edits.push_back({
            .range = range,
            .text = indented(whole(apart->source, *apart->node).text, indentation_at(text, range.begin), line_break_of(text)),
        });
    });

    // In the text with these edits, which are all after the start of the node.
    const std::size_t begin = offset_of(text, node.pos);
    const SourceText result(text.name(), edited(text.text(), std::move(edits)));

    return fragment_of(result, result.statement(begin));
}

// --------------------------------------------------------------------------
std::string Structure::copy(const std::string& file, const std::size_t begin) const
{
    const sle::ast::Node* copied = node(file, begin);

    return copied ? whole(*source(file), *copied).text : std::string();
}

// --------------------------------------------------------------------------
std::optional<Insertion> Structure::insertion(const Fragment& fragment, const ParsedSource& source, const sle::ast::Node& target,
                                              const Place place, std::string& file) const
{
    const std::size_t begin = offset_of(*source.text, target.pos);
    file = source.text->name();

    // In the block of the target, after what it has.
    if (place == Place::Inside) {
        if (target.body.empty()) {
            return insert_in_empty(*source.text, source.text->statement(begin), fragment);
        }
        return insert_after(*source.text, member_range(*source.text, target.body.back()), fragment);
    }

    // Beside its statement or its reference.
    const auto beside = member(file, begin);
    if (!beside) {
        return std::nullopt;
    }
    file = beside->source.text->name();

    return place == Place::Before ? insert_before(*beside->source.text, beside->range(), fragment) :
                                    insert_after(*beside->source.text, beside->range(), fragment);
}

// --------------------------------------------------------------------------
// Identifiers of the file-level nodes of `text` that the files already have, replaced by free ones: neither two siblings
// nor two file-level nodes with the same one.
// --------------------------------------------------------------------------
std::string Structure::with_free_ids(const std::string& text) const
{
    // Used ones.
    std::vector<std::string> used;
    for (const ParsedSource& candidate : sources_) {
        for (const auto& statement : candidate.tree->statements) {
            if (const auto* root = std::get_if<sle::ast::Node>(&statement)) {
                used.push_back(root->id);
            }
        }
        for_each_member(*candidate.tree, [&](const Members& block, const std::size_t index) {
            if (const auto* child = block[index].get<sle::ast::Node>()) {
                used.push_back(child->id);
            }
        });
    }

    // Those of the text.
    const SourceText pasted("pasted", text);
    sle::ast::Document document;
    std::vector<sle::Diagnostic> ignored;
    sle::parse_document(text, pasted.name(), document, ignored);
    std::vector<TextEdit> edits;
    for (const auto& statement : document.statements) {
        const auto* root = std::get_if<sle::ast::Node>(&statement);
        if (!root || root->id.empty()) {
            continue;
        }
        const std::string id = free_id(root->id, used);
        used.push_back(id);
        edits.push_back({
            .range = id_range(pasted, *root),
            .text = id,
        });
    }

    return edited(text, std::move(edits));
}

// --------------------------------------------------------------------------
StructureEdit Structure::insert(const std::string& text, const std::string& file, const std::size_t begin, const Place place) const
{
    const sle::ast::Node* target = node(file, begin);
    if (!target) {
        return {};
    }

    // Without what surrounds it: a pasted text may have blanks, and the line breaks of another system.
    std::string nodes = text;
    std::erase(nodes, '\r');
    const auto first = nodes.find_first_not_of(kBlanks);
    if (first == std::string::npos) {
        return {};
    }
    nodes = nodes.substr(first, nodes.find_last_not_of(kBlanks) + 1 - first);
    const Fragment fragment{
        .text = with_free_ids(nodes),
        .statement = 0,
    };

    std::string edited_file;
    const auto added = insertion(fragment, *source(file), *target, place, edited_file);
    if (!added) {
        return {};
    }

    return {
        .edits =
            {
                {
                    .file = edited_file,
                    .edit = added->edit,
                },
            },
        .file = edited_file,
        .node = inserted_at({}, *added),
    };
}

// --------------------------------------------------------------------------
// Definitions of the references of a removed block: without a reference, they would become roots.
// --------------------------------------------------------------------------
void Structure::remove_definitions(const Members& body, std::vector<FileEdit>& edits) const
{
    for_each_member(body, [&](const Members& block, const std::size_t index) {
        const auto* reference = block[index].get<sle::ast::NodeRef>();
        const auto apart = reference ? definition(reference->id) : std::nullopt;
        if (!apart) {
            return;
        }
        const SourceText& text = *apart->source.text;
        edits.push_back({
            .file = text.name(),
            .edit = remove_statement(text, text.statement(offset_of(text, apart->node->pos))),
        });
        remove_definitions(apart->node->body, edits);
    });
}

// --------------------------------------------------------------------------
StructureEdit Structure::remove(const std::string& file, const std::size_t begin) const
{
    const auto removed = member(file, begin);
    if (!removed) {
        return {};
    }

    // Its statement or its reference, then all that is written apart.
    StructureEdit result;
    result.edits.push_back({
        .file = removed->source.text->name(),
        .edit = remove_statement(*removed->source.text, removed->range()),
    });
    const sle::ast::Member& statement = (*removed->block)[removed->index];
    remove_definitions({statement}, result.edits);

    return result;
}

// --------------------------------------------------------------------------
StructureEdit Structure::moved(const MemberPlace& from, const Insertion& to, const std::string& to_file, const std::string& file,
                               const std::size_t begin) const
{
    const std::string& from_file = from.source.text->name();
    const TextEdit removal = remove_statement(*from.source.text, from.range());
    const std::size_t place = to.edit.range.begin;
    if (from_file == to_file && place > removal.range.begin && place < removal.range.end) {
        return {};   // in itself, or where it is
    }

    StructureEdit result;
    result.edits = {
        {
            .file = from_file,
            .edit = removal,
        },
        {
            .file = to_file,
            .edit = to.edit,
        },
    };

    // Node to select: the moved statement, or the definition of the moved reference, which other edits may shift.
    const bool is_reference = (*from.block)[from.index].is<sle::ast::NodeRef>();
    result.file = is_reference ? file : to_file;
    std::vector<TextEdit> edits;
    for (const FileEdit& edit : result.edits) {
        if (edit.file == result.file) {
            edits.push_back(edit.edit);
        }
    }
    const Insertion selected = is_reference ?
                                   Insertion{
                                       .edit =
                                           {
                                               .range =
                                                   {
                                                       .begin = begin,
                                                       .end = begin,
                                                   },
                                               .text = {},
                                           },
                                       .statement = 0,
                                   } :
                                   to;
    result.node = inserted_at(edits, selected);

    return result;
}

// --------------------------------------------------------------------------
StructureEdit Structure::move(const std::string& file, const std::size_t begin, const std::string& target_file,
                              const std::size_t target_begin, const Place place) const
{
    const auto from = member(file, begin);
    const sle::ast::Node* target = node(target_file, target_begin);
    if (!from || !target) {
        return {};
    }

    const Fragment fragment = commented_fragment_of(*from->source.text, from->range());
    std::string to_file;
    const auto to = insertion(fragment, *source(target_file), *target, place, to_file);

    return to ? moved(*from, *to, to_file, file, begin) : StructureEdit{};
}

// --------------------------------------------------------------------------
StructureEdit Structure::shift(const std::string& file, const std::size_t begin, const Direction direction) const
{
    const auto from = member(file, begin);
    if (!from) {
        return {};
    }

    // Next member with nodes: the order of the properties and of the handlers does not matter.
    const Members& block = *from->block;
    std::optional<std::size_t> neighbor;
    if (direction == Direction::Up) {
        for (std::size_t index = 0; index < from->index; ++index) {
            if (has_nodes(block[index])) {
                neighbor = index;
            }
        }
    }
    else {
        for (std::size_t index = from->index + 1; index < block.size() && !neighbor; ++index) {
            if (has_nodes(block[index])) {
                neighbor = index;
            }
        }
    }
    if (!neighbor) {
        return {};
    }

    const SourceText& text = *from->source.text;
    const Fragment fragment = commented_fragment_of(text, from->range());
    const TextRange beside = member_range(text, block[*neighbor]);
    const Insertion to = direction == Direction::Up ? insert_before(text, beside, fragment) : insert_after(text, beside, fragment);

    return moved(*from, to, text.name(), file, begin);
}

// --------------------------------------------------------------------------
void Structure::add_reads(const Members& block, Reads& reads) const
{
    const auto add = [&](const std::vector<sle::ast::Expr>& expressions) {
        for (const auto& expression : expressions) {
            const std::vector<std::string> names = variables_of(expression);
            reads.variables.insert(reads.variables.end(), names.begin(), names.end());
        }
    };
    for_each_member(block, [&](const Members& inner, const std::size_t index) {
        const sle::ast::Member& member = inner[index];
        if (const auto* property = member.get<sle::ast::Property>()) {
            add(property->values);
        }
        else if (const auto* use = member.get<sle::ast::Use>()) {
            add(use->values);
        }
        else if (const auto* state = member.get<sle::ast::StateBlock>()) {
            for (const auto& item : state->items) {
                std::visit([&](const auto& statement) { add(statement.values); }, item);
            }
        }
        else if (const auto* declaration = member.get<sle::ast::Declaration>()) {
            add(declaration->values);
        }
        else if (const auto* condition = member.get<sle::ast::If>()) {
            add({condition->condition});
        }
        else if (const auto* loop = member.get<sle::ast::For>()) {
            add({loop->array});
        }
        else if (const auto* handler = member.get<sle::ast::Handler>()) {
            add(handler->args);
            if (handler->trigger) {
                reads.events[handler->action] |= !handler->args.empty();
            }
        }
        else if (const auto* reference = member.get<sle::ast::NodeRef>()) {
            if (const auto apart = definition(reference->id)) {
                add_reads(apart->node->body, reads);
            }
        }
    });
}

// --------------------------------------------------------------------------
std::vector<std::string> Structure::locals(const std::string& file, const std::size_t begin) const
{
    const auto place = member(file, begin);
    if (!place) {
        return {};
    }

    const sle::ast::Member& searched = (*place->block)[place->index];
    for (const auto& statement : place->source.tree->statements) {
        std::vector<std::string> names;
        if (const auto* component = std::get_if<sle::ast::Component>(&statement)) {
            names = component->params;
            if (add_locals(component->body, searched, names)) {
                return names;
            }
        }
        else if (const auto* node = std::get_if<sle::ast::Node>(&statement)) {
            if (add_locals(node->body, searched, names)) {
                // Written apart, its block sees what is around its reference.
                std::vector<std::string> around = locals(place->source.text->name(), offset_of(*place->source.text, node->pos));
                around.insert(around.end(), names.begin(), names.end());
                return around;
            }
        }
    }

    return {};
}

// --------------------------------------------------------------------------
// The statement of the member replaced by `text`, a node to select.
// --------------------------------------------------------------------------
StructureEdit Structure::replaced(const MemberPlace& place, const std::string& text) const
{
    const SourceText& source = *place.source.text;
    const TextRange range = place.range();

    return {
        .edits =
            {
                {
                    .file = source.name(),
                    .edit =
                        {
                            .range = range,
                            .text = indented(text, indentation_at(source, range.begin), line_break_of(source)),
                        },
                },
            },
        .file = source.name(),
        .node = range.begin,
    };
}

// --------------------------------------------------------------------------
StructureEdit Structure::wrap(const std::string& file, const std::size_t begin, const std::string& type) const
{
    const auto place = member(file, begin);
    if (!place) {
        return {};
    }

    // On one line if the node is there with something else.
    const SourceText& source = *place->source.text;
    const std::string text = fragment_of(source, place->range()).text;
    const bool one_line = text.find('\n') == std::string::npos && !on_own_lines(source, place->range());

    return replaced(*place, one_line ? fmt::format("{} {{ {} }}", type, text) :
                                       fmt::format("{} {{\n    {}\n}}", type, indented(text, "    ", "\n")));
}

// --------------------------------------------------------------------------
StructureEdit Structure::extract(const std::string& file, const std::size_t begin, const std::string& component) const
{
    const sle::ast::Node* root = node(file, begin);
    const auto place = member(file, begin);
    if (!root || !place) {
        return {};
    }

    // Its text without its identifier, which goes to the instance.
    std::string body = whole(*source(file), *root).text;
    std::string instance_id;
    if (!root->id.empty()) {
        instance_id = fmt::format(" #{}", root->id);
        const std::size_t hash = body.find('#');
        body.erase(hash, root->id.size() + 1);
        if (body[hash - 1] == ' ' && body[hash] == ' ') {
            body.erase(hash, 1);
        }
    }

    // Parameters, and what the instance gives them.
    Reads reads;
    add_reads(root->body, reads);
    std::vector<std::string> variables;
    for (const std::string& name : locals(file, begin)) {
        const bool is_read = std::ranges::find(reads.variables, name) != reads.variables.end();
        if (is_read && std::ranges::find(variables, name) == variables.end()) {
            variables.push_back(name);
        }
    }
    std::vector<std::string> parameters;
    std::string given;
    for (const std::string& name : variables) {
        parameters.push_back("$" + name);
        given += fmt::format(" {0}: ${0};", name);
    }
    for (const auto& [event, has_value] : reads.events) {
        parameters.push_back("event " + event);
        given += fmt::format(" on {0}: trigger {0}({1});", event, has_value ? "$value" : "");
    }
    const std::string instance = fmt::format("{}{} {{{}}}", component, instance_id, given.empty() ? given : given + " ");
    const Fragment definition_text{
        .text = fmt::format("component {}({}) {{\n    {}\n}}\n", component, fmt::join(parameters, ", "), indented(body, "    ", "\n")),
        .statement = 0,
    };

    // Instance, without the definitions written apart, now in the component; then the component.
    const SourceText& text = *place->source.text;
    StructureEdit result = replaced(*place, instance);
    remove_definitions({(*place->block)[place->index]}, result.edits);
    const std::size_t statement = file_statement_at(*place->source.tree, text, place->range().begin);
    result.edits.push_back({
        .file = text.name(),
        .edit = insert_before(text, text.statement(statement), definition_text).edit,
    });

    // Instance moved by the edits before it.
    std::vector<TextEdit> edits;
    for (const FileEdit& edit : result.edits) {
        if (edit.file == text.name()) {
            edits.push_back(edit.edit);
        }
    }
    result.node = inserted_at(edits, {
                                         .edit = result.edits.front().edit,
                                         .statement = 0,
                                     });

    return result;
}

// --------------------------------------------------------------------------
bool has_only_nodes(const std::string& text)
{
    sle::ast::Document document;
    std::vector<sle::Diagnostic> ignored;

    return sle::parse_document(text, "pasted", document, ignored) && !document.statements.empty() &&
           std::ranges::all_of(document.statements,
                               [](const auto& statement) { return std::holds_alternative<sle::ast::Node>(statement); });
}

// --------------------------------------------------------------------------
std::string free_id(const std::string& id, const std::span<const std::string> used)
{
    const auto is_used = [&](const std::string& candidate) { return std::ranges::find(used, candidate) != used.end(); };
    if (!is_used(id)) {
        return id;
    }

    // Without the number of a copy: `bar-3` after `bar-2`.
    const auto dash = id.rfind('-');
    const bool numbered =
        dash != std::string::npos && dash > 0 && dash + 1 < id.size() && id.find_first_not_of("0123456789", dash + 1) == std::string::npos;
    const std::string base = numbered ? id.substr(0, dash) : id;
    int number = 2;
    while (is_used(fmt::format("{}-{}", base, number))) {
        ++number;
    }

    return fmt::format("{}-{}", base, number);
}

// --------------------------------------------------------------------------
bool takes_children(const std::string& type)
{
    constexpr std::array<std::string_view, 14> kContainers = {
        "Button", "Column", "ContextMenu", "Dialog", "Grid", "Menu", "Overlay", "Row", "Scroll", "Stack", "Tab", "Tabs", "Tree", "TreeItem",
    };

    return std::ranges::find(kContainers, type) != kContainers.end();
}

// --------------------------------------------------------------------------
bool allows_child(const std::string& parent, const std::string& type)
{
    // Those that have only their items; the floating nodes go with the tabs and the items of a tree.
    const bool is_menu_part = type == "MenuItem" || type == "Menu";
    const bool is_floating = type == "Overlay" || type == "Dialog" || type == "ContextMenu";
    if (!takes_children(parent)) {
        return false;
    }
    if (parent == "ContextMenu" || parent == "Menu") {
        return is_menu_part || type == "Separator";
    }
    if (parent == "Tabs") {
        return type == "Tab" || is_floating;
    }
    if (parent == "Tree") {
        return type == "TreeItem" || is_floating;
    }

    // Items elsewhere than in their container.
    if (is_menu_part || type == "Tab" || (type == "TreeItem" && parent != "TreeItem")) {
        return false;
    }

    // Floating nodes.
    if (type == "ContextMenu") {
        return parent != "Overlay" && parent != "Dialog";
    }

    return parent != "Button" || !is_floating;
}

// --------------------------------------------------------------------------
std::vector<std::string> new_node_types()
{
    std::vector<std::string> types;
    for (const sle::WidgetType& type : sle::builtin_types()) {
        if (type.name() != "Tooltip") {   // only a type style
            types.push_back(type.name());
        }
    }

    return types;
}

// --------------------------------------------------------------------------
std::string new_node(const std::string& type)
{
    static const std::unordered_map<std::string, std::string> kBlocks = {
        {"Button", "{ text: \"Button\"; }"},
        {"Column", "{\n    padding: 8px;\n    gap: 8px;\n}"},
        {"ContextMenu", "{\n    MenuItem { text: \"Item\"; }\n}"},
        {"Dialog", "{\n    title: \"Dialog\";\n    Column {\n        padding: 8px;\n        gap: 8px;\n    }\n}"},
        {"Grid", "{\n    columns: 2;\n    cell-height: 32px;\n    gap: 8px;\n}"},
        {"Label", "{ text: \"Label\"; }"},
        {"Menu", "{\n    text: \"Menu\";\n    MenuItem { text: \"Item\"; }\n}"},
        {"MenuItem", "{ text: \"Item\"; }"},
        {"Overlay", "{\n    Column {\n        padding: 8px;\n        gap: 8px;\n    }\n}"},
        {"Row", "{\n    padding: 8px;\n    gap: 8px;\n}"},
        {"Slider", "{ min: 0; max: 100; value: 50; }"},
        {"Spacer", "{ grow: 1; }"},
        {"Stack", "{\n    padding: 8px;\n}"},
        {"Tab", "{\n    title: \"Tab\";\n    Column {\n        padding: 8px;\n        gap: 8px;\n    }\n}"},
        {"Tabs",
         "{\n    Tab {\n        title: \"Tab\";\n        Column {\n            padding: 8px;\n            gap: 8px;\n        }\n    }\n}"},
        {"TextEdit", "{ value: \"\"; width: 120px; }"},
        {"Toggle", "{ text: \"Toggle\"; value: false; }"},
        {"Tree", "{\n    TreeItem { text: \"Item\"; }\n}"},
        {"TreeItem", "{ text: \"Item\"; }"},
    };
    const auto block = kBlocks.find(type);

    return type + " " + (block != kBlocks.end() ? block->second : "{}");
}

}   // namespace editor
