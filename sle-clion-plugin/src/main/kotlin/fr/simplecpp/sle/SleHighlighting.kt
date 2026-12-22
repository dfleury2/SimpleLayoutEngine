package fr.simplecpp.sle

import com.intellij.openapi.editor.DefaultLanguageHighlighterColors as Defaults
import com.intellij.openapi.editor.HighlighterColors
import com.intellij.openapi.editor.colors.TextAttributesKey
import com.intellij.openapi.editor.colors.TextAttributesKey.createTextAttributesKey
import com.intellij.openapi.fileTypes.SyntaxHighlighterBase
import com.intellij.openapi.fileTypes.SyntaxHighlighterFactory
import com.intellij.openapi.options.colors.AttributesDescriptor
import com.intellij.openapi.options.colors.ColorDescriptor
import com.intellij.openapi.options.colors.ColorSettingsPage
import com.intellij.openapi.project.Project
import com.intellij.openapi.vfs.VirtualFile
import com.intellij.psi.TokenType
import com.intellij.psi.tree.IElementType
import fr.simplecpp.sle.psi.SleTokenSets
import fr.simplecpp.sle.psi.SleTypes

object SleColors {
    val KEYWORD = createTextAttributesKey("SLE_KEYWORD", Defaults.KEYWORD)
    val STRING = createTextAttributesKey("SLE_STRING", Defaults.STRING)
    val NUMBER = createTextAttributesKey("SLE_NUMBER", Defaults.NUMBER)
    val LINE_COMMENT = createTextAttributesKey("SLE_LINE_COMMENT", Defaults.LINE_COMMENT)
    val VARIABLE = createTextAttributesKey("SLE_VARIABLE", Defaults.LOCAL_VARIABLE)
    val TYPE_NAME = createTextAttributesKey("SLE_TYPE_NAME", Defaults.CLASS_NAME)
    val NAME = createTextAttributesKey("SLE_NAME", Defaults.IDENTIFIER)
    val COLOR = createTextAttributesKey("SLE_COLOR", Defaults.CONSTANT)
    val COLOR_FUNCTION = createTextAttributesKey("SLE_COLOR_FUNCTION", Defaults.STATIC_METHOD)
    val OPERATOR = createTextAttributesKey("SLE_OPERATOR", Defaults.OPERATION_SIGN)
    val BRACES = createTextAttributesKey("SLE_BRACES", Defaults.BRACES)
    val PARENTHESES = createTextAttributesKey("SLE_PARENTHESES", Defaults.PARENTHESES)
    val BRACKETS = createTextAttributesKey("SLE_BRACKETS", Defaults.BRACKETS)
    val SEMICOLON = createTextAttributesKey("SLE_SEMICOLON", Defaults.SEMICOLON)
    val COMMA = createTextAttributesKey("SLE_COMMA", Defaults.COMMA)
    val DOT = createTextAttributesKey("SLE_DOT", Defaults.DOT)
    val BAD_CHARACTER = createTextAttributesKey("SLE_BAD_CHARACTER", HighlighterColors.BAD_CHARACTER)

    // Semantic colors, set by the annotator according to the place in the tree
    val PROPERTY = createTextAttributesKey("SLE_PROPERTY", Defaults.INSTANCE_FIELD)
    val SYMBOL = createTextAttributesKey("SLE_SYMBOL", Defaults.PREDEFINED_SYMBOL)
    val STATE = createTextAttributesKey("SLE_STATE", Defaults.METADATA)
    val EVENT = createTextAttributesKey("SLE_EVENT", Defaults.FUNCTION_DECLARATION)
    val ACTION = createTextAttributesKey("SLE_FUNCTION", Defaults.FUNCTION_CALL)
    val STYLE_NAME = createTextAttributesKey("SLE_STYLE_NAME", Defaults.CLASS_REFERENCE)
    val NODE_ID = createTextAttributesKey("SLE_NODE_ID", Defaults.LABEL)
    val INTERPOLATION = createTextAttributesKey("SLE_INTERPOLATION", Defaults.TEMPLATE_LANGUAGE_COLOR)

    /** Color of a token, also used for the expressions interpolated in a string. */
    fun ofToken(type: IElementType?): TextAttributesKey? = when {
        type == null -> null
        SleTokenSets.KEYWORDS.contains(type) -> KEYWORD
        SleTokenSets.COLOR_FUNCTIONS.contains(type) -> COLOR_FUNCTION
        SleTokenSets.OPERATORS.contains(type) -> OPERATOR
        type == SleTypes.STRING -> STRING
        type == SleTypes.NUMBER -> NUMBER
        type == SleTokenSets.LINE_COMMENT -> LINE_COMMENT
        type == SleTypes.VARIABLE -> VARIABLE
        type == SleTypes.TYPE_NAME -> TYPE_NAME
        type == SleTypes.NAME -> NAME
        type == SleTypes.HASH -> COLOR
        type == SleTypes.LBRACE || type == SleTypes.RBRACE -> BRACES
        type == SleTypes.LPAREN || type == SleTypes.RPAREN -> PARENTHESES
        type == SleTypes.LBRACKET || type == SleTypes.RBRACKET -> BRACKETS
        type == SleTypes.SEMI -> SEMICOLON
        type == SleTypes.COMMA -> COMMA
        type == SleTypes.DOT -> DOT
        type == TokenType.BAD_CHARACTER -> BAD_CHARACTER
        else -> null
    }
}

