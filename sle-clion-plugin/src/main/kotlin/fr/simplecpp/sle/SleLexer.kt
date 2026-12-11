package fr.simplecpp.sle

import com.intellij.lexer.LexerBase
import com.intellij.psi.TokenType
import com.intellij.psi.tree.IElementType
import fr.simplecpp.sle.psi.SleTokenSets
import fr.simplecpp.sle.psi.SleTypes

/**
 * Hand-written lexer, following the lexical structure of the language (docs/language.md § 3.2):
 *  - Space: ' ' \t \r \n            - Comment: // up to the end of the line
 *  - TypeName: [A-Z][A-Za-z0-9_]*   - Name: [a-z_][A-Za-z0-9_-]* (except keywords)
 *  - Variable: $[a-z_][A-Za-z0-9_]* - Hash: #[A-Za-z0-9_-]+
 *  - Number: -?[0-9]+(.[0-9]+)?(px|dpx|%|em)?
 *  - String: "..." with the escapes \" \\ \n
 *
 * Minus sign: a '-' followed by a digit is part of the number, except between parentheses when the
 * previous token is an operand: it is then the minus operator. Outside parentheses, `0 -3` is a list
 * of two numbers; between parentheses, `($a -3)` is a subtraction.
 *
 * The depth of parentheses and "the previous token is an operand" are kept in the state of the
 * lexer (depth * 2 + operand), so that the incremental lexing of the editor stays right.
 */
class SleLexer : LexerBase() {
    private var buffer: CharSequence = ""
    private var endOffset = 0
    private var tokenStart = 0
    private var tokenEnd = 0
    private var tokenType: IElementType? = null
    private var stateAtStart = 0
    private var parenDepth = 0
    private var previousIsOperand = false

    override fun start(buffer: CharSequence, startOffset: Int, endOffset: Int, initialState: Int) {
        this.buffer = buffer
        this.endOffset = endOffset
        this.tokenEnd = startOffset
        this.parenDepth = initialState / STATE_DEPTH_FACTOR
        this.previousIsOperand = initialState % STATE_DEPTH_FACTOR == 1
        advance()
    }

    override fun getState() = stateAtStart
    override fun getTokenType() = tokenType
    override fun getTokenStart() = tokenStart
    override fun getTokenEnd() = tokenEnd
    override fun getBufferSequence() = buffer
    override fun getBufferEnd() = endOffset

    override fun advance() {
        tokenStart = tokenEnd
        if (tokenStart >= endOffset) {
            tokenType = null
            return
        }

        // State before the token, then the token
        stateAtStart = encodeState(parenDepth, previousIsOperand)
        val type = scan()
        tokenType = type

        // Depth of parentheses and kind of the previous token, for the next minus sign
        if (type == TokenType.WHITE_SPACE || type == SleTokenSets.LINE_COMMENT) {
            return
        }
        when (type) {
            SleTypes.LPAREN -> parenDepth = minOf(parenDepth + 1, MAX_DEPTH)
            SleTypes.RPAREN -> parenDepth = maxOf(parenDepth - 1, 0)
            // A brace or a semicolon closes any expression left open while typing
            SleTypes.LBRACE, SleTypes.RBRACE, SleTypes.SEMI -> parenDepth = 0
        }
        previousIsOperand = type in OPERANDS
    }

