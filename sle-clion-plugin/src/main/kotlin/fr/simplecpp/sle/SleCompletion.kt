package fr.simplecpp.sle

import com.intellij.codeInsight.completion.*
import com.intellij.codeInsight.lookup.LookupElement
import com.intellij.codeInsight.lookup.LookupElementBuilder
import com.intellij.icons.AllIcons
import com.intellij.patterns.PlatformPatterns
import com.intellij.psi.TokenType
import com.intellij.psi.tree.IElementType
import com.intellij.util.ProcessingContext
import fr.simplecpp.sle.psi.SleTokenSets
import fr.simplecpp.sle.psi.SleTypes
import javax.swing.Icon

class SleCompletionContributor : CompletionContributor() {
    init {
        extend(CompletionType.BASIC, PlatformPatterns.psiElement().withLanguage(SleLanguage), SleCompletionProvider())
    }

    /**
     * Dummy identifier in lowercase: with the default one ("IntellijIdeaRulezzz"), `$` followed by an
     * uppercase letter would not be a valid Variable and the completion after `$` would fail.
     */
    override fun beforeCompletion(context: CompletionInitializationContext) {
        context.dummyIdentifier = "intellijidearulezzz"
    }
}

/** Token read before the caret. */
private data class Token(val type: IElementType, val text: String)

/**
 * Block opened before the caret: the first tokens of the statement that opened it (`Row #a {`,
 * `style accent {`, `:hover {`, `if $x {`…).
 */
private class Frame(val start: List<Token>) {
    val first: IElementType? get() = start.firstOrNull()?.type
    val second: String? get() = start.getOrNull(1)?.text
}

/**
 * Lexical context of the caret, computed with the lexer rather than with the PSI tree, so that it
 * stays right while the file is being typed: open blocks, and tokens of the current statement.
 */
private class CaretContext(text: CharSequence, offset: Int) {
    val frames = ArrayDeque<Frame>()
    val statement = mutableListOf<Token>()
    var tokenBeforeStatement: IElementType? = null

    init {
        val lexer = SleLexer()
        lexer.start(text, 0, offset, 0)
        var previous: IElementType? = null
        while (lexer.tokenType != null) {
            val type = lexer.tokenType!!
            val ignored = type == TokenType.WHITE_SPACE || SleTokenSets.COMMENTS.contains(type)
            if (!ignored) {
                val token = Token(type, lexer.tokenText)
                when (type) {
                    // A block opens with the statement read so far, a closing brace ends it
                    SleTypes.LBRACE -> {
                        frames.addLast(Frame(statement.toList()))
                        statement.clear()
                    }
                    SleTypes.RBRACE -> {
                        frames.removeLastOrNull()
                        statement.clear()
                    }
                    SleTypes.SEMI -> statement.clear()
                    else -> {
                        if (statement.isEmpty()) {
                            tokenBeforeStatement = previous
                        }
                        statement += token
                    }
                }
                previous = type
            }
            lexer.advance()
        }
        if (statement.isEmpty()) {
            tokenBeforeStatement = previous
        }
    }

    val depth: Int get() = frames.size

    /** The caret is in a state block: `:hover { … }`. */
    val inStateBlock: Boolean get() = frames.lastOrNull()?.first == SleTypes.COLON

    /** What the properties written at the caret apply to. */
    val owner: BlockOwner
        get() {
            for (frame in frames.reversed()) {
                when (frame.first) {
                    SleTypes.TYPE_NAME -> return BlockOwner.Node(frame.start.first().text)
                    SleTypes.STYLE -> {
                        val name = frame.second ?: return BlockOwner.File
                        val typeStyle = frame.start.getOrNull(1)?.type == SleTypes.TYPE_NAME
                        return if (typeStyle) BlockOwner.TypeStyle(name) else BlockOwner.NamedStyle(name)
                    }
                    SleTypes.COMPONENT -> return BlockOwner.ComponentBody
                }
            }

            return BlockOwner.File
        }

