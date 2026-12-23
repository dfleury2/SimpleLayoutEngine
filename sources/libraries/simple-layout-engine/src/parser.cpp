#include <sle/internal/parser.hpp>

#include <peglib.h>

#include <fmt/format.h>

#include <charconv>
#include <memory>
#include <optional>
#include <utility>
#include <variant>

namespace sle {

namespace {

// PEG grammar of the language, in the cpp-peglib format. Differences with implementation-cpp.md:
// - named operators (AddOp, CmpOp…): cpp-peglib does not keep literals in the tree;
// - Color split into HexColor / RgbColor: a rule with `< >` becomes a token without children;
// - InterpRoot: start rule for string interpolation;
// - %word without "-": otherwise cpp-peglib treats the literal '-' as a word, which cannot be followed by a
//   digit, and `-3`, `(-3)` or `($a - 3)` no longer parse.
constexpr const char* kGrammar = R"PEG(
Document    <- Statement* !.
InterpRoot  <- Inner !.
Statement   <- Import / Declaration / Style / Component / Node

Import      <- 'import' String ';'
Declaration <- Variable '=' ValueList ';'
Style       <- 'style' (Name / TypeName) StyleBlock
StyleBlock  <- '{' StyleItem* '}'
StyleItem   <- Use / Property / StateBlock
StateBlock  <- ':' Name '{' StateItem* '}'
StateItem   <- Use / Property
Component   <- 'component' TypeName '(' Params? ')' Block
Params      <- Param (',' Param)*
Param       <- Variable / EventParam
EventParam  <- 'event' Name

Node        <- TypeName NodeId? Block
NodeRef     <- TypeName NodeId ';'
NodeId      <- < '#' [a-zA-Z0-9_-]+ >
Block       <- '{' Member* '}'
Member      <- Use / Property / StateBlock / Handler / Declaration / If / For / NodeRef / Node
Use         <- 'use' ValueList ';'
Property    <- Name ':' Layer (',' Layer)* ';'
Layer       <- ValueList ('/' ValueList)?
ValueList   <- Expr+
Handler     <- 'on' Name ':' (Trigger / Call) ';'
Trigger     <- 'trigger' Name Args
Call        <- Name Args
Args        <- '(' (Expr (',' Expr)*)? ')'
If          <- 'if' Expr Block Else?
Else        <- 'else' (If / Block)
For         <- 'for' Variable (',' Variable)? 'in' Expr Block

Expr        <- Or (CoalesceOp Or)*
Or          <- And (OrOp And)*
And         <- Compare (AndOp Compare)*
Compare     <- Unary (CmpOp Unary)?
Unary       <- NotOp Unary / Primary
Primary     <- Number / String / Color / Boolean / Null / Ref / ImageFile / Symbol / '(' Inner ')'
ImageFile   <- 'image' '(' String ')'

Inner       <- InCoalesce ('?' Inner ':' Inner)?
InCoalesce  <- InOr (CoalesceOp InOr)*
InOr        <- InAnd (OrOp InAnd)*
InAnd       <- InCompare (AndOp InCompare)*
InCompare   <- Sum (CmpOp Sum)?
Sum         <- Product (AddOp Product)*
Product     <- InUnary (MulOp InUnary)*
InUnary     <- UnOp InUnary / Primary

CoalesceOp  <- < '??' >
OrOp        <- < '||' >
AndOp       <- < '&&' >
NotOp       <- < '!' >
UnOp        <- < '!' / '-' >
AddOp       <- < '+' / '-' >
MulOp       <- < '*' / '/' >
CmpOp       <- < '==' / '!=' / '<=' / '>=' / '<' / '>' >

Ref         <- Variable Access*
Access      <- '.' Field / '[' Expr ']'
Symbol      <- !('image' '(') Name

Variable    <- < '$' [a-z_] [a-zA-Z0-9_]* >
Field       <- < [a-zA-Z_] [a-zA-Z0-9_-]* >
TypeName    <- < [A-Z] [a-zA-Z0-9_]* >
Name        <- !Keyword < [a-z_] [a-zA-Z0-9_-]* >
Keyword     <- ('import' / 'style' / 'use' / 'component' / 'if' / 'else' / 'for' / 'in' / 'on'
             / 'event' / 'trigger' / 'true' / 'false' / 'null' / 'rgb' / 'lighten' / 'darken' / 'mix'
             / 'contrast')
              ![a-zA-Z0-9_-]
Boolean     <- < 'true' / 'false' >
Null        <- < 'null' >
Number      <- < '-'? [0-9]+ ('.' [0-9]+)? ('%' / 'dpx' / 'px' / 'em')? >
Color       <- HexColor / RgbColor / LightenColor / DarkenColor / MixColor
            / ContrastColor
HexColor    <- < '#' [0-9a-zA-Z]+ >
RgbColor    <- 'rgb' '(' Inner ',' Inner ',' Inner (',' Inner)? ')'
LightenColor <- 'lighten' '(' Inner ',' Inner ')'
DarkenColor <- 'darken' '(' Inner ',' Inner ')'
MixColor    <- 'mix' '(' Inner ',' Inner ',' Inner ')'
ContrastColor <- 'contrast' '(' Inner ')'
String      <- < '"' ('\\' . / !'"' !'\n' .)* '"' >

%whitespace <- ([ \t\r\n] / '//' (!'\n' .)*)*
%word       <- [a-zA-Z0-9_]+
)PEG";

// --------------------------------------------------------------------------
// Both parsers (file, interpolation) share the grammar; built once.
// --------------------------------------------------------------------------
struct Parsers
{
    peg::parser document;
    peg::parser interpolation;
    std::string grammar_error;

