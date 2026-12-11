package fr.simplecpp.sle

import com.intellij.psi.TokenType
import fr.simplecpp.sle.psi.SleTypes
import junit.framework.TestCase

class SleLexerTest : TestCase() {

    /** Tokens of [text], without the whitespace, as "TYPE:text". */
    private fun tokens(text: String): List<String> {
        val lexer = SleLexer()
        lexer.start(text, 0, text.length, 0)
        val result = mutableListOf<String>()
        while (lexer.tokenType != null) {
            if (lexer.tokenType != TokenType.WHITE_SPACE) {
                result += "${lexer.tokenType}:${lexer.tokenText}"
            }
            lexer.advance()
        }

        return result
    }

    fun testMinusOutsideParenthesesIsPartOfTheNumber() {
        val numbers = tokens("margin: 0 -3px;").filter { it.startsWith("SleTokenType.NUMBER") }

        assertEquals(listOf("SleTokenType.NUMBER:0", "SleTokenType.NUMBER:-3px"), numbers)
    }

    fun testMinusBetweenParenthesesAfterAnOperandIsAnOperator() {
        val result = tokens("(\$a -3)")

        assertTrue(result.contains("SleTokenType.-:-"))
        assertTrue(result.contains("SleTokenType.NUMBER:3"))
    }

    fun testUnaryMinusBetweenParentheses() {
        assertTrue(tokens("(-3 + 1)").contains("SleTokenType.NUMBER:-3"))
    }

    fun testColorFunctionsAreKeywords() {
        val text = "lighten darken mix contrast rgb"
        val lexer = SleLexer()
        lexer.start(text, 0, text.length, 0)
        val types = generateSequence { lexer.tokenType?.also { lexer.advance() } }.filter { it != TokenType.WHITE_SPACE }.toList()

        assertEquals(listOf(SleTypes.LIGHTEN, SleTypes.DARKEN, SleTypes.MIX, SleTypes.CONTRAST, SleTypes.RGB), types)
    }

    fun testLongestTokenAndNamesWithDashes() {
        assertEquals(listOf("SleTokenType.NAME:min-width", "SleTokenType.<=:<="), tokens("min-width <="))
    }

    fun testStringParts() {
        val parts = stringParts("\"{\$tempo} BPM {{x}} {\$a + 1}\"")

        assertEquals(2, parts.interpolations.size)
        assertTrue(parts.loneBraces.isEmpty())
    }

    fun testLoneBracesInAString() {
        assertEquals(listOf(3), stringParts("\"a { b\"").loneBraces.map { it.startOffset })
        assertEquals(listOf(3), stringParts("\"a } b\"").loneBraces.map { it.startOffset })
    }
}