    /** Name of the component around the caret, or null. */
    val componentName: String? get() = frames.firstOrNull { it.first == SleTypes.COMPONENT }?.second
}

private class SleCompletionProvider : CompletionProvider<CompletionParameters>() {

    override fun addCompletions(parameters: CompletionParameters, context: ProcessingContext, result: CompletionResultSet) {
        val file = parameters.originalFile
        val text = file.viewProvider.contents
        val offset = minOf(parameters.offset, text.length)

        // Word typed before the caret, with its `$` or `#`
        var prefixStart = offset
        while (prefixStart > 0 && isWordCharacter(text[prefixStart - 1])) {
            prefixStart--
        }
        if (prefixStart > 0 && (text[prefixStart - 1] == '$' || text[prefixStart - 1] == '#')) {
            prefixStart--
        }
        val prefix = text.substring(prefixStart, offset)
        val items = result.withPrefixMatcher(prefix)
        val symbols = SleSymbols.of(file)
        val caret = CaretContext(text, prefixStart)
        val statement = caret.statement
        val owner = caret.owner

        // A variable: anywhere a value is read
        if (prefix.startsWith("$")) {
            (symbols.variables.keys + symbols.localVariables).forEach { items.addElement(item(it, "variable", AllIcons.Nodes.Variable)) }
            if (statement.firstOrNull()?.type == SleTypes.ON) {
                items.addElement(item("\$value", "value of the event", AllIcons.Nodes.Variable))
            }
            return
        }

        // An identifier after a type: a NodeRef to a node of the file level, of the same type
        if (prefix.startsWith("#")) {
            if (statement.size == 1 && statement[0].type == SleTypes.TYPE_NAME) {
                symbols.fileNodes.filterValues { it.typeText == statement[0].text }.keys.forEach {
                    items.addElement(item(it, "node", AllIcons.Nodes.Tag))
                }
            }
            return
        }

        when {
            statement.isEmpty() -> addMemberStart(items, caret, owner, symbols)

            // State block
            statement.size == 1 && statement[0].type == SleTypes.COLON -> {
                val type = (owner as? BlockOwner.Node)?.let { TypeInfo.of(it.typeName, symbols).builtin }
                    ?: (owner as? BlockOwner.TypeStyle)?.let { SleSchema.types[it.typeName] }
                SleSchema.states.filter { type == null || type.acceptsState(it) }.forEach {
                    items.addElement(item(it, "state", AllIcons.Nodes.Annotationtype).withInsertHandler(insertText(" { ")))
                }
            }

            // Handler: event, then action or trigger
            statement[0].type == SleTypes.ON -> addHandler(items, caret, owner, symbols)

            statement[0].type == SleTypes.USE -> {
                symbols.namedStyles.forEach { items.addElement(item(it, "style", AllIcons.Nodes.Template)) }
                items.addElement(keyword("null", tail = ""))
            }

            // `style Label`: type styles of the builtin types
            statement.size == 1 && statement[0].type == SleTypes.STYLE -> {
                SleSchema.types.values.forEach { items.addElement(item(it.name, "type style", AllIcons.Nodes.Class)) }
            }

            // Value of a property
            statement.size >= 2 && statement[0].type == SleTypes.NAME && statement[1].type == SleTypes.COLON -> {
                addPropertyValues(items, statement, owner, symbols)
            }

            statement.last().type == SleTypes.DOT -> {}

            // Other expressions: declaration, condition, argument
            else -> addGenericValues(items)
        }
    }