    Parsers()
    {
        // Errors of the grammar itself, except the unused rules.
        const auto logger = [this](const std::size_t line, const std::size_t column, const std::string& message, const std::string&) {
            if (message.find("is not referenced") == std::string::npos) {
                grammar_error += fmt::format("grammar {}:{}: {}\n", line, column, message);
            }
        };
        document.set_logger(logger);
        interpolation.set_logger(logger);

        document.load_grammar(kGrammar, "Document");
        interpolation.load_grammar(kGrammar, "InterpRoot");
        document.enable_ast();
        interpolation.enable_ast();
    }
};

// --------------------------------------------------------------------------
const Parsers& parsers()
{
    static const Parsers instance;

    return instance;
}

// --------------------------------------------------------------------------
// Name written in the tree, without its sigil: `$name` or `#name`.
// --------------------------------------------------------------------------
std::string without_sigil(const peg::Ast& token)
{
    return token.token_to_string().substr(1);
}

// --------------------------------------------------------------------------
// Conversion of the cpp-peglib tree to ast::Document. The children of a tree node are those of its rule in the
// grammar, in their order.
// --------------------------------------------------------------------------
class Converter
{
  public:
    Converter(const std::string& file, std::vector<Diagnostic>& diagnostics) : file_(file), diagnostics_(diagnostics) {}

    [[nodiscard]] bool ok() const { return ok_; }

    // ----------------------------------------------------------------------
    void document(const peg::Ast& root, ast::Document& out)
    {
        out.file = file_;
        for (const auto& statement_node : root.nodes) {
            out.statements.push_back(statement(*statement_node));
        }
        out.images = std::move(images_);
    }

