package fr.simplecpp.sle.psi

import com.intellij.extapi.psi.PsiFileBase
import com.intellij.psi.FileViewProvider
import com.intellij.psi.TokenType
import com.intellij.psi.tree.IElementType
import com.intellij.psi.tree.TokenSet
import fr.simplecpp.sle.SleFileType
import fr.simplecpp.sle.SleLanguage

class SleTokenType(debugName: String) : IElementType(debugName, SleLanguage) {
    override fun toString() = "SleTokenType." + super.toString()
}

class SleElementType(debugName: String) : IElementType(debugName, SleLanguage)

class SleFile(viewProvider: FileViewProvider) : PsiFileBase(viewProvider, SleLanguage) {
    override fun getFileType() = SleFileType
    override fun toString() = "SimpleLayout File"
}

object SleTokenSets {
    @JvmField val LINE_COMMENT = SleTokenType("LINE_COMMENT")

    val COMMENTS = TokenSet.create(LINE_COMMENT)
    val STRINGS = TokenSet.create(SleTypes.STRING)
    val WHITESPACE = TokenSet.create(TokenType.WHITE_SPACE)

    val KEYWORDS = TokenSet.create(
        SleTypes.IMPORT, SleTypes.STYLE, SleTypes.USE, SleTypes.COMPONENT, SleTypes.IF, SleTypes.ELSE,
        SleTypes.FOR, SleTypes.IN, SleTypes.ON, SleTypes.EVENT, SleTypes.TRIGGER, SleTypes.TRUE,
        SleTypes.FALSE, SleTypes.NULL,
    )

    /** Functions that compute a color: keywords of the grammar, highlighted as functions. */
    val COLOR_FUNCTIONS = TokenSet.create(
        SleTypes.RGB, SleTypes.LIGHTEN, SleTypes.DARKEN, SleTypes.MIX, SleTypes.CONTRAST,
    )

    val OPERATORS = TokenSet.create(
        SleTypes.EQ, SleTypes.QQ, SleTypes.QUESTION, SleTypes.OROR, SleTypes.ANDAND, SleTypes.NOT,
        SleTypes.EQEQ, SleTypes.NE, SleTypes.LE, SleTypes.GE, SleTypes.LT, SleTypes.GT,
        SleTypes.PLUS, SleTypes.MINUS, SleTypes.MUL, SleTypes.DIV, SleTypes.COLON,
    )

    /** Keywords of the grammar (§ 3.2), by their text: used by the lexer. */
    val KEYWORD_MAP: Map<String, IElementType> = mapOf(
        "import" to SleTypes.IMPORT,
        "style" to SleTypes.STYLE,
        "use" to SleTypes.USE,
        "component" to SleTypes.COMPONENT,
        "if" to SleTypes.IF,
        "else" to SleTypes.ELSE,
        "for" to SleTypes.FOR,
        "in" to SleTypes.IN,
        "on" to SleTypes.ON,
        "event" to SleTypes.EVENT,
        "trigger" to SleTypes.TRIGGER,
        "true" to SleTypes.TRUE,
        "false" to SleTypes.FALSE,
        "null" to SleTypes.NULL,
        "rgb" to SleTypes.RGB,
        "lighten" to SleTypes.LIGHTEN,
        "darken" to SleTypes.DARKEN,
        "mix" to SleTypes.MIX,
        "contrast" to SleTypes.CONTRAST,
    )
}
