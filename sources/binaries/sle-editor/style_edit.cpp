#include "style_edit.hpp"

#include <sle/internal/parser.hpp>
#include <sle/internal/widget_type.hpp>

#include <fmt/format.h>

#include <algorithm>
#include <optional>
#include <variant>

namespace editor {

namespace {

// --------------------------------------------------------------------------
sle::ast::Document parsed(const std::string& text)
{
    sle::ast::Document document;
    std::vector<sle::Diagnostic> ignored;
    sle::parse_document(text, "text", document, ignored);

    return document;
}

// --------------------------------------------------------------------------
bool is_symbol(const sle::ast::Expr& expression, const std::string& name)
{
    const auto* symbol = expression.get<sle::ast::Symbol>();

    return symbol && symbol->name == name;
}

// --------------------------------------------------------------------------
// Edit that takes a style out of the first `use` that has it; none if there is none.
// --------------------------------------------------------------------------
std::optional<TextEdit> remove_use(const SourceText& source, const PropertyBlock& block, const std::string& name)
{
    for (const auto* use : block.uses) {
        const auto value = std::ranges::find_if(use->values, [&](const auto& candidate) { return is_symbol(candidate, name); });
        if (value == use->values.end()) {
            continue;
        }
        if (use->values.size() == 1) {
            return remove_statement(source, source.statement(source.offset(use->pos.line, use->pos.column)));
        }

        // With the blank before it: there is one, after `use` or another style.
        const std::size_t begin = source.offset(value->pos.line, value->pos.column);
        return TextEdit{
            .range =
                {
                    .begin = begin - 1,
                    .end = begin + name.size(),
                },
            .text = {},
        };
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
// Edit that adds a style after the others, or before the properties, which win over it.
// --------------------------------------------------------------------------
TextEdit add_use(const SourceText& source, const PropertyBlock& block, const std::string& name)
{
    if (block.uses.empty()) {
        const Fragment statement{
            .text = fmt::format("use {};", name),
            .statement = 0,
        };
        return insert_first(source, block.statement, statement).edit;
    }

    const sle::ast::Pos& last = block.uses.back()->pos;
    const std::size_t semicolon = source.statement(source.offset(last.line, last.column)).end - 1;

    return {
        .range =
            {
                .begin = semicolon,
                .end = semicolon,
            },
        .text = " " + name,
    };
}

}   // namespace

// --------------------------------------------------------------------------
std::vector<std::string> used_styles(const PropertyBlock& block)
{
    std::vector<std::string> names;
    for (const auto* use : block.uses) {
        for (const auto& value : use->values) {
            if (const auto* symbol = value.get<sle::ast::Symbol>()) {
                names.push_back(symbol->name);
            }
        }
    }

    return names;
}

// --------------------------------------------------------------------------
std::string with_style(const SourceText& source, const BlockTarget& target, const std::string& name, const bool used)
{
    std::string text = source.text();
    while (true) {
        const SourceText current(source.name(), text);
        const sle::ast::Document document = parsed(text);
        const auto block = block_at(document, current, target);
        if (!block) {
            return text;
        }
        if (used) {
            return edited(text, add_use(current, *block, name));
        }

        // Until it is not used any more: it may be written twice.
        const auto removal = remove_use(current, *block, name);
        if (!removal) {
            return text;
        }
        text = edited(text, *removal);
    }
}

// --------------------------------------------------------------------------
std::size_t file_statement_at(const sle::ast::Document& document, const SourceText& source, const std::size_t offset)
{
    std::size_t found = 0;
    for (const auto& statement : document.statements) {
        const sle::ast::Pos& position = std::visit([](const auto& candidate) -> const sle::ast::Pos& { return candidate.pos; }, statement);
        const std::size_t begin = source.offset(position.line, position.column);
        if (begin <= offset) {
            found = std::max(found, begin);
        }
    }

    return found;
}

// --------------------------------------------------------------------------
ExtractedStyle extract_style(const SourceText& source, const std::size_t begin, const std::string& name,
                             const std::vector<std::string>& properties)
{
    const sle::ast::Document document = parsed(source.text());
    if (!block_at(document, source, {.begin = begin})) {
        return {
            .text = source.text(),
            .node = begin,
        };
    }

    // Statements moved one by one, with their comments: each removal shifts the next ones.
    const BlockTarget target{.begin = begin};
    std::string style = fmt::format("style {} {{\n", name);
    std::string without = source.text();
    for (const std::string& property_name : properties) {
        const SourceText current(source.name(), without);
        const sle::ast::Document current_document = parsed(without);
        const auto current_block = block_at(current_document, current, target);
        const auto property = std::ranges::find(current_block->properties, property_name, &sle::ast::Property::name);
        if (property == current_block->properties.end()) {
            continue;
        }
        const TextRange statement = current.statement(current.offset((*property)->pos.line, (*property)->pos.column));
        style += "    " + indented(commented_fragment_of(current, statement).text, "    ", "\n") + "\n";
        without = edited(without, remove_statement(current, statement));
    }
    style += "}\n";

    // Style used by the node, then written before what contains it.
    const SourceText with_use(source.name(), with_style(SourceText(source.name(), without), target, name, true));
    const std::size_t file_statement = file_statement_at(document, source, begin);
    const Fragment fragment{
        .text = style,
        .statement = 0,
    };
    const Insertion insertion = insert_before(with_use, with_use.statement(file_statement), fragment);

    return {
        .text = edited(with_use.text(), insertion.edit),
        .node = begin + insertion.edit.text.size(),
    };
}

// --------------------------------------------------------------------------
bool is_style_name(const std::string& name)
{
    // Keywords and other tokens refused by the parser itself.
    const sle::ast::Document document = parsed(fmt::format("style {} {{}}", name));
    const auto* style = document.statements.size() == 1 ? std::get_if<sle::ast::Style>(&document.statements.front()) : nullptr;

    return style && style->name == name && !sle::is_builtin_type(name) && !is_component_name(name);
}

// --------------------------------------------------------------------------
bool is_component_name(const std::string& name)
{
    const sle::ast::Document document = parsed(fmt::format("component {}() {{ Row {{}} }}", name));
    const auto* component = document.statements.size() == 1 ? std::get_if<sle::ast::Component>(&document.statements.front()) : nullptr;

    return component && component->name == name && !sle::is_builtin_type(name);
}

}   // namespace editor