    // ----------------------------------------------------------------------
    ast::Expr expr(const peg::Ast& tree)
    {
        const std::string& name = tree.name;

        // `condition ? then : else`.
        if (name == "Inner" && tree.nodes.size() == 3) {
            return {
                .variant =
                    ast::Conditional{
                        .condition = expr(*tree.nodes[0]),
                        .then_value = expr(*tree.nodes[1]),
                        .else_value = expr(*tree.nodes[2]),
                    },
                .pos = pos(tree),
            };
        }

        // Binary operators of one level, from left to right: operand (operator operand)*.
        if (name == "Expr" || name == "Inner" || name == "InCoalesce" || name == "Or" || name == "InOr" || name == "And" ||
            name == "InAnd" || name == "Sum" || name == "Product" || name == "Compare" || name == "InCompare") {
            ast::Expr result = expr(*tree.nodes.front());
            for (std::size_t index = 1; index + 1 < tree.nodes.size(); index += 2) {
                result = binary(*tree.nodes[index], std::move(result), expr(*tree.nodes[index + 1]));
            }
            return result;
        }

        // Unary operator, or its operand alone.
        if (name == "Unary" || name == "InUnary") {
            if (tree.nodes.size() == 1) {
                return expr(*tree.nodes.front());
            }
            return unary(tree, tree.nodes.front()->token, expr(*tree.nodes.back()));
        }

        // Literals.
        if (name == "Primary" || name == "Color") {
            return expr(*tree.nodes.front());
        }
        if (name == "Number") {
            return number(tree);
        }
        if (name == "String") {
            return string(tree);
        }
        if (name == "HexColor") {
            return hex_color(tree);
        }
        if (name == "Boolean") {
            return literal(tree, Value::Bool(tree.token == "true"));
        }
        if (name == "Null") {
            return literal(tree, Value::Null());
        }

        // Color functions.
        if (name == "RgbColor") {
            return {
                .variant = ast::Rgb{.args = value_list(tree)},
                .pos = pos(tree),
            };
        }
        if (const auto kind = color_function(name)) {
            return {
                .variant = ast::ColorFunction{.kind = *kind, .args = value_list(tree)},
                .pos = pos(tree),
            };
        }

        // Image file.
        if (name == "ImageFile") {
            return image_file(tree);
        }

        // Symbol, and variable followed by its accesses.
        if (name == "Symbol") {
            return {
                .variant = ast::Symbol{.name = tree.nodes.front()->token_to_string()},
                .pos = pos(tree),
            };
        }
        if (name == "Ref") {
            return reference(tree);
        }

        error(tree, fmt::format("unexpected expression ({})", name));

        return {};
    }

  private:
    // String whose expression is being read.
    struct EnclosingString
    {
        std::string_view token;   // with its quotes
        ast::Pos start;
        std::size_t offset = 0;   // of the expression, in the text of the string
    };

    // ----------------------------------------------------------------------
    // Position in the file, that of a tree read in a string included: a string is on a single line.
    // ----------------------------------------------------------------------
    [[nodiscard]] ast::Pos pos(const peg::Ast& tree) const
    {
        if (enclosing_) {
            const std::string_view token = enclosing_->token;
            const std::size_t byte = 1 + escaped_offset(token.substr(1, token.size() - 2), enclosing_->offset + tree.position);
            ast::Pos position = enclosing_->start;
            position.column += static_cast<int>(peg::codepoint_count(token.data(), byte));
            return position;
        }

        return {
            .file = file_,
            .line = static_cast<int>(tree.line),
            .column = static_cast<int>(tree.column),
        };
    }

    // ----------------------------------------------------------------------
    void error(const peg::Ast& tree, std::string message)
    {
        ast::Pos position = pos(tree);
        diagnostics_.push_back({
            .severity = Diagnostic::Severity::Error,
            .file = std::move(position.file),
            .line = position.line,
            .column = position.column,
            .message = std::move(message),
        });
        ok_ = false;
    }

    // ----------------------------------------------------------------------
    // Operator of text `text` among the alternatives of `Op`, or nothing.
    // ----------------------------------------------------------------------
    template <class Op>
    static std::optional<Op> find_op(std::string_view text)
    {
        return [&]<std::size_t... I>(std::index_sequence<I...>) {
            std::optional<Op> found;
            (
                [&] {
                    if (text == std::variant_alternative_t<I, Op>::text) {
                        found.emplace(std::in_place_index<I>);
                    }
                }(),
                ...);
            return found;
        }(std::make_index_sequence<std::variant_size_v<Op>>());
    }

    // ----------------------------------------------------------------------
    // Color function of a rule of the grammar, or nothing.
    // ----------------------------------------------------------------------
    static std::optional<ast::ColorFunction::Kind> color_function(const std::string& rule)
    {
        using Kind = ast::ColorFunction::Kind;
        if (rule == "LightenColor") {
            return Kind::Lighten;
        }
        if (rule == "DarkenColor") {
            return Kind::Darken;
        }
        if (rule == "MixColor") {
            return Kind::Mix;
        }
        if (rule == "ContrastColor") {
            return Kind::Contrast;
        }

        return std::nullopt;
    }

    // ----------------------------------------------------------------------
    ast::Expr unary(const peg::Ast& tree, std::string_view op, ast::Expr operand)
    {
        if (op == ast::Not::text) {
            return {
                .variant = ast::Not{.operand = std::move(operand)},
                .pos = pos(tree),
            };
        }
        if (op == ast::Negate::text) {
            return {
                .variant = ast::Negate{.operand = std::move(operand)},
                .pos = pos(tree),
            };
        }

        error(tree, fmt::format("unexpected operator ({})", op));

        return {};
    }