    companion object {
        private const val STATE_DEPTH_FACTOR = 2
        private const val MAX_DEPTH = 1000

        /** State of a lexer that starts between parentheses: used for the interpolations of a string. */
        val INSIDE_PARENTHESES_STATE = encodeState(1, false)

        private fun encodeState(depth: Int, operand: Boolean) = depth * STATE_DEPTH_FACTOR + if (operand) 1 else 0

        private val OPERANDS = setOf(
            SleTypes.NUMBER, SleTypes.STRING, SleTypes.VARIABLE, SleTypes.NAME, SleTypes.TYPE_NAME,
            SleTypes.HASH, SleTypes.RPAREN, SleTypes.RBRACKET, SleTypes.TRUE, SleTypes.FALSE, SleTypes.NULL,
        )

        private val UNITS = arrayOf("dpx", "px", "em", "%")

        private val TWO_CHARACTER_TOKENS = mapOf(
            "??" to SleTypes.QQ,
            "||" to SleTypes.OROR,
            "&&" to SleTypes.ANDAND,
            "==" to SleTypes.EQEQ,
            "!=" to SleTypes.NE,
            "<=" to SleTypes.LE,
            ">=" to SleTypes.GE,
        )

        private val ONE_CHARACTER_TOKENS = mapOf(
            '{' to SleTypes.LBRACE,
            '}' to SleTypes.RBRACE,
            '(' to SleTypes.LPAREN,
            ')' to SleTypes.RPAREN,
            '[' to SleTypes.LBRACKET,
            ']' to SleTypes.RBRACKET,
            ';' to SleTypes.SEMI,
            ':' to SleTypes.COLON,
            ',' to SleTypes.COMMA,
            '.' to SleTypes.DOT,
            '=' to SleTypes.EQ,
            '?' to SleTypes.QUESTION,
            '!' to SleTypes.NOT,
            '<' to SleTypes.LT,
            '>' to SleTypes.GT,
            '+' to SleTypes.PLUS,
            '-' to SleTypes.MINUS,
            '*' to SleTypes.MUL,
            '/' to SleTypes.DIV,
        )

        private fun isSpace(character: Char) = character == ' ' || character == '\t' || character == '\r' || character == '\n'
        private fun isDigit(character: Char) = character in '0'..'9'
        private fun isWordCharacter(character: Char) =
            character in 'A'..'Z' || character in 'a'..'z' || isDigit(character) || character == '_'
        private fun isNameCharacter(character: Char) = isWordCharacter(character) || character == '-'
    }

    private fun at(index: Int): Char = if (index < endOffset) buffer[index] else '\u0000'

    /** Number from [from] (its first digit); returns the end of the token. */
    private fun scanNumber(from: Int): Int {
        var index = from
        while (isDigit(at(index))) {
            index++
        }

        // Decimals
        if (at(index) == '.' && isDigit(at(index + 1))) {
            index++
            while (isDigit(at(index))) {
                index++
            }
        }

        // Unit
        for (unit in UNITS) {
            val unitEnd = index + unit.length
            if (unitEnd <= endOffset && buffer.subSequence(index, unitEnd).toString() == unit) {
                return unitEnd
            }
        }

        return index
    }

    private fun scan(): IElementType {
        val first = buffer[tokenStart]
        var index = tokenStart + 1
        val type: IElementType = when {
            isSpace(first) -> {
                while (index < endOffset && isSpace(buffer[index])) {
                    index++
                }
                TokenType.WHITE_SPACE
            }

            first == '/' && at(index) == '/' -> {
                while (index < endOffset && buffer[index] != '\n') {
                    index++
                }
                SleTokenSets.LINE_COMMENT
            }

            // String up to the closing quote, or up to the end of the line when it is not closed
            first == '"' -> {
                while (index < endOffset && buffer[index] != '"' && buffer[index] != '\n') {
                    if (buffer[index] == '\\' && index + 1 < endOffset && buffer[index + 1] != '\n') {
                        index++
                    }
                    index++
                }
                if (index < endOffset && buffer[index] == '"') {
                    index++
                }
                SleTypes.STRING
            }

            isDigit(first) -> {
                index = scanNumber(tokenStart)
                SleTypes.NUMBER
            }

            first == '-' && isDigit(at(index)) && !(parenDepth > 0 && previousIsOperand) -> {
                index = scanNumber(index)
                SleTypes.NUMBER
            }

            first == '$' -> {
                if (at(index) in 'a'..'z' || at(index) == '_') {
                    while (isWordCharacter(at(index))) {
                        index++
                    }
                    SleTypes.VARIABLE
                } else {
                    TokenType.BAD_CHARACTER
                }
            }

            first == '#' -> {
                while (isNameCharacter(at(index))) {
                    index++
                }
                if (index == tokenStart + 1) TokenType.BAD_CHARACTER else SleTypes.HASH
            }

            first in 'A'..'Z' -> {
                while (isWordCharacter(at(index))) {
                    index++
                }
                SleTypes.TYPE_NAME
            }

            first in 'a'..'z' || first == '_' -> {
                while (isNameCharacter(at(index))) {
                    index++
                }
                SleTokenSets.KEYWORD_MAP[buffer.subSequence(tokenStart, index).toString()] ?: SleTypes.NAME
            }

            // Punctuation: the longest token wins
            else -> {
                val twoCharacters = if (index < endOffset) "$first${buffer[index]}" else ""
                val twoCharacterType = TWO_CHARACTER_TOKENS[twoCharacters]
                if (twoCharacterType != null) {
                    index++
                    twoCharacterType
                } else {
                    ONE_CHARACTER_TOKENS[first] ?: TokenType.BAD_CHARACTER
                }
            }
        }
        tokenEnd = index

        return type
    }
}