    /** Start of a statement or of a member: keywords, properties and types allowed there. */
    private fun addMemberStart(items: CompletionResultSet, caret: CaretContext, owner: BlockOwner, symbols: SleSymbols) {
        // File level
        if (caret.depth == 0) {
            listOf("import", "style", "component").forEach { items.addElement(keyword(it)) }
            addTypes(items, symbols)
            return
        }

        // Body of a component: its root node
        if (owner == BlockOwner.ComponentBody) {
            addTypes(items, symbols)
            return
        }

        // Properties of the owner, and the parameters of a component
        val info = typeInfoOf(owner, symbols) ?: TypeInfo.UNKNOWN
        info.properties.values.forEach { items.addElement(property(it.name, it.kind.description)) }
        info.parameters.forEach { items.addElement(property(it, "parameter")) }
        items.addElement(keyword("use"))

        // Style or state block: only `use`, properties and states
        val inStyle = owner is BlockOwner.NamedStyle || owner is BlockOwner.TypeStyle
        if (caret.inStateBlock || inStyle) {
            return
        }

        listOf("on", "if", "for").forEach { items.addElement(keyword(it)) }
        if (caret.tokenBeforeStatement == SleTypes.RBRACE) {
            items.addElement(keyword("else"))
        }
        addTypes(items, symbols)
    }

    private fun addTypes(items: CompletionResultSet, symbols: SleSymbols) {
        SleSchema.types.values
            .filter { it.name != "Tooltip" }
            .forEach { items.addElement(item(it.name, it.role, AllIcons.Nodes.Class)) }
        symbols.components.keys.forEach { items.addElement(item(it, "component", AllIcons.Nodes.AbstractClass)) }
        (symbols.hostTypes - symbols.components.keys).forEach { items.addElement(item(it, "type of the host", AllIcons.Nodes.Plugin)) }
    }

    /** `on event: action(…);` or `on event: trigger event(…);`. */
    private fun addHandler(items: CompletionResultSet, caret: CaretContext, owner: BlockOwner, symbols: SleSymbols) {
        val statement = caret.statement
        when {
            // Event of the node
            statement.size == 1 -> {
                val info = (owner as? BlockOwner.Node)?.let { TypeInfo.of(it.typeName, symbols) }
                val events = if (info != null && info.known) info.events else SleSchema.eventRoles.keys.toList()
                events.forEach {
                    items.addElement(item(it, "event", AllIcons.Nodes.Lambda).withInsertHandler(insertText(": ")))
                }
            }

            // Action or trigger
            statement.size == 3 && statement[2].type == SleTypes.COLON -> {
                if (caret.componentName != null) {
                    items.addElement(keyword("trigger"))
                }
                symbols.actions.forEach { items.addElement(item(it, "action", AllIcons.Nodes.Function).withInsertHandler(insertText("("))) }
            }

            // Event of the component
            statement.size == 4 && statement[3].type == SleTypes.TRIGGER -> {
                val component = caret.componentName?.let { symbols.components[it] } ?: return
                component.events.forEach {
                    items.addElement(item(it, "event of ${component.name}",AllIcons.Nodes.Lambda).withInsertHandler(insertText("(")))
                }
            }

            else -> addGenericValues(items)
        }
    }

    /** Values allowed by the property that starts [statement], according to its kind. */
    private fun addPropertyValues(items: CompletionResultSet, statement: List<Token>, owner: BlockOwner, symbols: SleSymbols) {
        val name = statement[0].text
        val info = typeInfoOf(owner, symbols) ?: TypeInfo.UNKNOWN
        val definition = info.properties[name] ?: SleSchema.allProperties[name]
        if (definition == null) {
            addGenericValues(items)
            return
        }

        when (definition.kind) {
            PropertyKind.ENUM -> definition.keywords.forEach { items.addElement(item(it, name, AllIcons.Nodes.Enum)) }
            PropertyKind.COLOR, PropertyKind.BORDER -> addColors(items)
            PropertyKind.IMAGE, PropertyKind.BACKGROUND_IMAGE -> addImages(items, symbols)
            PropertyKind.BACKGROUND_POSITION, PropertyKind.BACKGROUND_KEYWORDS ->
                definition.keywords.forEach { items.addElement(item(it, name, AllIcons.Nodes.Enum)) }
            PropertyKind.BACKGROUND -> addBackground(items, statement)
            PropertyKind.BOOL -> listOf("true", "false").forEach { items.addElement(keyword(it, tail = "")) }
            PropertyKind.SIZE -> items.addElement(item("auto", name, AllIcons.Nodes.Enum))
            PropertyKind.ICON -> symbols.icons.forEach { items.addElement(item(it, "icon", AllIcons.Nodes.Artifact)) }
            PropertyKind.FONT -> {
                symbols.fontFamilies.forEach { items.addElement(item(it, "font family", AllIcons.Nodes.Artifact)) }
                listOf("regular", "bold", "normal", "italic").forEach { items.addElement(item(it, "font", AllIcons.Nodes.Enum)) }
            }
            PropertyKind.FONT_NAME -> symbols.fontFamilies.forEach { items.addElement(item(it, "font family", AllIcons.Nodes.Artifact)) }
            else -> {}
        }
        items.addElement(keyword("null", tail = ""))
    }