    // ----------------------------------------------------------------------
    ast::Expr binary(const peg::Ast& tree, ast::Expr left, ast::Expr right)
    {
        const std::string_view text = tree.token;
        if (const auto op = find_op<ArithmeticOp>(text)) {
            return {
                .variant = ast::Arithmetic{.op = *op, .left = std::move(left), .right = std::move(right)},
                .pos = pos(tree),
            };
        }
        if (const auto op = find_op<ast::ComparisonOp>(text)) {
            return {
                .variant = ast::Comparison{.op = *op, .left = std::move(left), .right = std::move(right)},
                .pos = pos(tree),
            };
        }
        if (const auto op = find_op<ast::EqualityOp>(text)) {
            return {
                .variant = ast::Equality{.op = *op, .left = std::move(left), .right = std::move(right)},
                .pos = pos(tree),
            };
        }
        if (const auto op = find_op<ast::LogicalOp>(text)) {
            return {
                .variant = ast::Logical{.op = *op, .left = std::move(left), .right = std::move(right)},
                .pos = pos(tree),
            };
        }
        if (text == ast::Coalesce::text) {
            return {
                .variant = ast::Coalesce{.left = std::move(left), .right = std::move(right)},
                .pos = pos(tree),
            };
        }

        error(tree, fmt::format("unexpected operator ({})", text));

        return {};
    }

    // ----------------------------------------------------------------------
    [[nodiscard]] ast::Expr literal(const peg::Ast& tree, Value value) const
    {
        return {
            .variant = ast::Literal{.value = std::move(value)},
            .pos = pos(tree),
        };
    }

    // ----------------------------------------------------------------------
    [[nodiscard]] ast::Expr number(const peg::Ast& tree)
    {
        auto value = number_value(tree.token);
        if (!value) {
            error(tree, fmt::format("invalid number '{}'", tree.token));
            return literal(tree, Value::Null());
        }

        return literal(tree, std::move(*value));
    }

    // ----------------------------------------------------------------------
    ast::Expr hex_color(const peg::Ast& tree)
    {
        const auto color = Color::FromString(std::string(tree.token));
        if (!color) {
            error(tree, fmt::format("invalid color '{}': 6 or 8 hexadecimal digits expected", tree.token));
            return literal(tree, Value::Null());
        }

        return literal(tree, Value::Color(*color));
    }

    // ----------------------------------------------------------------------
    // Variable, then each access: `.field` or `[index]`.
    // ----------------------------------------------------------------------
    ast::Expr reference(const peg::Ast& tree)
    {
        ast::Expr result{
            .variant = ast::Var{.name = without_sigil(*tree.nodes.front())},
            .pos = pos(tree),
        };
        for (std::size_t index = 1; index < tree.nodes.size(); ++index) {
            const peg::Ast& access = *tree.nodes[index];
            const peg::Ast& target = *access.nodes.front();
            if (target.name == "Field") {
                result = ast::Expr{
                    .variant = ast::Field{.base = std::move(result), .name = target.token_to_string()},
                    .pos = pos(access),
                };
            }
            else {
                result = ast::Expr{
                    .variant = ast::Index{.base = std::move(result), .index = expr(target)},
                    .pos = pos(access),
                };
            }
        }

        return result;
    }

    // ----------------------------------------------------------------------
    // String: escapes, then interpolation `{expr}`; `{{` and `}}` give braces.
    // ----------------------------------------------------------------------
    ast::Expr string(const peg::Ast& tree)
    {
        // Without braces: a plain string.
        const std::string_view quoted = tree.token;
        std::string text = unescape(quoted.substr(1, quoted.size() - 2));
        if (text.find_first_of("{}") == std::string::npos) {
            return literal(tree, Value::String(std::move(text)));
        }

        // Texts and expressions, up to an error of the braces.
        const SplitString split = split_interpolation(text);
        ast::Interp interpolated;
        for (const StringPiece& piece : split.pieces) {
            if (piece.expression) {
                interpolation(tree, piece, interpolated);
            }
            else {
                interpolated.parts.push_back(literal(tree, Value::String(piece.text)));
            }
        }
        if (!split.error.empty()) {
            error(tree, split.error);
        }

        return {
            .variant = std::move(interpolated),
            .pos = pos(tree),
        };
    }