class SleSyntaxHighlighter : SyntaxHighlighterBase() {
    override fun getHighlightingLexer() = SleLexer()

    override fun getTokenHighlights(type: IElementType?): Array<TextAttributesKey> = pack(SleColors.ofToken(type))
}

class SleSyntaxHighlighterFactory : SyntaxHighlighterFactory() {
    override fun getSyntaxHighlighter(project: Project?, virtualFile: VirtualFile?) = SleSyntaxHighlighter()
}

class SleColorSettingsPage : ColorSettingsPage {
    override fun getIcon() = SleIcons.FILE
    override fun getHighlighter() = SleSyntaxHighlighter()
    override fun getDisplayName() = "SimpleLayout"
    override fun getColorDescriptors(): Array<ColorDescriptor> = ColorDescriptor.EMPTY_ARRAY

    override fun getAttributeDescriptors() = arrayOf(
        AttributesDescriptor("Keyword", SleColors.KEYWORD),
        AttributesDescriptor("String", SleColors.STRING),
        AttributesDescriptor("String interpolation", SleColors.INTERPOLATION),
        AttributesDescriptor("Number", SleColors.NUMBER),
        AttributesDescriptor("Comment", SleColors.LINE_COMMENT),
        AttributesDescriptor("Variable", SleColors.VARIABLE),
        AttributesDescriptor("Type name (node, component)", SleColors.TYPE_NAME),
        AttributesDescriptor("Name", SleColors.NAME),
        AttributesDescriptor("Symbol (keyword of a property, color of the engine)", SleColors.SYMBOL),
        AttributesDescriptor("Color (#hex)", SleColors.COLOR),
        AttributesDescriptor("Function (rgb, lighten, image…)", SleColors.COLOR_FUNCTION),
        AttributesDescriptor("Node id", SleColors.NODE_ID),
        AttributesDescriptor("Property", SleColors.PROPERTY),
        AttributesDescriptor("State (:hover…)", SleColors.STATE),
        AttributesDescriptor("Event", SleColors.EVENT),
        AttributesDescriptor("Action", SleColors.ACTION),
        AttributesDescriptor("Style name", SleColors.STYLE_NAME),
        AttributesDescriptor("Operator", SleColors.OPERATOR),
        AttributesDescriptor("Braces and Operators//Braces", SleColors.BRACES),
        AttributesDescriptor("Braces and Operators//Parentheses", SleColors.PARENTHESES),
        AttributesDescriptor("Braces and Operators//Brackets", SleColors.BRACKETS),
        AttributesDescriptor("Braces and Operators//Semicolon", SleColors.SEMICOLON),
        AttributesDescriptor("Braces and Operators//Comma", SleColors.COMMA),
        AttributesDescriptor("Braces and Operators//Dot", SleColors.DOT),
        AttributesDescriptor("Bad character", SleColors.BAD_CHARACTER),
    )

    override fun getAdditionalHighlightingTagToDescriptorMap() = mapOf(
        "prop" to SleColors.PROPERTY,
        "sym" to SleColors.SYMBOL,
        "state" to SleColors.STATE,
        "event" to SleColors.EVENT,
        "fn" to SleColors.ACTION,
        "call" to SleColors.COLOR_FUNCTION,
        "style" to SleColors.STYLE_NAME,
        "id" to SleColors.NODE_ID,
        "interp" to SleColors.INTERPOLATION,
    )

    override fun getDemoText() = """
        import "styles.layout";

        // Variables of the file
        ${'$'}pad = 12px;
        ${'$'}accent = lighten(primary, 20%);

        style <style>accent</style> {
            <prop>padding</prop>: 0 ${'$'}pad;
            <prop>background</prop>: ${'$'}accent;
            <prop>color</prop>: contrast(${'$'}accent);
            :<state>hover</state> { <prop>background</prop>: #6ea8fe; }
        }

        // Reusable component
        component Caption(${'$'}caption, event <event>change</event>) {
            Row {
                <prop>align</prop>: <sym>center</sym>;
                Label { <prop>text</prop>: "<interp>{</interp>${'$'}caption<interp>}</interp>: {{literal}}"; }
                on <event>click</event>: trigger <event>change</event>(${'$'}caption);
            }
        }

        Column <id>#main</id> {
            <prop>width</prop>: (${'$'}pad * 20 - 4px);
            <prop>margin</prop>: 0 -2px;
            Row <id>#header</id>;
            if ${'$'}visible && !${'$'}locked {
                for ${'$'}item, ${'$'}i in ${'$'}items {
                    Caption { <prop>caption</prop>: ${'$'}item.name ?? "None"; }
                }
            } else {
                Button { use <style>accent</style>; <prop>text</prop>: "Add"; on <event>click</event>: <fn>add</fn>(${'$'}i); }
            }
        }

        Row <id>#header</id> {
            <prop>background</prop>: <call>image</call>("wood.png") <sym>center</sym> / <sym>cover</sym>, rgb(32, 35, 41);
        }
    """.trimIndent()
}