    /** Parts of a layer of `background`; the sizes only after its `/`. */
    private fun addBackground(items: CompletionResultSet, statement: List<Token>) {
        val afterSlash = statement.indexOfLast { it.type == SleTypes.DIV } > statement.indexOfLast { it.type == SleTypes.COMMA }
        val sizes = if (afterSlash) SleSchema.backgroundSizes else emptyList()
        val keywords = sizes + SleSchema.positions + SleSchema.backgroundRepeats + SleSchema.backgroundOrigins
        keywords.forEach { items.addElement(item(it, "background", AllIcons.Nodes.Enum)) }

        // A lone name is a color: an image of the host is written in background-image
        items.addElement(imageFile())
        addColors(items)
    }

    private fun addImages(items: CompletionResultSet, symbols: SleSymbols) {
        items.addElement(imageFile())
        symbols.images.forEach { items.addElement(item(it, "image of the host", AllIcons.Nodes.Artifact)) }
    }

    private fun imageFile() = keyword(SleSchema.IMAGE_FUNCTION, tail = "(\"").withTailText("(\"file.png\")", true)

    private fun addColors(items: CompletionResultSet) {
        SleSchema.engineColors.forEach { items.addElement(item(it, "color of the engine", AllIcons.Nodes.Constant)) }
        SleSchema.colorFunctions.forEach { (function, parameters) ->
            items.addElement(keyword(function, tail = "(").withTailText(parameters, true))
        }
    }

    private fun addGenericValues(items: CompletionResultSet) {
        listOf("true", "false", "null").forEach { items.addElement(keyword(it, tail = "")) }
        items.addElement(imageFile())
        addColors(items)
    }

    private fun isWordCharacter(character: Char) =
        character in 'A'..'Z' || character in 'a'..'z' || character in '0'..'9' || character == '_' || character == '-'

    // --- Factory of completion items -----------------------------------------------------------------

    private fun item(name: String, type: String, icon: Icon?) = LookupElementBuilder.create(name).withTypeText(type).withIcon(icon)

    private fun keyword(keyword: String, tail: String = " "): LookupElementBuilder =
        LookupElementBuilder.create(keyword).bold().withInsertHandler(insertText(tail))

    private fun property(name: String, type: String): LookupElement =
        item(name, type, AllIcons.Nodes.Property).withInsertHandler(insertText(": "))

    /** Inserts [text] after the chosen item, unless it is already there. */
    private fun insertText(text: String) = InsertHandler<LookupElement> { context, _ ->
        if (text.isEmpty()) {
            return@InsertHandler
        }

        val document = context.document
        val tailOffset = context.tailOffset
        val characters = document.charsSequence
        val next = if (tailOffset < characters.length) characters[tailOffset] else '\u0000'
        if (next != text.trimStart().first()) {
            document.insertString(tailOffset, text)
            context.editor.caretModel.moveToOffset(tailOffset + text.length)
        }
    }
}