    // ----------------------------------------------------------------------
    // Expression written in a string.
    // ----------------------------------------------------------------------
    void interpolation(const peg::Ast& at, const StringPiece& piece, ast::Interp& out)
    {
        std::shared_ptr<peg::Ast> tree;
        if (!parsers().interpolation.parse(piece.text, tree) || !tree) {
            error(at, fmt::format("invalid expression in string: '{}'", piece.text));
            return;
        }

        // The positions of its tree are those of its own text.
        enclosing_ = EnclosingString{
            .token = at.token,
            .start = pos(at),
            .offset = piece.offset,
        };
        out.parts.push_back(expr(*tree->nodes.front()));
        enclosing_.reset();
    }

    // ----------------------------------------------------------------------
    std::vector<ast::Expr> value_list(const peg::Ast& tree)
    {
        std::vector<ast::Expr> values;
        values.reserve(tree.nodes.size());
        for (const auto& value : tree.nodes) {
            values.push_back(expr(*value));
        }

        return values;
    }

    // ----------------------------------------------------------------------
    std::vector<ast::Member> block(const peg::Ast& tree)
    {
        std::vector<ast::Member> members;
        members.reserve(tree.nodes.size());
        for (const auto& child : tree.nodes) {
            members.push_back(member(*child));
        }

        return members;
    }

    // ----------------------------------------------------------------------
    // Identifier `#id`, which starts with [a-z_].
    // ----------------------------------------------------------------------
    std::string node_id(const peg::Ast& tree)
    {
        const std::string id = without_sigil(tree);
        const char first = id.empty() ? '0' : id.front();
        if (!(first == '_' || (first >= 'a' && first <= 'z'))) {
            error(tree, fmt::format("invalid node identifier '#{}': must start with [a-z_]", id));
        }

        return id;
    }

    // ----------------------------------------------------------------------
    // `$name = values;`
    // ----------------------------------------------------------------------
    ast::Declaration declaration(const peg::Ast& tree)
    {
        return {
            .pos = pos(tree),
            .name = without_sigil(*tree.nodes.front()),
            .values = value_list(*tree.nodes.back()),
        };
    }

    // ----------------------------------------------------------------------
    // `Type #id { … }`, the identifier being optional.
    // ----------------------------------------------------------------------
    ast::Node node(const peg::Ast& tree)
    {
        const bool has_id = tree.nodes.size() == 3;
        const std::string id = has_id ? node_id(*tree.nodes[1]) : std::string();

        return {
            .pos = pos(tree),
            .type = tree.nodes.front()->token_to_string(),
            .id = id,
            .body = block(*tree.nodes.back()),
        };
    }

    // ----------------------------------------------------------------------
    ast::Import import_file(const peg::Ast& tree)
    {
        const ast::Expr path = string(*tree.nodes.front());
        const auto* written = path.get<ast::Literal>();
        const std::string text = written ? written->value.text() : std::string();

        return {
            .pos = pos(tree),
            .path = text,
        };
    }

    // ----------------------------------------------------------------------
    // `image("path")`: a string without interpolation, the file being read on loading.
    // ----------------------------------------------------------------------
    ast::Expr image_file(const peg::Ast& tree)
    {
        const ast::Expr path = string(*tree.nodes.front());
        const auto* written = path.get<ast::Literal>();
        if (!written) {
            error(tree, "image(): string without interpolation expected");
        }
        auto source = std::make_shared<ast::ImageSource>(ast::ImageSource{
            .pos = pos(tree),
            .path = written ? written->value.text() : std::string(),
            .image = {},
        });
        images_.push_back(source);

        return {
            .variant = ast::Image{.source = std::move(source)},
            .pos = pos(tree),
        };
    }

    // ----------------------------------------------------------------------
    // `component Type($param, event name) { … }`, the parameters being optional.
    // ----------------------------------------------------------------------
    ast::Component component(const peg::Ast& tree)
    {
        ast::Component component{
            .pos = pos(tree),
            .name = tree.nodes.front()->token_to_string(),
            .params = {},
            .events = {},
            .body = {},
        };

        // Parameters: variables and events.
        const bool has_params = tree.nodes.size() == 3;
        if (has_params) {
            for (const auto& param_node : tree.nodes[1]->nodes) {
                const peg::Ast& param = *param_node->nodes.front();
                if (param.name == "Variable") {
                    component.params.push_back(without_sigil(param));
                }
                else {
                    component.events.push_back(param.nodes.front()->token_to_string());
                }
            }
        }

        component.body = block(*tree.nodes.back());

        return component;
    }

    // ----------------------------------------------------------------------
    // Property: its layers after its name, their values one after the other.
    // ----------------------------------------------------------------------
    ast::Property property(const peg::Ast& tree)
    {
        ast::Property property{
            .pos = pos(tree),
            .name = tree.nodes.front()->token_to_string(),
            .values = {},
            .separators = {},
        };
        const auto add_values = [&](const peg::Ast& list) {
            for (ast::Expr& value : value_list(list)) {
                property.values.push_back(std::move(value));
            }
        };
        const auto add_separator = [&](const ast::Separator::Kind kind) {
            property.separators.push_back({
                .kind = kind,
                .index = property.values.size(),
            });
        };

        for (std::size_t index = 1; index < tree.nodes.size(); ++index) {
            if (index > 1) {
                add_separator(ast::Separator::Kind::Comma);
            }
            const peg::Ast& layer = *tree.nodes[index];
            add_values(*layer.nodes.front());
            if (layer.nodes.size() > 1) {
                add_separator(ast::Separator::Kind::Slash);
                add_values(*layer.nodes.back());
            }
        }

        return property;
    }

    // ----------------------------------------------------------------------
    ast::Use use(const peg::Ast& tree)
    {
        return {
            .pos = pos(tree),
            .values = value_list(*tree.nodes.front()),
        };
    }

    // ----------------------------------------------------------------------
    // State block: `use` and properties.
    // ----------------------------------------------------------------------
    ast::StateBlock state_block(const peg::Ast& tree)
    {
        // State of the name.
        const std::string name = tree.nodes.front()->token_to_string();
        const auto state = state_of(name);
        if (!state) {
            error(tree, fmt::format("unknown state ':{}' (expected: :hover, :pressed, :disabled, :checked, :focus)", name));
        }
        ast::StateBlock block{
            .pos = pos(tree),
            .state = state.value_or(ast::State::None),
            .items = {},
        };

        // Items, after the name.
        for (std::size_t index = 1; index < tree.nodes.size(); ++index) {
            const peg::Ast& item = *tree.nodes[index]->nodes.front();
            if (item.name == "Use") {
                block.items.emplace_back(use(item));
            }
            else {
                block.items.emplace_back(property(item));
            }
        }

        return block;
    }

    // ----------------------------------------------------------------------
    // Body of a style: `use`, properties and state blocks.
    // ----------------------------------------------------------------------
    ast::Style style(const peg::Ast& tree)
    {
        ast::Style style{
            .pos = pos(tree),
            .name = tree.nodes.front()->token_to_string(),
            .body = {},
        };
        for (const auto& item_node : tree.nodes.back()->nodes) {
            const peg::Ast& item = *item_node->nodes.front();
            if (item.name == "Use") {
                style.body.emplace_back(use(item));
            }
            else if (item.name == "StateBlock") {
                style.body.emplace_back(state_block(item));
            }
            else {
                style.body.emplace_back(property(item));
            }
        }

        return style;
    }

    // ----------------------------------------------------------------------
    // `on event: action(args);` or `on event: trigger event(args);`; an action name has no '-'.
    // ----------------------------------------------------------------------
    ast::Handler handler(const peg::Ast& tree)
    {
        const peg::Ast& call = *tree.nodes.back();
        ast::Handler handler{
            .pos = pos(tree),
            .event = tree.nodes.front()->token_to_string(),
            .action = call.nodes.front()->token_to_string(),
            .trigger = call.name == "Trigger",
            .args = value_list(*call.nodes.back()),
        };
        if (handler.action.find('-') != std::string::npos) {
            error(call, fmt::format("invalid action name '{}': '-' not allowed", handler.action));
        }

        return handler;
    }

    // ----------------------------------------------------------------------
    // `if condition { … } else …`, the `else` being a block or another `if`.
    // ----------------------------------------------------------------------
    ast::If if_block(const peg::Ast& tree)
    {
        ast::If condition{
            .pos = pos(tree),
            .condition = expr(*tree.nodes[0]),
            .body = block(*tree.nodes[1]),
            .else_body = {},
        };

        const bool has_else = tree.nodes.size() == 3;
        if (has_else) {
            condition.has_else = true;
            const peg::Ast& otherwise = *tree.nodes.back()->nodes.front();
            if (otherwise.name == "If") {
                condition.else_body.push_back(member(otherwise));
            }
            else {
                condition.else_body = block(otherwise);
            }
        }

        return condition;
    }

    // ----------------------------------------------------------------------
    // `for $item, $index in array { … }`, the index being optional.
    // ----------------------------------------------------------------------
    ast::For for_block(const peg::Ast& tree)
    {
        const bool has_index = tree.nodes[1]->name == "Variable";
        const std::size_t array_index = has_index ? 2 : 1;
        ast::For loop{
            .pos = pos(tree),
            .variable = without_sigil(*tree.nodes.front()),
            .index = {},
            .array = expr(*tree.nodes[array_index]),
            .body = block(*tree.nodes.back()),
        };
        if (has_index) {
            loop.index = without_sigil(*tree.nodes[1]);
        }

        return loop;
    }

    // ----------------------------------------------------------------------
    // File-level statement.
    // ----------------------------------------------------------------------
    ast::Statement statement(const peg::Ast& tree)
    {
        const std::string& name = tree.name;
        if (name == "Statement") {
            return statement(*tree.nodes.front());
        }
        if (name == "Import") {
            return import_file(tree);
        }
        if (name == "Declaration") {
            return declaration(tree);
        }
        if (name == "Style") {
            return style(tree);
        }
        if (name == "Component") {
            return component(tree);
        }
        if (name == "Node") {
            return node(tree);
        }

        error(tree, fmt::format("unexpected construct ({})", name));

        return {};
    }

    // ----------------------------------------------------------------------
    // Member of a block.
    // ----------------------------------------------------------------------
    ast::Member member(const peg::Ast& tree)
    {
        const std::string& name = tree.name;
        if (name == "Member") {
            return member(*tree.nodes.front());
        }
        if (name == "Node") {
            return {node(tree)};
        }
        if (name == "NodeRef") {
            return {ast::NodeRef{
                .pos = pos(tree),
                .type = tree.nodes.front()->token_to_string(),
                .id = node_id(*tree.nodes.back()),
            }};
        }
        if (name == "Use") {
            return {use(tree)};
        }
        if (name == "Property") {
            return {property(tree)};
        }
        if (name == "StateBlock") {
            return {state_block(tree)};
        }
        if (name == "Handler") {
            return {handler(tree)};
        }
        if (name == "Declaration") {
            return {declaration(tree)};
        }
        if (name == "If") {
            return {if_block(tree)};
        }
        if (name == "For") {
            return {for_block(tree)};
        }

        error(tree, fmt::format("unexpected construct ({})", name));

        return {};
    }

    const std::string& file_;
    std::vector<Diagnostic>& diagnostics_;
    std::vector<std::shared_ptr<ast::ImageSource>> images_;   // of the document
    std::optional<EnclosingString> enclosing_;                // none out of a string
    bool ok_ = true;
};

}   // namespace

// --------------------------------------------------------------------------
std::optional<Value> number_value(std::string_view token)
{
    // Unit, from the suffix: "dpx" before "px", which it ends with.
    struct Unit
    {
        std::string_view suffix;
        Value (*make)(double);
    };
    static const Unit kUnits[] = {
        {.suffix = "dpx", .make = &Value::Dpx},
        {.suffix = "px", .make = &Value::Px},
        {.suffix = "%", .make = &Value::Percent},
        {.suffix = "em", .make = &Value::Em},
    };
    const Unit* unit = nullptr;
    for (const Unit& candidate : kUnits) {
        if (token.ends_with(candidate.suffix)) {
            unit = &candidate;
            token.remove_suffix(candidate.suffix.size());
            break;
        }
    }

    // Number, written entirely.
    double number = 0;
    const char* end = token.data() + token.size();
    const auto [last, status] = std::from_chars(token.data(), end, number);
    if (status != std::errc{} || last != end) {
        return std::nullopt;
    }
    if (!unit) {
        return Value::Number(number);
    }

    return unit->make(number);
}

// --------------------------------------------------------------------------
std::string unescape(const std::string_view raw)
{
    std::string text;
    for (std::size_t index = 0; index < raw.size(); ++index) {
        const bool escape = raw[index] == '\\' && index + 1 < raw.size();
        if (!escape) {
            text += raw[index];
            continue;
        }

        ++index;
        if (raw[index] == 'n') {
            text += '\n';
        }
        else {
            text += raw[index];
        }
    }

    return text;
}

// --------------------------------------------------------------------------
std::size_t escaped_offset(const std::string_view raw, const std::size_t offset)
{
    std::size_t index = 0;
    for (std::size_t count = 0; count < offset && index < raw.size(); ++count) {
        const bool escape = raw[index] == '\\' && index + 1 < raw.size();
        index += escape ? 2 : 1;
    }

    return index;
}

// --------------------------------------------------------------------------
SplitString split_interpolation(const std::string_view text)
{
    SplitString split;
    std::string chunk;
    for (std::size_t index = 0; index < text.size(); ++index) {
        const char character = text[index];

        // `{{` or `}}`: a brace in the text.
        const bool doubled = (character == '{' || character == '}') && index + 1 < text.size() && text[index + 1] == character;
        if (doubled) {
            chunk += character;
            ++index;
            continue;
        }
        if (character == '}') {
            split.error = "lone brace '}' in a string";
            return split;
        }
        if (character != '{') {
            chunk += character;
            continue;
        }

        // `{expr}`: the text before it, then its source.
        const auto end = text.find('}', index + 1);
        if (end == std::string_view::npos) {
            split.error = "unclosed brace '{' in a string";
            return split;
        }
        if (!chunk.empty()) {
            split.pieces.push_back({
                .text = std::exchange(chunk, {}),
                .expression = false,
            });
        }
        split.pieces.push_back({
            .text = std::string(text.substr(index + 1, end - index - 1)),
            .expression = true,
            .offset = index + 1,
        });
        index = end;
    }

    // Text after the last expression.
    if (!chunk.empty()) {
        split.pieces.push_back({
            .text = std::move(chunk),
            .expression = false,
        });
    }

    return split;
}

// --------------------------------------------------------------------------
std::optional<ast::State> state_of(const std::string& name)
{
    if (name == "hover") {
        return ast::State::Hover;
    }
    if (name == "pressed") {
        return ast::State::Pressed;
    }
    if (name == "disabled") {
        return ast::State::Disabled;
    }
    if (name == "checked") {
        return ast::State::Checked;
    }
    if (name == "focus") {
        return ast::State::Focus;
    }

    return std::nullopt;
}

// --------------------------------------------------------------------------
bool parse_document(const std::string& source, const std::string& file, ast::Document& out, std::vector<Diagnostic>& diagnostics)
{
    const Parsers& shared = parsers();

    // Grammar rejected by cpp-peglib: nothing to parse.
    if (!shared.grammar_error.empty()) {
        diagnostics.push_back({
            .severity = Diagnostic::Severity::Error,
            .file = file,
            .line = 0,
            .column = 0,
            .message = "incorrect internal grammar:\n" + shared.grammar_error,
        });
        return false;
    }

    // Syntax errors come through the parser log; local copy so as not to share the state.
    peg::parser parser = shared.document;
    bool syntax_ok = true;
    parser.set_logger([&](const std::size_t line, const std::size_t column, const std::string& message, const std::string&) {
        diagnostics.push_back({
            .severity = Diagnostic::Severity::Error,
            .file = file,
            .line = static_cast<int>(line),
            .column = static_cast<int>(column),
            .message = message,
        });
        syntax_ok = false;
    });

    // Tree of the file, a general error if the parser logged none.
    std::shared_ptr<peg::Ast> tree;
    if (!parser.parse(source, tree, file.c_str()) || !tree) {
        if (syntax_ok) {
            diagnostics.push_back({
                .severity = Diagnostic::Severity::Error,
                .file = file,
                .line = 1,
                .column = 1,
                .message = "syntax error",
            });
        }
        return false;
    }

    // Syntax tree of the engine.
    Converter converter(file, diagnostics);
    converter.document(*tree, out);

    return converter.ok();
}

}   // namespace sle
